/* the shape motions' key readers and interpolations, and the shape draws'
 * node steps */
#include <machine.h>
#include <nj_cnk_shape.h>
#include <nj_motion.h>
#include <ninja.h>
#include <sg_xpt.h>

/* where a packed color's bytes lie, as shifts */
#define ALPHA_SHIFT 24
#define RED_SHIFT 16
#define GREEN_SHIFT 8
#define BLUE_SHIFT 0

#ifdef NONMATCHING
/* faster: wrap key indices in [0, nbkeys) without software integer division
 * (__udivsi3_i4i) */
static inline Uint32 key_next(Uint32 index, Uint32 nb)
{
    return (index + 1U < nb) ? (index + 1U) : 0U;
}

static inline Uint32 key_prev(Uint32 index, Uint32 nb)
{
    return (index > 0U) ? (index - 1U) : (nb - 1U);
}
#endif

/* the member exports these functions, though no header of the SDK declares
 * them */
/* NOLINTBEGIN(misc-use-internal-linkage) */
/* blend c1 and c2 into out a byte at a time. each byte of out is c1's times
 * (1 - rate) plus c2's times rate, truncated */
void njCnkInterpolatesColor(NJS_COLOR *c1, NJS_COLOR *c2, NJS_COLOR *out,
                            Float rate);
/* the node steps of _nj_cnk_shape_data_func_table_, for 0 to 3 factors */
void njCnkShapeData0(NJS_CNK_OBJECT *object);
void njCnkShapeData1(NJS_CNK_OBJECT *object);
void njCnkShapeData2(NJS_CNK_OBJECT *object);
void njCnkShapeData3(NJS_CNK_OBJECT *object);
/* the same as njCnkGetLinearKFdata, line for line */
Float njCnkGetLinearKFdataU(NJS_MKEY_P *key, Uint32 index, Uint32 nbkeys,
                            void **out);
/* NOLINTEND(misc-use-internal-linkage) */

Bool _nj_cnk_shape_init_flag_ = FALSE;
void (*_nj_cnk_shape_data_func_table_[SHAPE_STEPS])(NJS_CNK_OBJECT *object) = {
    njCnkShapeData0,
    njCnkShapeData1,
    njCnkShapeData2,
    njCnkShapeData3,
};
Sint32 (*_nj_cnk_draw_model_)(NJS_CNK_MODEL *model);
void (*_nj_cnk_shape_data_func_)(NJS_CNK_OBJECT *object);
void (*_nj_cnk_shape_)(NJS_CNK_OBJECT *object);
Sint32 _nj_cnk_shape_nextstep_;
Sint32 _nj_cnk_shape_v_ini_;
Sint32 _nj_cnk_shape_n_ini_;
Sint32 _nj_cnk_shape_c_ini_;

Float njCnkGetSplineKFdata(NJS_MKEY_P *key, Uint32 index, Uint32 nbkeys,
                           void **out)
{
#ifdef NONMATCHING
    /* faster: avoid 3x % nbkeys software division, divisor[2] stack init, and
     * redundant FSRRA when span <= 0 */
    Uint32 next_i = key_next(index, nbkeys);
    NJS_MKEY_P *before = &key[key_prev(index, nbkeys)];
    NJS_MKEY_P *at = &key[index];
    NJS_MKEY_P *next = &key[next_i];
    NJS_MKEY_P *after = &key[key_next(next_i, nbkeys)];
    Sint32 span = (Sint32)(next->keyframe - at->keyframe);
    Float dt = _nj_shape_data_info_.frame - (Float)at->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;

    out[0] = before->key;
    out[1] = at->key;
    out[2] = next->key;
    out[3] = after->key;
    return t;
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_P *before = &key[(index + nbkeys - 1) % nbkeys];
    NJS_MKEY_P *at = &key[index];
    NJS_MKEY_P *next = &key[(index + 1) % nbkeys];
    NJS_MKEY_P *after = &key[(index + 2) % nbkeys];
    Float t;

    divisor[1] = (Float)(next->keyframe - at->keyframe);
    t = (_nj_shape_data_info_.frame - (Float)at->keyframe) /
        divisor[(Sint32)(next->keyframe - at->keyframe) > 0];
    out[0] = before->key;
    out[1] = at->key;
    out[2] = next->key;
    out[3] = after->key;
    return t;
#endif
}

