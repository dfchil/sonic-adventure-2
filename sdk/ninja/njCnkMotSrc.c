/* the chunk motions' steps and their interpolations between keys */
#include <nj_motion.h>
#include <ninja.h>
#include <sg_xpt.h>

/* a third, to five decimal places */
#define THIRD 0.33333F
#ifdef NONMATCHING
/* faster: SH4ZAM multiplies the dividend by FSRRA of the divisor's square,
 * 1 over the divisor's magnitude, in place of FDIV. each divisor here is
 * above 0. wrap key indices in [0, nb) without software integer division
 * (__udivsi3_i4i) */
#define SPAN_DIV(n, d) shz_divf_fsrra(n, d)

static inline Uint32 key_next(Uint32 index, Uint32 nb)
{
    return (index + 1U < nb) ? (index + 1U) : 0U;
}

static inline Uint32 key_prev(Uint32 index, Uint32 nb)
{
    return (index > 0U) ? (index - 1U) : (nb - 1U);
}
#else
#define SPAN_DIV(n, d) ((n) / (d))
#endif

/* the member exports these functions, though no header of the SDK declares
 * them */
/* NOLINTBEGIN(misc-use-internal-linkage) */
/* set out[0] to out[2] to the point at t of a Catmull-Rom curve. keys, index,
 * nb and t are as nj_motion.h says for its interpolations. the curve runs from
 * key index's three floats to the next key's. its tangent at a key is half of
 * the key after it less the key before it. the key before key 0 is the last.
 *
 * njCnkOverhauserMotionA does the same for three angles, as floats, truncating
 * each toward 0 */
void njCnkOverhauserMotionF(NJS_MKEY_F *keys, Uint32 index, Uint32 nb,
                            Float *out);
void njCnkOverhauserMotionA(NJS_MKEY_A *keys, Uint32 index, Uint32 nb,
                            Angle *out);
/* set out[0] to out[2] to the point at t of a cubic Bezier curve. keys, index,
 * nb and t are as nj_motion.h says for its interpolations. the curve runs from
 * key index's three floats to the next key's. the span is the frames between
 * the two keys. the first inner control point lies a third of the span along
 * key index's tangent. the second lies as far back along the next key's
 * tangent.
 *
 * a key's tangent is a weighted mean of the slopes of the spans either side of
 * it. a span's slope is its change in value over its frames. each slope's
 * weight is the other span's frames over both spans' frames. where index is
 * nb - 2, the next key's tangent is twice the span's slope less key index's.
 * where index is 0 and not nb - 2, key index's tangent is twice that slope less
 * the next key's. a span of no frames, or a negative one, counts as one frame.
 *
 * njCnkBezierMotionA does the same for three angles, as floats, truncating
 * each toward 0. njCnkBezierMotionAOld first takes a turn from each difference
 * of two keys' angles above HALF_TURN. it adds a turn to each at -HALF_TURN or
 * below */
void njCnkBezierMotionF(NJS_MKEY_F *keys, Uint32 index, Uint32 nb, Float *out);
void njCnkBezierMotionA(NJS_MKEY_A *keys, Uint32 index, Uint32 nb, Angle *out);
void njCnkBezierMotionAOld(NJS_MKEY_A *keys, Uint32 index, Uint32 nb,
                           Angle *out);
/* the node steps of _nj_cnk_motion_data_func_table_, for 0 to 4 factors */
void njCnkMotionData0(NJS_CNK_OBJECT *object);
void njCnkMotionData1(NJS_CNK_OBJECT *object);
void njCnkMotionData2(NJS_CNK_OBJECT *object);
void njCnkMotionData3(NJS_CNK_OBJECT *object);
void njCnkMotionData4(NJS_CNK_OBJECT *object);
/* NOLINTEND(misc-use-internal-linkage) */

void (*_nj_cnk_motion_data_func_table_[NODE_STEPS])(NJS_CNK_OBJECT *object) = {
    njCnkMotionData0, njCnkMotionData1, njCnkMotionData2,
    njCnkMotionData3, njCnkMotionData4,
};
void (*_nj_cnk_motion_int_f_func_table_[INTERPOLATIONS])(NJS_MKEY_F *keys,
                                                         Uint32 index,
                                                         Uint32 nb,
                                                         Float *out) = {
    njCnkLinearMotionF,
    njCnkOverhauserMotionF,
};
void (*_nj_cnk_motion_int_a_func_table_[INTERPOLATIONS])(NJS_MKEY_A *keys,
                                                         Uint32 index,
                                                         Uint32 nb,
                                                         Angle *out) = {
    njCnkLinearMotionA,
    njCnkLinearMotionA,
};
void (*_nj_cnk_motion_int_a_func_table_old_[INTERPOLATIONS])(NJS_MKEY_A *keys,
                                                             Uint32 index,
                                                             Uint32 nb,
                                                             Angle *out) = {
    njCnkLinearMotionAOld,
    njCnkLinearMotionAOld,
};

void (*_nj_cnk_motion_data_func_)(NJS_CNK_OBJECT *object);
void (*_nj_cnk_motion_translate_)(NJS_CNK_OBJECT *object);
void (*_nj_cnk_motion_rotate_)(NJS_CNK_OBJECT *object);
void (*_nj_cnk_motion_rotate_qua_)(NJS_CNK_OBJECT *object);
void (*_nj_cnk_motion_scale_)(NJS_CNK_OBJECT *object);
void (*_nj_cnk_motion_rotate_zxy_)(NJS_CNK_OBJECT *object);
void (*_nj_cnk_motion_callback_)(NJS_CNK_OBJECT *object);

void njCnkLinearMotionQ(NJS_MKEY_QUAT *keys, Uint32 index, Uint32 nb,
                        Float *out)
{
#ifdef NONMATCHING
    /* faster: avoid % nb software division, divisor[2] stack init, redundant
     * FSRRA when span <= 0, and use SH4ZAM's shz_quat_nlerp directly */
    NJS_MKEY_QUAT *key = &keys[index];
    NJS_MKEY_QUAT *next = &keys[key_next(index, nb)];
    Sint32 span = (Sint32)(next->keyframe - key->keyframe);
    Float dt = _nj_motion_data_info_.frame - (Float)key->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;

    shz_quat_store_wxyz(shz_quat_nlerp(shz_quat_load_wxyz(key->key),
                                       shz_quat_load_wxyz(next->key), t),
                        out);
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_QUAT *key;
    NJS_MKEY_QUAT *next;
    Float t;
    Float s;
    Float dot;
    Float length2;
    Float scale;

    key = &keys[index];
    next = &keys[(index + 1) % nb];
    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motion_data_info_.frame - (Float)key->keyframe) /
        divisor[(Sint32)(next->keyframe - key->keyframe) > 0];
    s = 1.0F - t;
    dot = (key->key[0] * next->key[0]) + (key->key[1] * next->key[1]) +
          (key->key[2] * next->key[2]) + (key->key[3] * next->key[3]);
    if (dot < 0.0F) {
        /* @hack spelling: t multiplied by -1, where its negation would
         * do */
        t *= -1.0F;
    }
    out[0] = (key->key[0] * s) + (next->key[0] * t);
    out[1] = (key->key[1] * s) + (next->key[1] * t);
    out[2] = (key->key[2] * s) + (next->key[2] * t);
    out[3] = (key->key[3] * s) + (next->key[3] * t);
    /* @hack spelling: length2, the sum of the squares, set by a statement of
     * its own, where one expression would give scale */
    length2 = (out[0] * out[0]) + (out[1] * out[1]) + (out[2] * out[2]) +
              (out[3] * out[3]);
    scale = 1.0F / _builtin_sqrtf(length2);
    out[0] *= scale;
    out[1] *= scale;
    out[2] *= scale;
    out[3] *= scale;
#endif
}

void njCnkLinearMotionF(NJS_MKEY_F *keys, Uint32 index, Uint32 nb, Float *out)
{
#ifdef NONMATCHING
    /* faster: avoid % nb software division, divisor[2] stack init, and
     * redundant FSRRA when span <= 0; blend via SH4ZAM */
    NJS_MKEY_F *key = &keys[index];
    NJS_MKEY_F *next = &keys[key_next(index, nb)];
    Sint32 span = (Sint32)(next->keyframe - key->keyframe);
    Float dt = _nj_motion_data_info_.frame - (Float)key->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;

    shz_vec3_deref(out) =
        shz_vec3_lerp(shz_vec3_deref(key->key), shz_vec3_deref(next->key), t);
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_F *key;
    NJS_MKEY_F *next;
    Float t;
    Float s;

    key = &keys[index];
    next = &keys[(index + 1) % nb];
    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motion_data_info_.frame - (Float)key->keyframe) /
        divisor[(Sint32)(next->keyframe - key->keyframe) > 0];
    s = 1.0F - t;
    out[0] = (key->key[0] * s) + (next->key[0] * t);
    out[1] = (key->key[1] * s) + (next->key[1] * t);
    out[2] = (key->key[2] * s) + (next->key[2] * t);
#endif
}

void njCnkLinearMotionA(NJS_MKEY_A *keys, Uint32 index, Uint32 nb, Angle *out)
{
#ifdef NONMATCHING
    /* faster: avoid % nb software division, divisor[2] stack init, and
     * redundant FSRRA when span <= 0; blend via SH4ZAM */
    NJS_MKEY_A *key = &keys[index];
    NJS_MKEY_A *next = &keys[key_next(index, nb)];
    Sint32 span = (Sint32)(next->keyframe - key->keyframe);
    Float dt = _nj_motion_data_info_.frame - (Float)key->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;
    shz_vec3_t blend =
        shz_vec3_lerp(shz_vec3_init((Float)key->key[0], (Float)key->key[1],
                                    (Float)key->key[2]),
                      shz_vec3_init((Float)next->key[0], (Float)next->key[1],
                                    (Float)next->key[2]),
                      t);

    out[0] = (Angle)blend.x;
    out[1] = (Angle)blend.y;
    out[2] = (Angle)blend.z;
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_A *key;
    NJS_MKEY_A *next;
    Float t;
    Float s;

    key = &keys[index];
    next = &keys[(index + 1) % nb];
    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motion_data_info_.frame - (Float)key->keyframe) /
        divisor[(Sint32)(next->keyframe - key->keyframe) > 0];
    s = 1.0F - t;
    out[0] = (Angle)(((Float)key->key[0] * s) + ((Float)next->key[0] * t));
    out[1] = (Angle)(((Float)key->key[1] * s) + ((Float)next->key[1] * t));
    out[2] = (Angle)(((Float)key->key[2] * s) + ((Float)next->key[2] * t));
#endif
}