Float njCnkGetLinearKFdata(NJS_MKEY_P *key, Uint32 index, Uint32 nbkeys,
                           void **out)
{
#ifdef NONMATCHING
    /* faster: avoid % nbkeys software division, divisor[2] stack init, and
     * redundant FSRRA when span <= 0 */
    NJS_MKEY_P *at = &key[index];
    NJS_MKEY_P *next = &key[key_next(index, nbkeys)];
    Sint32 span = (Sint32)(next->keyframe - at->keyframe);
    Float dt = _nj_shape_data_info_.frame - (Float)at->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;

    out[0] = at->key;
    out[1] = next->key;
    return t;
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_P *at = &key[index];
    NJS_MKEY_P *next = &key[(index + 1) % nbkeys];
    Float t;

    divisor[1] = (Float)(next->keyframe - at->keyframe);
    t = (_nj_shape_data_info_.frame - (Float)at->keyframe) /
        divisor[(Sint32)(next->keyframe - at->keyframe) > 0];
    out[0] = at->key;
    out[1] = next->key;
    return t;
#endif
}

Float njCnkGetLinearKFdataU(NJS_MKEY_P *key, Uint32 index, Uint32 nbkeys,
                            void **out)
{
#ifdef NONMATCHING
    /* faster: avoid % nbkeys software division, divisor[2] stack init, and
     * redundant FSRRA when span <= 0 */
    NJS_MKEY_P *at = &key[index];
    NJS_MKEY_P *next = &key[key_next(index, nbkeys)];
    Sint32 span = (Sint32)(next->keyframe - at->keyframe);
    Float dt = _nj_shape_data_info_.frame - (Float)at->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;

    out[0] = at->key;
    out[1] = next->key;
    return t;
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_P *at = &key[index];
    NJS_MKEY_P *next = &key[(index + 1) % nbkeys];
    Float t;

    divisor[1] = (Float)(next->keyframe - at->keyframe);
    t = (_nj_shape_data_info_.frame - (Float)at->keyframe) /
        divisor[(Sint32)(next->keyframe - at->keyframe) > 0];
    out[0] = at->key;
    out[1] = next->key;
    return t;
#endif
}