void njCnkOverhauserMotionF(NJS_MKEY_F *keys, Uint32 index, Uint32 nb,
                            Float *out)
{
#ifdef NONMATCHING
    /* faster: avoid 3x % nb software division, divisor[2] stack init, and
     * redundant FSRRA when span <= 0; weigh keys with SH4ZAM dot products */
    Uint32 next_i = key_next(index, nb);
    NJS_MKEY_F *before = &keys[key_prev(index, nb)];
    NJS_MKEY_F *key = &keys[index];
    NJS_MKEY_F *next = &keys[next_i];
    NJS_MKEY_F *after = &keys[key_next(next_i, nb)];
    Sint32 span = (Sint32)(next->keyframe - key->keyframe);
    Float dt = _nj_motion_data_info_.frame - (Float)key->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;
    Float t2 = t * t;
    Float t3 = t2 * t;
    Float wa = ((2.0F * t2) - t - t3) * 0.5F;
    Float wb = (1.5F * t3) - (2.5F * t2) + 1.0F;
    Float wc = (0.5F * t) - (1.5F * t3) + (2.0F * t2);
    Float wd = (t3 - t2) * 0.5F;

    shz_vec3_deref(out) = shz_vec4_dot3(
        shz_vec4_init(wa, wb, wc, wd),
        shz_vec4_init(before->key[0], key->key[0], next->key[0], after->key[0]),
        shz_vec4_init(before->key[1], key->key[1], next->key[1], after->key[1]),
        shz_vec4_init(before->key[2], key->key[2], next->key[2],
                      after->key[2]));
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_F *before;
    NJS_MKEY_F *key;
    NJS_MKEY_F *next;
    NJS_MKEY_F *after;
    Float t;
    Float t2;
    Float t3;
    /* the Catmull-Rom weights of before, key, next and after */
    Float wa;
    Float wb;
    Float wc;
    Float wd;

    before = &keys[(index + nb - 1) % nb];
    key = &keys[index];
    next = &keys[(index + 1) % nb];
    after = &keys[(index + 2) % nb];
    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motion_data_info_.frame - (Float)key->keyframe) /
        divisor[(Sint32)(next->keyframe - key->keyframe) > 0];
    t2 = t * t;
    t3 = t2 * t;
    wa = ((2.0F * t2) - t - t3) * 0.5F;
    wb = (1.5F * t3) - (2.5F * t2) + 1.0F;
    wc = (0.5F * t) - (1.5F * t3) + (2.0F * t2);
    wd = (t3 - t2) * 0.5F;
    out[0] = (wa * before->key[0]) + (wb * key->key[0]) + (wc * next->key[0]) +
             (wd * after->key[0]);
    out[1] = (wa * before->key[1]) + (wb * key->key[1]) + (wc * next->key[1]) +
             (wd * after->key[1]);
    out[2] = (wa * before->key[2]) + (wb * key->key[2]) + (wc * next->key[2]) +
             (wd * after->key[2]);
#endif
}

void njCnkOverhauserMotionA(NJS_MKEY_A *keys, Uint32 index, Uint32 nb,
                            Angle *out)
{
#ifdef NONMATCHING
    /* faster: avoid 3x % nb software division, divisor[2] stack init, and
     * redundant FSRRA when span <= 0; weigh keys with SH4ZAM dot products */
    Uint32 next_i = key_next(index, nb);
    NJS_MKEY_A *before = &keys[key_prev(index, nb)];
    NJS_MKEY_A *key = &keys[index];
    NJS_MKEY_A *next = &keys[next_i];
    NJS_MKEY_A *after = &keys[key_next(next_i, nb)];
    Sint32 span = (Sint32)(next->keyframe - key->keyframe);
    Float dt = _nj_motion_data_info_.frame - (Float)key->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;
    Float t2 = t * t;
    Float t3 = t2 * t;
    Float wa = ((2.0F * t2) - t - t3) * 0.5F;
    Float wb = (1.5F * t3) - (2.5F * t2) + 1.0F;
    Float wc = (0.5F * t) - (1.5F * t3) + (2.0F * t2);
    Float wd = (t3 - t2) * 0.5F;
    shz_vec3_t blend =
        shz_vec4_dot3(shz_vec4_init(wa, wb, wc, wd),
                      shz_vec4_init((Float)before->key[0], (Float)key->key[0],
                                    (Float)next->key[0], (Float)after->key[0]),
                      shz_vec4_init((Float)before->key[1], (Float)key->key[1],
                                    (Float)next->key[1], (Float)after->key[1]),
                      shz_vec4_init((Float)before->key[2], (Float)key->key[2],
                                    (Float)next->key[2], (Float)after->key[2]));

    out[0] = (Angle)blend.x;
    out[1] = (Angle)blend.y;
    out[2] = (Angle)blend.z;
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_A *before;
    NJS_MKEY_A *key;
    NJS_MKEY_A *next;
    NJS_MKEY_A *after;
    Float t;
    Float t2;
    Float t3;
    /* the Catmull-Rom weights of before, key, next and after */
    Float wa;
    Float wb;
    Float wc;
    Float wd;

    before = &keys[(index + nb - 1) % nb];
    key = &keys[index];
    next = &keys[(index + 1) % nb];
    after = &keys[(index + 2) % nb];
    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motion_data_info_.frame - (Float)key->keyframe) /
        divisor[(Sint32)(next->keyframe - key->keyframe) > 0];
    t2 = t * t;
    t3 = t2 * t;
    wa = ((2.0F * t2) - t - t3) * 0.5F;
    wb = (1.5F * t3) - (2.5F * t2) + 1.0F;
    wc = (0.5F * t) - (1.5F * t3) + (2.0F * t2);
    wd = (t3 - t2) * 0.5F;
    out[0] = (Angle)((wa * (Float)before->key[0]) + (wb * (Float)key->key[0]) +
                     (wc * (Float)next->key[0]) + (wd * (Float)after->key[0]));
    out[1] = (Angle)((wa * (Float)before->key[1]) + (wb * (Float)key->key[1]) +
                     (wc * (Float)next->key[1]) + (wd * (Float)after->key[1]));
    out[2] = (Angle)((wa * (Float)before->key[2]) + (wb * (Float)key->key[2]) +
                     (wc * (Float)next->key[2]) + (wd * (Float)after->key[2]));
#endif
}

void njCnkBezierMotionF(NJS_MKEY_F *keys, Uint32 index, Uint32 nb, Float *out)
{
    NJS_MKEY_F *before;
    NJS_MKEY_F *key;
    NJS_MKEY_F *next;
    NJS_MKEY_F *after;
    /* the frames from before to key, next to after, and key to next */
    Float span_before;
    Float span_after;
    Float span;
    /* the weights of the slopes before key and after next in their keys'
     * tangents */
    Float before_weight;
    Float after_weight;
    Float third;
    Float t;
    Float t2;
    Float b3;
    Float s;
    Float s2;
    Float b0;
    Float b1;
    Float b2;
    Float d;
    Float d_before;
    Float d_after;
    Float tangent;
    Float next_tangent;
    Float p1;
    Float p2;
    Uint32 i;

    before = &keys[(index + nb - 1) % nb];
    key = &keys[index];
    next = &keys[(index + 1) % nb];
    after = &keys[(index + 2) % nb];
    span = (Float)next->keyframe - (Float)key->keyframe;
    if (span <= 0.0F) {
        span = 1.0F;
    }
    span_after = (Float)after->keyframe - (Float)next->keyframe;
    if (span_after <= 0.0F) {
        span_after = 1.0F;
    }
    span_before = (Float)key->keyframe - (Float)before->keyframe;
    if (span_before <= 0.0F) {
        span_before = 1.0F;
    }
    t = SPAN_DIV(_nj_motion_data_info_.frame - (Float)key->keyframe, span);
    third = span * THIRD;
    after_weight = SPAN_DIV(span, span_after + span);
    before_weight = SPAN_DIV(span, span_before + span);
    s = 1.0F - t;
    t2 = t * t;
    s2 = s * s;
    /* b0 to b3 are the Bernstein weights of key, the two control points and
     * next */
    b3 = t * t2;
    b0 = s * s2;
    b1 = t * s2 * 3.0F;
    b2 = t2 * s * 3.0F;
    if (index == nb - 2) {
        for (i = 0; i < 3; i++) {
            d = next->key[i] - key->key[i];
            d_before = key->key[i] - before->key[i];
            tangent = SPAN_DIV((1.0F - before_weight) * d, span) +
                      SPAN_DIV(before_weight * d_before, span_before);
            next_tangent = SPAN_DIV((before_weight + 1.0F) * d, span) -
                           SPAN_DIV(before_weight * d_before, span_before);
            p1 = key->key[i] + (tangent * third);
            p2 = next->key[i] - (third * next_tangent);
            out[i] = (b0 * key->key[i]) + (b1 * p1) + (b2 * p2) +
                     (b3 * next->key[i]);
        }
    } else if (index == 0) {
        for (i = 0; i < 3; i++) {
            d = next->key[i] - key->key[i];
            d_after = after->key[i] - next->key[i];
            tangent = SPAN_DIV((after_weight + 1.0F) * d, span) -
                      SPAN_DIV(after_weight * d_after, span_after);
            next_tangent = SPAN_DIV((1.0F - after_weight) * d, span) +
                           SPAN_DIV(after_weight * d_after, span_after);
            p1 = key->key[i] + (tangent * third);
            p2 = next->key[i] - (third * next_tangent);
            out[i] = (b0 * key->key[i]) + (b1 * p1) + (b2 * p2) +
                     (b3 * next->key[i]);
        }
    } else {
        for (i = 0; i < 3; i++) {
            d = next->key[i] - key->key[i];
            d_before = key->key[i] - before->key[i];
            d_after = after->key[i] - next->key[i];
            tangent = SPAN_DIV((1.0F - before_weight) * d, span) +
                      SPAN_DIV(before_weight * d_before, span_before);
            next_tangent = SPAN_DIV((1.0F - after_weight) * d, span) +
                           SPAN_DIV(after_weight * d_after, span_after);
            p1 = key->key[i] + (tangent * third);
            p2 = next->key[i] - (third * next_tangent);
            out[i] = (b0 * key->key[i]) + (b1 * p1) + (b2 * p2) +
                     (b3 * next->key[i]);
        }
    }
}