void njCnkInterpolatesColor(NJS_COLOR *c1, NJS_COLOR *c2, NJS_COLOR *out,
                            Float rate)
{
#ifdef NONMATCHING
    /* faster: 8-bit fixed-point SWAR lerp (c1 * (256 - w) + c2 * w) >> 8 for
     * rates in [0, 1] replaces 8 int<->float conversions per vertex; rates
     * outside [0, 1] keep the scalar weighted sum */
    if (rate >= 0.0F && rate <= 1.0F) {
        Uint32 w = (Uint32)(rate * 256.0F);
        Uint32 w1 = 256U - w;
        Uint32 rb = ((((c1->color & 0x00ff00ffU) * w1) +
                      ((c2->color & 0x00ff00ffU) * w)) >>
                     8) &
                    0x00ff00ffU;
        Uint32 ag = ((((c1->color >> 8) & 0x00ff00ffU) * w1) +
                     (((c2->color >> 8) & 0x00ff00ffU) * w)) &
                    0xff00ff00U;

        out->color = ag | rb;
    } else {
        Float rest = 1.0F - rate;
        Uint32 a =
            (Uint32)(((Float)((c1->color >> ALPHA_SHIFT) & 0xff) * rest) +
                     ((Float)((c2->color >> ALPHA_SHIFT) & 0xff) * rate));
        Uint32 r = (Uint32)(((Float)((c1->color >> RED_SHIFT) & 0xff) * rest) +
                            ((Float)((c2->color >> RED_SHIFT) & 0xff) * rate));
        Uint32 g =
            (Uint32)(((Float)((c1->color >> GREEN_SHIFT) & 0xff) * rest) +
                     ((Float)((c2->color >> GREEN_SHIFT) & 0xff) * rate));
        Uint32 b = (Uint32)(((Float)((c1->color >> BLUE_SHIFT) & 0xff) * rest) +
                            ((Float)((c2->color >> BLUE_SHIFT) & 0xff) * rate));

        out->color = ((a & 0xff) << ALPHA_SHIFT) | ((r & 0xff) << RED_SHIFT) |
                     ((g & 0xff) << GREEN_SHIFT) | ((b & 0xff) << BLUE_SHIFT);
    }
#else
    Uint32 a;
    Uint32 r;
    Uint32 g;
    Uint32 b;

    a = (Uint32)(((Float)((c1->color >> ALPHA_SHIFT) & 0xff) * (1.0F - rate)) +
                 ((Float)((c2->color >> ALPHA_SHIFT) & 0xff) * rate));
    r = (Uint32)(((Float)((c1->color >> RED_SHIFT) & 0xff) * (1.0F - rate)) +
                 ((Float)((c2->color >> RED_SHIFT) & 0xff) * rate));
    g = (Uint32)(((Float)((c1->color >> GREEN_SHIFT) & 0xff) * (1.0F - rate)) +
                 ((Float)((c2->color >> GREEN_SHIFT) & 0xff) * rate));
    b = (Uint32)(((Float)((c1->color >> BLUE_SHIFT) & 0xff) * (1.0F - rate)) +
                 ((Float)((c2->color >> BLUE_SHIFT) & 0xff) * rate));
    out->color = ((a & 0xff) << ALPHA_SHIFT) | ((r & 0xff) << RED_SHIFT) |
                 ((g & 0xff) << GREEN_SHIFT) | ((b & 0xff) << BLUE_SHIFT);
#endif
}

void njCnkInterpolatesF3(NJS_POINT3 *p1, NJS_POINT3 *p2, NJS_POINT3 *out,
                         Float rate)
{
#ifdef NONMATCHING
#else
    Float s = 1.0F - rate;
#endif

#ifdef NONMATCHING
    /* faster: SH4ZAM's blend in place of the shipped products and sums */
    shz_vec3_deref(&out->x) =
        shz_vec3_lerp(shz_vec3_deref(&p1->x), shz_vec3_deref(&p2->x), rate);
#else
    /* @hack spelling: s first in x's product, where p1->x * s as in y's and
     * z's would do */
    out->x = (s * p1->x) + (p2->x * rate);
    out->y = (p1->y * s) + (p2->y * rate);
    out->z = (p1->z * s) + (p2->z * rate);
#endif
}

/* @hack type: out a Float *, where an NJS_VECTOR * would do */
void njCnkInterpolatesNormal(NJS_VECTOR *v1, NJS_VECTOR *v2, Float *out,
                             Float rate)
{
#ifdef NONMATCHING
#else
    Float s = 1.0F - rate;
#endif
    Float length2;
#ifdef NONMATCHING
#else
    Float scale;
#endif

#ifdef NONMATCHING
    /* faster: SH4ZAM's blend in place of the shipped products and sums */
    shz_vec3_t blend =
        shz_vec3_lerp(shz_vec3_deref(&v1->x), shz_vec3_deref(&v2->x), rate);

    length2 = shz_vec3_magnitude_sqr(blend);
    shz_vec3_deref(out) =
        length2 > MIN_LENGTH2
            ? shz_vec3_scale(blend, shz_inv_sqrtf_fsrra(length2))
            : shz_vec3_init(0.0F, 0.0F, 1.0F);
#else
    /* @hack spelling: s first in x's product, where v1->x * s as in y's and
     * z's would do */
    out[0] = (s * v1->x) + (v2->x * rate);
    out[1] = (v1->y * s) + (v2->y * rate);
    out[2] = (v1->z * s) + (v2->z * rate);
    length2 = (out[0] * out[0]) + (out[1] * out[1]) + (out[2] * out[2]);
    if (length2 > MIN_LENGTH2) {
        scale = fsrra(length2);
        out[0] *= scale;
        out[1] *= scale;
        out[2] *= scale;
    } else {
        out[0] = 0.0F;
        out[1] = 0.0F;
        out[2] = 1.0F;
    }
#endif
}