void njCnkBezierMotionA(NJS_MKEY_A *keys, Uint32 index, Uint32 nb, Angle *out)
{
    NJS_MKEY_A *before;
    NJS_MKEY_A *key;
    NJS_MKEY_A *next;
    NJS_MKEY_A *after;
    /* the frames from before to key, next to after, and key to next */
    Float span_before;
    Float span_after;
    Float span;
    /* the weights of the slopes before key and after next in their keys'
     * tangents */
    Float before_weight;
    Float after_weight;
    Float third;
    Float t;
    Float t2;
    Float b3;
    Float s;
    Float s2;
    Float b0;
    Float b1;
    Float b2;
    Float d;
    Float d_before;
    Float d_after;
    Float tangent;
    Float next_tangent;
    Float p1;
    Float p2;
    Uint32 i;

    before = &keys[(index + nb - 1) % nb];
    key = &keys[index];
    next = &keys[(index + 1) % nb];
    after = &keys[(index + 2) % nb];
    span = (Float)next->keyframe - (Float)key->keyframe;
    if (span <= 0.0F) {
        span = 1.0F;
    }
    span_after = (Float)after->keyframe - (Float)next->keyframe;
    if (span_after <= 0.0F) {
        span_after = 1.0F;
    }
    span_before = (Float)key->keyframe - (Float)before->keyframe;
    if (span_before <= 0.0F) {
        span_before = 1.0F;
    }
    t = SPAN_DIV(_nj_motion_data_info_.frame - (Float)key->keyframe, span);
    third = span * THIRD;
    after_weight = SPAN_DIV(span, span_after + span);
    before_weight = SPAN_DIV(span, span_before + span);
    s = 1.0F - t;
    t2 = t * t;
    s2 = s * s;
    /* b0 to b3 are the Bernstein weights of key, the two control points and
     * next */
    b3 = t * t2;
    b0 = s * s2;
    b1 = t * s2 * 3.0F;
    b2 = t2 * s * 3.0F;
    if (index == nb - 2) {
        for (i = 0; i < 3; i++) {
            d = (Float)(next->key[i] - key->key[i]);
            d_before = (Float)(key->key[i] - before->key[i]);
            tangent = SPAN_DIV((1.0F - before_weight) * d, span) +
                      SPAN_DIV(before_weight * d_before, span_before);
            next_tangent = SPAN_DIV((before_weight + 1.0F) * d, span) -
                           SPAN_DIV(before_weight * d_before, span_before);
            p1 = (Float)key->key[i] + (tangent * third);
            p2 = (Float)next->key[i] - (third * next_tangent);
            out[i] = (Angle)((b0 * (Float)key->key[i]) + (b1 * p1) + (b2 * p2) +
                             (b3 * (Float)next->key[i]));
        }
    } else if (index == 0) {
        for (i = 0; i < 3; i++) {
            d = (Float)(next->key[i] - key->key[i]);
            d_after = (Float)(after->key[i] - next->key[i]);
            tangent = SPAN_DIV((after_weight + 1.0F) * d, span) -
                      SPAN_DIV(after_weight * d_after, span_after);
            next_tangent = SPAN_DIV((1.0F - after_weight) * d, span) +
                           SPAN_DIV(after_weight * d_after, span_after);
            p1 = (Float)key->key[i] + (tangent * third);
            p2 = (Float)next->key[i] - (third * next_tangent);
            out[i] = (Angle)((b0 * (Float)key->key[i]) + (b1 * p1) + (b2 * p2) +
                             (b3 * (Float)next->key[i]));
        }
    } else {
        for (i = 0; i < 3; i++) {
            d = (Float)(next->key[i] - key->key[i]);
            d_before = (Float)(key->key[i] - before->key[i]);
            d_after = (Float)(after->key[i] - next->key[i]);
            tangent = SPAN_DIV((1.0F - before_weight) * d, span) +
                      SPAN_DIV(before_weight * d_before, span_before);
            next_tangent = SPAN_DIV((1.0F - after_weight) * d, span) +
                           SPAN_DIV(after_weight * d_after, span_after);
            p1 = (Float)key->key[i] + (tangent * third);
            p2 = (Float)next->key[i] - (third * next_tangent);
            out[i] = (Angle)((b0 * (Float)key->key[i]) + (b1 * p1) + (b2 * p2) +
                             (b3 * (Float)next->key[i]));
        }
    }
}

void njCnkMotionIntTranslate(NJS_CNK_OBJECT *object)
{
    NJS_MKEY_F *keys;
    Uint32 nb;
    Uint32 low;
    Uint32 high;
    Uint32 middle;
    Uint32 frame;
    Float value[3];

    keys = _nj_motion_data_info_.p[_nj_motion_data_info_.factor];
    if (keys) {
        nb = _nj_motion_data_info_.nb[_nj_motion_data_info_.factor];
        low = 0;
        high = nb;
        frame = (Uint32)_nj_motion_data_info_.frame;
        while (high - low > 1) {
            middle = (low + high) >> 1;
            if (frame >= keys[middle].keyframe) {
                low = middle;
            } else {
                high = middle;
            }
        }
        _nj_motion_int_f_func_(keys, low, nb, value);
        njTranslateEx((NJS_VECTOR *)value);
    } else {
#ifdef NONMATCHING
        /* faster: skip zero translation without relying on NJD_EVAL_UNIT_POS */
        if (object->pos[0] != 0.0F || object->pos[1] != 0.0F ||
            object->pos[2] != 0.0F) {
            njTranslateEx((NJS_VECTOR *)object->pos);
        }
#else
        njTranslateEx((NJS_VECTOR *)object->pos);
#endif
    }
    _nj_motion_data_info_.factor++;
}

void njCnkMotionIntScale(NJS_CNK_OBJECT *object)
{
    NJS_MKEY_F *keys;
    Uint32 nb;
    Uint32 low;
    Uint32 high;
    Uint32 middle;
    Uint32 frame;
    Float value[3];

    keys = _nj_motion_data_info_.p[_nj_motion_data_info_.factor];
    if (keys) {
        nb = _nj_motion_data_info_.nb[_nj_motion_data_info_.factor];
        low = 0;
        high = nb;
        frame = (Uint32)_nj_motion_data_info_.frame;
        while (high - low > 1) {
            middle = (low + high) >> 1;
            if (frame >= keys[middle].keyframe) {
                low = middle;
            } else {
                high = middle;
            }
        }
        _nj_motion_int_f_func_(keys, low, nb, value);
        njScaleEx((NJS_VECTOR *)value);
    } else {
#ifdef NONMATCHING
        /* faster: skip unit scale without relying on NJD_EVAL_UNIT_SCL */
        if (object->scl[0] != 1.0F || object->scl[1] != 1.0F ||
            object->scl[2] != 1.0F) {
            njScaleEx((NJS_VECTOR *)object->scl);
        }
#else
        njScaleEx((NJS_VECTOR *)object->scl);
#endif
    }
    _nj_motion_data_info_.factor++;
}

void njCnkMotionIntRotateXYZ(NJS_CNK_OBJECT *object)
{
    NJS_MKEY_A *keys;
    Uint32 nb;
    Uint32 low;
    Uint32 high;
    Uint32 middle;
    Uint32 frame;
    Angle value[3];

    keys = _nj_motion_data_info_.p[_nj_motion_data_info_.factor];
    if (keys) {
        nb = _nj_motion_data_info_.nb[_nj_motion_data_info_.factor];
        low = 0;
        high = nb;
        frame = (Uint32)_nj_motion_data_info_.frame;
        while (high - low > 1) {
            middle = (low + high) >> 1;
            if (frame >= keys[middle].keyframe) {
                low = middle;
            } else {
                high = middle;
            }
        }
        _nj_motion_int_a_func_(keys, low, nb, value);
        njRotateEx(value, 0);
    } else {
        njRotateEx(object->ang, 0);
    }
    _nj_motion_data_info_.factor++;
}

void njCnkMotionIntRotateZXY(NJS_CNK_OBJECT *object)
{
    NJS_MKEY_A *keys;
    Uint32 nb;
    Uint32 low;
    Uint32 high;
    Uint32 middle;
    Uint32 frame;
    Angle value[3];

    keys = _nj_motion_data_info_.p[_nj_motion_data_info_.factor];
    if (keys) {
        nb = _nj_motion_data_info_.nb[_nj_motion_data_info_.factor];
        low = 0;
        high = nb;
        frame = (Uint32)_nj_motion_data_info_.frame;
        while (high - low > 1) {
            middle = (low + high) >> 1;
            if (frame >= keys[middle].keyframe) {
                low = middle;
            } else {
                high = middle;
            }
        }
        _nj_motion_int_a_func_(keys, low, nb, value);
        njRotateEx(value, 1);
    } else {
        njRotateEx(object->ang, 1);
    }
    _nj_motion_data_info_.factor++;
}

void njCnkMotionIntQuaternion(NJS_CNK_OBJECT *object)
{
    NJS_MKEY_QUAT *keys;
    Uint32 nb;
    Uint32 low;
    Uint32 high;
    Uint32 middle;
    Uint32 frame;
    NJS_QUATERNION value;

    keys = _nj_motion_data_info_.p[_nj_motion_data_info_.factor];
    if (keys) {
        nb = _nj_motion_data_info_.nb[_nj_motion_data_info_.factor];
        low = 0;
        high = nb;
        frame = (Uint32)_nj_motion_data_info_.frame;
        while (high - low > 1) {
            middle = (low + high) >> 1;
            if (frame >= keys[middle].keyframe) {
                low = middle;
            } else {
                high = middle;
            }
        }
        njCnkLinearMotionQ(keys, low, nb, (Float *)&value);
        njQuaternionEx(&value);
    } else {
        njRotateEx(object->ang, object->evalflags & NJD_EVAL_ZXY_ANG);
    }
    _nj_motion_data_info_.factor++;
}

void njCnkMotionObjTranslate(NJS_CNK_OBJECT *object)
{
#ifdef NONMATCHING
    /* faster: skip zero translation without relying on NJD_EVAL_UNIT_POS */
    if (object->pos[0] != 0.0F || object->pos[1] != 0.0F ||
        object->pos[2] != 0.0F) {
        njTranslateEx((NJS_VECTOR *)object->pos);
    }
#else
    njTranslateEx((NJS_VECTOR *)object->pos);
#endif
}

void njCnkMotionObjRotateXYZ(NJS_CNK_OBJECT *object)
{
    njRotateEx(object->ang, 0);
}

void njCnkMotionObjRotateZXY(NJS_CNK_OBJECT *object)
{
    njRotateEx(object->ang, 1);
}

void njCnkMotionObjRotate(NJS_CNK_OBJECT *object)
{
    njRotateEx(object->ang, object->evalflags & NJD_EVAL_ZXY_ANG);
}

void njCnkMotionObjScale(NJS_CNK_OBJECT *object)
{
#ifdef NONMATCHING
    /* faster: skip unit scale without relying on NJD_EVAL_UNIT_SCL */
    if (object->scl[0] != 1.0F || object->scl[1] != 1.0F ||
        object->scl[2] != 1.0F) {
        njScaleEx((NJS_VECTOR *)object->scl);
    }
#else
    njScaleEx((NJS_VECTOR *)object->scl);
#endif
}

void njCnkMotionData0(NJS_CNK_OBJECT *object)
{
    _nj_cnk_motion_translate_(object);
    _nj_cnk_motion_rotate_(object);
    _nj_cnk_motion_scale_(object);
}

void njCnkMotionData1(NJS_CNK_OBJECT *object)
{
    NJS_MDATA1 *entry = _nj_motion_data_info_.mdata;

    _nj_motion_data_info_.p = entry->p;
    _nj_motion_data_info_.nb = entry->nb;
    _nj_motion_data_info_.factor = 0;
    _nj_cnk_motion_translate_(object);
    _nj_cnk_motion_rotate_(object);
    _nj_cnk_motion_scale_(object);
    /* @hack spelling: entry stepped on, then stored, where a store of
     * entry + 1 would do */
    entry++;
    _nj_motion_data_info_.mdata = entry;
}