void njCnkInterpolatesSF3(NJS_POINT3 *p0, NJS_POINT3 *p1, NJS_POINT3 *p2,
                          NJS_POINT3 *p3, Float t, NJS_POINT3 *out)
{
    Float t2 = t * t;
    Float t3 = t * t2;
    /* the Catmull-Rom weights of p0, p1, p2 and p3 */
    Float wa = ((2.0F * t2) - t - t3) * 0.5F;
    Float wb = (1.5F * t3) - (2.5F * t2) + 1.0F;
    Float wc = (0.5F * t) - (1.5F * t3) + (2.0F * t2);
    Float wd = (t3 - t2) * 0.5F;

#ifdef NONMATCHING
    /* faster: SH4ZAM's dot products weigh the keys in place of the shipped sums
     */
    shz_vec3_deref(&out->x) =
        shz_vec4_dot3(shz_vec4_init(wa, wb, wc, wd),
                      shz_vec4_init(p0->x, p1->x, p2->x, p3->x),
                      shz_vec4_init(p0->y, p1->y, p2->y, p3->y),
                      shz_vec4_init(p0->z, p1->z, p2->z, p3->z));
#else
    out->x = (p0->x * wa) + (p1->x * wb) + (p2->x * wc) + (p3->x * wd);
    out->y = (p0->y * wa) + (p1->y * wb) + (p2->y * wc) + (p3->y * wd);
    out->z = (p0->z * wa) + (p1->z * wb) + (p2->z * wc) + (p3->z * wd);
#endif
}

void njCnkShapeData0(NJS_CNK_OBJECT *object)
{
    if (object->model != NULL && !(object->evalflags & NJD_EVAL_HIDE)) {
        _nj_cnk_draw_model_(object->model);
    }
}

void njCnkShapeData1(NJS_CNK_OBJECT *object)
{
    NJS_MDATA1 *entry = _nj_shape_data_info_.mdata;

    _nj_shape_data_info_.p = entry->p;
    _nj_shape_data_info_.nb = entry->nb;
    _nj_shape_data_info_.factor = 0;
    _nj_cnk_shape_(object);
    /* @hack spelling: entry stepped on, then stored, where a store of
     * entry + 1 would do */
    entry++;
    _nj_shape_data_info_.mdata = entry;
}

void njCnkShapeData2(NJS_CNK_OBJECT *object)
{
    NJS_MDATA2 *entry = _nj_shape_data_info_.mdata;

    _nj_shape_data_info_.p = entry->p;
    _nj_shape_data_info_.nb = entry->nb;
    _nj_shape_data_info_.factor = 0;
    _nj_cnk_shape_(object);
    /* @hack spelling: entry stepped on, then stored, where a store of
     * entry + 1 would do */
    entry++;
    _nj_shape_data_info_.mdata = entry;
}

void njCnkShapeData3(NJS_CNK_OBJECT *object)
{
    NJS_MDATA3 *entry = _nj_shape_data_info_.mdata;

    _nj_shape_data_info_.p = entry->p;
    _nj_shape_data_info_.nb = entry->nb;
    _nj_shape_data_info_.factor = 0;
    _nj_cnk_shape_(object);
    /* @hack spelling: entry stepped on, then stored, where a store of
     * entry + 1 would do */
    entry++;
    _nj_shape_data_info_.mdata = entry;
}