void njCnkMotionData2(NJS_CNK_OBJECT *object)
{
    NJS_MDATA2 *entry = _nj_motion_data_info_.mdata;

    _nj_motion_data_info_.p = entry->p;
    _nj_motion_data_info_.nb = entry->nb;
    _nj_motion_data_info_.factor = 0;
    _nj_cnk_motion_translate_(object);
    _nj_cnk_motion_rotate_(object);
    _nj_cnk_motion_scale_(object);
    /* @hack spelling: entry stepped on, then stored, where a store of
     * entry + 1 would do */
    entry++;
    _nj_motion_data_info_.mdata = entry;
}

void njCnkMotionData3(NJS_CNK_OBJECT *object)
{
    NJS_MDATA3 *entry = _nj_motion_data_info_.mdata;

    _nj_motion_data_info_.p = entry->p;
    _nj_motion_data_info_.nb = entry->nb;
    _nj_motion_data_info_.factor = 0;
    _nj_cnk_motion_translate_(object);
    _nj_cnk_motion_rotate_(object);
    _nj_cnk_motion_scale_(object);
    /* @hack spelling: entry stepped on, then stored, where a store of
     * entry + 1 would do */
    entry++;
    _nj_motion_data_info_.mdata = entry;
}

void njCnkMotionData4(NJS_CNK_OBJECT *object)
{
    NJS_MDATA4 *entry = _nj_motion_data_info_.mdata;

    _nj_motion_data_info_.p = entry->p;
    _nj_motion_data_info_.nb = entry->nb;
    _nj_motion_data_info_.factor = 0;
    _nj_cnk_motion_translate_(object);
    _nj_cnk_motion_rotate_(object);
    _nj_cnk_motion_scale_(object);
    /* @hack spelling: entry stepped on, then stored, where a store of
     * entry + 1 would do */
    entry++;
    _nj_motion_data_info_.mdata = entry;
}

void njCnkSetMotionCallback(void (*func)(NJS_CNK_OBJECT *object))
{
    _nj_cnk_motion_callback_ = func;
}

void njCnkLinearMotionAOld(NJS_MKEY_A *keys, Uint32 index, Uint32 nb,
                           Angle *out)
{
#ifdef NONMATCHING
    /* faster: avoid % nb software division, divisor[2] stack init, and
     * redundant FSRRA when span <= 0; blend via SH4ZAM */
    NJS_MKEY_A *key = &keys[index];
    NJS_MKEY_A *next = &keys[key_next(index, nb)];
    Sint32 span = (Sint32)(next->keyframe - key->keyframe);
    Float dt = _nj_motion_data_info_.frame - (Float)key->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;
    Angle x;
    Angle y;
    Angle z;
    shz_vec3_t blend;

    x = next->key[0] - key->key[0];
    if (x > HALF_TURN) {
        x -= TURN;
    } else if (x < -HALF_TURN) {
        x += TURN;
    }
    x += key->key[0];
    y = next->key[1] - key->key[1];
    if (y > HALF_TURN) {
        y -= TURN;
    } else if (y < -HALF_TURN) {
        y += TURN;
    }
    y += key->key[1];
    z = next->key[2] - key->key[2];
    if (z > HALF_TURN) {
        z -= TURN;
    } else if (z < -HALF_TURN) {
        z += TURN;
    }
    z += key->key[2];
    blend = shz_vec3_lerp(shz_vec3_init((Float)key->key[0], (Float)key->key[1],
                                        (Float)key->key[2]),
                          shz_vec3_init((Float)x, (Float)y, (Float)z), t);
    out[0] = (Angle)blend.x;
    out[1] = (Angle)blend.y;
    out[2] = (Angle)blend.z;
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_A *key;
    NJS_MKEY_A *next;
    Float t;
    Float s;
    /* the next key's angles. each is moved a turn toward key's where the two
     * lie over half a turn apart */
    Angle x;
    Angle y;
    Angle z;

    key = &keys[index];
    next = &keys[(index + 1) % nb];
    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motion_data_info_.frame - (Float)key->keyframe) /
        divisor[(Sint32)(next->keyframe - key->keyframe) > 0];
    s = 1.0F - t;
    x = next->key[0] - key->key[0];
    if (x > HALF_TURN) {
        x -= TURN;
    } else if (x < -HALF_TURN) {
        x += TURN;
    }
    x += key->key[0];
    y = next->key[1] - key->key[1];
    if (y > HALF_TURN) {
        y -= TURN;
    } else if (y < -HALF_TURN) {
        y += TURN;
    }
    y += key->key[1];
    z = next->key[2] - key->key[2];
    if (z > HALF_TURN) {
        z -= TURN;
    } else if (z < -HALF_TURN) {
        z += TURN;
    }
    z += key->key[2];
    out[0] = (Angle)(((Float)key->key[0] * s) + ((Float)x * t));
    out[1] = (Angle)(((Float)key->key[1] * s) + ((Float)y * t));
    out[2] = (Angle)(((Float)key->key[2] * s) + ((Float)z * t));
#endif
}

void njCnkBezierMotionAOld(NJS_MKEY_A *keys, Uint32 index, Uint32 nb,
                           Angle *out)
{
    NJS_MKEY_A *before;
    NJS_MKEY_A *key;
    NJS_MKEY_A *next;
    NJS_MKEY_A *after;
    /* the frames from before to key, next to after, and key to next */
    Float span_before;
    Float span_after;
    Float span;
    /* the weights of the slopes before key and after next in their keys'
     * tangents */
    Float before_weight;
    Float after_weight;
    Float third;
    Float t;
    Float t2;
    Float b3;
    Float s;
    Float s2;
    Float b0;
    Float b1;
    Float b2;
    Float d;
    Float d_before;
    Float d_after;
    Float tangent;
    Float next_tangent;
    Float p1;
    Float p2;
    /* key's angle, and the next key's. the next key's gains a turn where it
     * lies half a turn or more below key's. it loses one where it lies over
     * half a turn above */
    Float key_ang;
    Float next_ang;
    Uint32 i;

    before = &keys[(index + nb - 1) % nb];
    key = &keys[index];
    next = &keys[(index + 1) % nb];
    after = &keys[(index + 2) % nb];
    span = (Float)next->keyframe - (Float)key->keyframe;
    if (span <= 0.0F) {
        span = 1.0F;
    }
    span_after = (Float)after->keyframe - (Float)next->keyframe;
    if (span_after <= 0.0F) {
        span_after = 1.0F;
    }
    span_before = (Float)key->keyframe - (Float)before->keyframe;
    if (span_before <= 0.0F) {
        span_before = 1.0F;
    }
    t = SPAN_DIV(_nj_motion_data_info_.frame - (Float)key->keyframe, span);
    third = span * THIRD;
    after_weight = SPAN_DIV(span, span_after + span);
    before_weight = SPAN_DIV(span, span_before + span);
    s = 1.0F - t;
    t2 = t * t;
    s2 = s * s;
    /* b0 to b3 are the Bernstein weights of key, the two control points and
     * next */
    b3 = t * t2;
    b0 = s * s2;
    b1 = t * s2 * 3.0F;
    b2 = t2 * s * 3.0F;
    if (index == nb - 2) {
        for (i = 0; i < 3; i++) {
            key_ang = (Float)key->key[i];
            next_ang = (Float)next->key[i];
            d = next_ang - key_ang;
            d_before = (Float)(key->key[i] - before->key[i]);
            if (d > HALF_TURN_F) {
                d -= TURN_F;
            } else if (d <= -HALF_TURN_F) {
                d += TURN_F;
            }
            next_ang = d + key_ang;
            if (d_before > HALF_TURN_F) {
                d_before -= TURN_F;
            } else if (d_before <= -HALF_TURN_F) {
                d_before += TURN_F;
            }
            tangent = SPAN_DIV((1.0F - before_weight) * d, span) +
                      SPAN_DIV(before_weight * d_before, span_before);
            next_tangent = SPAN_DIV((before_weight + 1.0F) * d, span) -
                           SPAN_DIV(before_weight * d_before, span_before);
            p1 = key_ang + (third * tangent);
            p2 = next_ang - (third * next_tangent);
            out[i] = (Angle)((b0 * key_ang) + (b1 * p1) + (b2 * p2) +
                             (b3 * next_ang));
        }
    } else if (index == 0) {
        for (i = 0; i < 3; i++) {
            key_ang = (Float)key->key[i];
            next_ang = (Float)next->key[i];
            d = next_ang - key_ang;
            d_after = (Float)(after->key[i] - next->key[i]);
            if (d > HALF_TURN_F) {
                d -= TURN_F;
            } else if (d <= -HALF_TURN_F) {
                d += TURN_F;
            }
            next_ang = d + key_ang;
            if (d_after > HALF_TURN_F) {
                d_after -= TURN_F;
            } else if (d_after <= -HALF_TURN_F) {
                d_after += TURN_F;
            }
            tangent = SPAN_DIV((after_weight + 1.0F) * d, span) -
                      SPAN_DIV(after_weight * d_after, span_after);
            next_tangent = SPAN_DIV((1.0F - after_weight) * d, span) +
                           SPAN_DIV(after_weight * d_after, span_after);
            p1 = key_ang + (third * tangent);
            p2 = next_ang - (third * next_tangent);
            out[i] = (Angle)((b0 * key_ang) + (b1 * p1) + (b2 * p2) +
                             (b3 * next_ang));
        }
    } else {
        for (i = 0; i < 3; i++) {
            key_ang = (Float)key->key[i];
            next_ang = (Float)next->key[i];
            d = next_ang - key_ang;
            d_before = (Float)(key->key[i] - before->key[i]);
            d_after = (Float)(after->key[i] - next->key[i]);
            if (d > HALF_TURN_F) {
                d -= TURN_F;
            } else if (d <= -HALF_TURN_F) {
                d += TURN_F;
            }
            next_ang = d + key_ang;
            if (d_before > HALF_TURN_F) {
                d_before -= TURN_F;
            } else if (d_before <= -HALF_TURN_F) {
                d_before += TURN_F;
            }
            if (d_after > HALF_TURN_F) {
                d_after -= TURN_F;
            } else if (d_after <= -HALF_TURN_F) {
                d_after += TURN_F;
            }
            tangent = SPAN_DIV((1.0F - before_weight) * d, span) +
                      SPAN_DIV(before_weight * d_before, span_before);
            next_tangent = SPAN_DIV((1.0F - after_weight) * d, span) +
                           SPAN_DIV(after_weight * d_after, span_after);
            p1 = key_ang + (third * tangent);
            p2 = next_ang - (third * next_tangent);
            out[i] = (Angle)((b0 * key_ang) + (b1 * p1) + (b2 * p2) +
                             (b3 * next_ang));
        }
    }
}
