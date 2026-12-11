/* the chunk motion links' steps, their interpolations between keys and
 * between the two slots, and njCnkMakeMotionLink */
#include <nj_cnk_motlink.h>
#include <nj_motion.h>
#include <ninja.h>
#include <sg_xpt.h>

/* slot's bit in an int flag such as _nj_pos_int_flag_, and both slots' */
#define SLOT_BIT(slot) ((slot) + 1)
#define BOTH_SLOTS 3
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

/* the member exports these functions and data, though no header of the SDK
 * declares them */
/* NOLINTBEGIN(misc-use-internal-linkage) */
/* set q to the quaternion of a rotation, in NJS_QUATERNION's order. the
 * rotation is by ang[2] about z, then by ang[1] about y, then by ang[0] about
 * x. where zxy isn't 0, ang[1] and ang[2] trade places.
 *
 * the shipped body takes q's real part as half the square root of 1 plus the
 * trace of the rotation's matrix. each other part is a difference of two of
 * the matrix's elements, over 4 times the real part. near half a turn the
 * real part comes to 0 or near it, and the other parts divide by it, as the
 * bug tag in the body says. the GCC side gives the rotation's unit quaternion
 * at every turn. its real part may be negative, where the shipped body's
 * never is: q is then the negation of the shipped body's, the same rotation */
void njAng2Quat(const Angle *ang, Float *q, Sint32 zxy);
/* set out[0] to out[2] to the point at t of a Catmull-Rom curve. keys, index,
 * nb and t are as nj_motion.h says for its interpolations, at the current
 * slot's frame. the curve runs from key index's three floats to the next
 * key's. its tangent at a key is half of the key after it less the key before
 * it. the key before key 0 is the last. the three floats LINK_TANGENTS past out
 * get the curve's tangents at the two keys, blended by t.
 *
 * njCnkOverhauserMotLinkA does the same for three angles, as floats,
 * truncating each toward 0 */
void njCnkOverhauserMotLinkF(NJS_MKEY_F *keys, Uint32 index, Uint32 nb,
                             Float *out);
void njCnkOverhauserMotLinkA(NJS_MKEY_A *keys, Uint32 index, Uint32 nb,
                             Angle *out);
/* set out[0] to out[2] to the point at t of a cubic Bezier curve. keys, index,
 * nb and t are as nj_motion.h says for its interpolations, at the current
 * slot's frame. the curve runs from key index's three floats to the next key's.
 * the span is the frames between the two keys. the first inner control point
 * lies a third of the span along key index's tangent. the second lies as far
 * back along the next key's tangent.
 *
 * a key's tangent is a weighted mean of the slopes of the spans either side of
 * it. a span's slope is its change in value over its frames. each slope's
 * weight is the other span's frames over both spans' frames. where index is
 * nb - 2, the next key's tangent is twice the span's slope less key index's.
 * where index is 0 and not nb - 2, key index's tangent is twice that slope less
 * the next key's. a span of no frames, or a negative one, counts as one frame.
 *
 * njCnkBezierMotLinkA does the same for three angles, as floats, truncating
 * each toward 0. njCnkBezierMotLinkAOld first takes a turn from each difference
 * of two keys' angles above HALF_TURN. it adds a turn to each at -HALF_TURN or
 * below */
void njCnkBezierMotLinkF(NJS_MKEY_F *keys, Uint32 index, Uint32 nb, Float *out);
void njCnkBezierMotLinkA(NJS_MKEY_A *keys, Uint32 index, Uint32 nb, Angle *out);
void njCnkBezierMotLinkAOld(NJS_MKEY_A *keys, Uint32 index, Uint32 nb,
                            Angle *out);
/* set out as njCnkLinearMotionQ does, at the current slot's frame */
void njCnkLinearMotLinkQ(NJS_MKEY_QUAT *keys, Uint32 index, Uint32 nb,
                         Float *out);
/* set out to the two slots' quaternions blended by rate, as
 * njCnkLinearMotLinkQ blends two keys' by t. each slot's lies at LINK_QUA(slot)
 * in values */
void njCnkLinearIntQ(const Float *values, Float *out, Float rate);
/* set out to the point at rate of a cubic Hermite curve between the two
 * slots. values holds each slot's three floats and tangent as nj_cnk_motlink.h
 * lays out _nj_motion_link_pos_. njCnkHermiteIntA does the same for angles, as
 * floats, truncating each toward 0 */
void njCnkHermiteIntF(const Float *values, Float *out, Float rate);
void njCnkHermiteIntA(const Angle *values, Angle *out, Float rate);
/* the node steps of _nj_cnk_motlink_data_func_table_, for 0 to 4 factors */
void njCnkMotLinkData0(NJS_CNK_OBJECT *object);
void njCnkMotLinkData1(NJS_CNK_OBJECT *object);
void njCnkMotLinkData2(NJS_CNK_OBJECT *object);
void njCnkMotLinkData3(NJS_CNK_OBJECT *object);
void njCnkMotLinkData4(NJS_CNK_OBJECT *object);

void (*_nj_cnk_motlink_data_func_table_[NODE_STEPS])(NJS_CNK_OBJECT *object) = {
    njCnkMotLinkData0, njCnkMotLinkData1, njCnkMotLinkData2,
    njCnkMotLinkData3, njCnkMotLinkData4,
};
void (*_nj_cnk_motlink_int_f_func_table_[INTERPOLATIONS])(NJS_MKEY_F *keys,
                                                          Uint32 index,
                                                          Uint32 nb,
                                                          Float *out) = {
    njCnkLinearMotLinkF,
    njCnkOverhauserMotLinkF,
};
void (*_nj_cnk_motlink_int_a_func_table_[INTERPOLATIONS])(NJS_MKEY_A *keys,
                                                          Uint32 index,
                                                          Uint32 nb,
                                                          Angle *out) = {
    njCnkLinearMotLinkA,
    njCnkLinearMotLinkA,
};
void (*_nj_cnk_int_f_func_table_[INTERPOLATIONS])(const Float *values,
                                                  Float *out, Float rate) = {
    njCnkLinearIntF,
    njCnkHermiteIntF,
};
void (*_nj_cnk_int_a_func_table_[INTERPOLATIONS])(const Angle *values,
                                                  Angle *out, Float rate) = {
    njCnkLinearIntA,
    njCnkLinearIntA,
};
/* the angle tables of the Old interpolations. each holds the straight line's
 * njCnkLinearMotLinkAOld or njCnkLinearIntAOld in the spline's place too */
void (*_nj_cnk_motlink_int_a_func_table_old_[INTERPOLATIONS])(NJS_MKEY_A *keys,
                                                              Uint32 index,
                                                              Uint32 nb,
                                                              Angle *out) = {
    njCnkLinearMotLinkAOld,
    njCnkLinearMotLinkAOld,
};
void (*_nj_cnk_int_a_func_table_old_[INTERPOLATIONS])(const Angle *values,
                                                      Angle *out,
                                                      Float rate) = {
    njCnkLinearIntAOld,
    njCnkLinearIntAOld,
};
/* NOLINTEND(misc-use-internal-linkage) */

void (*_nj_cnk_motlink_data_func_[2])(NJS_CNK_OBJECT *object);
void (*_nj_cnk_motlink_translate_data_[2])(NJS_CNK_OBJECT *object);
void (*_nj_cnk_motlink_rotate_data_[2])(NJS_CNK_OBJECT *object);
void (*_nj_cnk_motlink_scale_data_[2])(NJS_CNK_OBJECT *object);

void njCnkLinearMotLinkF(NJS_MKEY_F *keys, Uint32 index, Uint32 nb, Float *out)
{
#ifdef NONMATCHING
    /* faster: avoid % nb software division, divisor[2] stack init, and
     * redundant FSRRA when span <= 0; blend via SH4ZAM */
    NJS_MKEY_F *key = &keys[index];
    NJS_MKEY_F *next = &keys[key_next(index, nb)];
    Sint32 span = (Sint32)(next->keyframe - key->keyframe);
    Float dt = _nj_motlink_data_info_[_nj_mot_current_data_].frame -
               (Float)key->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;

    shz_vec3_deref(out) =
        shz_vec3_lerp(shz_vec3_deref(key->key), shz_vec3_deref(next->key), t);
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_F *key = &keys[index];
    NJS_MKEY_F *next = &keys[(index + 1) % nb];
    Float t;
    Float s;

    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motlink_data_info_[_nj_mot_current_data_].frame -
         (Float)key->keyframe) /
        divisor[(Sint32)(next->keyframe - key->keyframe) > 0];
    s = 1.0F - t;
    out[0] = (key->key[0] * s) + (next->key[0] * t);
    out[1] = (key->key[1] * s) + (next->key[1] * t);
    out[2] = (key->key[2] * s) + (next->key[2] * t);
#endif
}

void njCnkLinearMotLinkA(NJS_MKEY_A *keys, Uint32 index, Uint32 nb, Angle *out)
{
#ifdef NONMATCHING
    /* faster: avoid % nb software division, divisor[2] stack init, and
     * redundant FSRRA when span <= 0; blend via SH4ZAM */
    NJS_MKEY_A *key = &keys[index];
    NJS_MKEY_A *next = &keys[key_next(index, nb)];
    Sint32 span = (Sint32)(next->keyframe - key->keyframe);
    Float dt = _nj_motlink_data_info_[_nj_mot_current_data_].frame -
               (Float)key->keyframe;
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
    NJS_MKEY_A *key = &keys[index];
    NJS_MKEY_A *next = &keys[(index + 1) % nb];
    Float t;
    Float s;

    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motlink_data_info_[_nj_mot_current_data_].frame -
         (Float)key->keyframe) /
        divisor[(Sint32)(next->keyframe - key->keyframe) > 0];
    s = 1.0F - t;
    out[0] = (Angle)(((Float)key->key[0] * s) + ((Float)next->key[0] * t));
    out[1] = (Angle)(((Float)key->key[1] * s) + ((Float)next->key[1] * t));
    out[2] = (Angle)(((Float)key->key[2] * s) + ((Float)next->key[2] * t));
#endif
}

void njAng2Quat(const Angle *ang, Float *q, Sint32 zxy)
{
    Angle about_x;
    Angle about_z;
    Angle about_y;
#ifdef NONMATCHING
#else
    /* the cosines and sines of the rotations about z, y and x, in that order */
    Float c[3];
    Float s[3];
    Float re;
    /* 1 plus the trace of the rotation's matrix */
    Float trace;
    /* each of q[1] to q[3] in turn, times 4 times the real part */
    Float numerator;
#endif

    /* @bug logic: rotates in another order than njRotateEx does for the same
     * angles. njRotateEx rotates by ang[0] about x first, or by ang[2] about
     * z first given zxy as its order. so where a link blends a slot of angles
     * with a slot of quaternions, a rate that picks the angles' slot poses
     * the node otherwise than that slot's motion does (FSUB FR1,FR3 at
     * 0x8c11f73c subtracts the sines' product in the trace, and MOV.L @R5,R12
     * at 0x8c11f6d2 takes ang[1] for the rotation about z under zxy) */
    about_x = ang[0];
    if (zxy) {
        about_z = ang[1];
        about_y = ang[2];
    } else {
        /* @hack spelling: about_y set before about_z, where the other arm's
         * order would do */
        about_y = ang[1];
        about_z = ang[2];
    }
#ifdef NONMATCHING
    /* this side keeps the result of the logic bug tag above, and repairs the
     * arithmetic one below. SH4ZAM's quaternion is the product of the turns'
     * about x, y and z, in that order, from FSCA of their half angles, which
     * an odd angle rounds by half a unit. it is the shipped body's rotation,
     * and a unit quaternion at every turn */
    shz_quat_store_wxyz(shz_quat_from_rotation_xyz_u16((uint16_t)about_x,
                                                       (uint16_t)about_y,
                                                       (uint16_t)about_z),
                        q);
#else
    c[0] = njCos(about_z);
    s[0] = njSin(about_z);
    c[1] = njCos(about_y);
    s[1] = njSin(about_y);
    c[2] = njCos(about_x);
    s[2] = njSin(about_x);
    /* @bug arithmetic: divides by 0 at half a turn, and loses the turn near
     * it. the game's FPSCR rounds to nearest, so FSCA's cosines there are 1
     * and -1, 1 plus the trace is 0, and 0.25F over its root is infinite. at
     * half a turn about x, q comes to (0, NaN, NaN, NaN), and a unit or two
     * short of it to (0, infinity, NaN, NaN), where the rotation's is
     * (0, 1, 0, 0). further off the sum cancels, and q falls short of unit
     * length (FSQRT FR4 at 0x8c11f74a, FDIV FR1,FR4 at 0x8c11f756) */
    trace = (c[0] * c[1]) - (s[0] * s[1] * s[2]) + (c[2] * c[1]) +
            (c[2] * c[0]) + 1.0F;
    re = _builtin_sqrtf(trace) * 0.5F;
    q[0] = re;
    /* @hack spelling: re reused for 0.25F / re, where a local of its own
     * would do */
    re = 0.25F / re;
    numerator = (s[2] * (c[0] + c[1])) + (s[0] * s[1] * c[2]);
    q[1] = re * numerator;
    numerator = (c[0] * s[1] * c[2]) - (s[0] * s[2]) + s[1];
    q[2] = re * numerator;
    numerator = (s[0] * (c[1] + c[2])) + (c[0] * s[1] * s[2]);
    q[3] = re * numerator;
#endif
}

void njCnkOverhauserMotLinkF(NJS_MKEY_F *keys, Uint32 index, Uint32 nb,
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
    Float dt = _nj_motlink_data_info_[_nj_mot_current_data_].frame -
               (Float)key->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;
    Float t2 = t * t;
    Float t3 = t2 * t;
    Float wa = ((2.0F * t2) - t - t3) * 0.5F;
    Float wb = (1.5F * t3) - (2.5F * t2) + 1.0F;
    Float wc = (0.5F * t) - (1.5F * t3) + (2.0F * t2);
    Float wd = (t3 - t2) * 0.5F;
    shz_vec4_t vx =
        shz_vec4_init(before->key[0], key->key[0], next->key[0], after->key[0]);
    shz_vec4_t vy =
        shz_vec4_init(before->key[1], key->key[1], next->key[1], after->key[1]);
    shz_vec4_t vz =
        shz_vec4_init(before->key[2], key->key[2], next->key[2], after->key[2]);
    Float s;

    shz_vec3_deref(&out[0]) =
        shz_vec4_dot3(shz_vec4_init(wa, wb, wc, wd), vx, vy, vz);
    t *= 0.5F;
    s = 0.5F - t;
    shz_vec3_deref(&out[LINK_TANGENTS]) =
        shz_vec4_dot3(shz_vec4_init(-s, -t, s, t), vx, vy, vz);
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_F *before = &keys[(index + nb - 1) % nb];
    NJS_MKEY_F *key = &keys[index];
    NJS_MKEY_F *next = &keys[(index + 1) % nb];
    NJS_MKEY_F *after = &keys[(index + 2) % nb];
    Float t;
    Float t2;
    Float t3;
    /* the Catmull-Rom weights of before, key, next and after */
    Float wa;
    Float wb;
    Float wc;
    Float wd;
    Float s;

    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motlink_data_info_[_nj_mot_current_data_].frame -
         (Float)key->keyframe) /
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
    t *= 0.5F;
    s = 0.5F - t;
    out[LINK_TANGENTS] = ((next->key[0] - before->key[0]) * s) +
                         ((after->key[0] - key->key[0]) * t);
    out[LINK_TANGENTS + 1] = ((next->key[1] - before->key[1]) * s) +
                             ((after->key[1] - key->key[1]) * t);
    out[LINK_TANGENTS + 2] = ((next->key[2] - before->key[2]) * s) +
                             ((after->key[2] - key->key[2]) * t);
#endif
}

void njCnkOverhauserMotLinkA(NJS_MKEY_A *keys, Uint32 index, Uint32 nb,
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
    Float dt = _nj_motlink_data_info_[_nj_mot_current_data_].frame -
               (Float)key->keyframe;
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
    Float s;
    shz_vec3_t tangents;

    out[0] = (Angle)blend.x;
    out[1] = (Angle)blend.y;
    out[2] = (Angle)blend.z;
    t *= 0.5F;
    s = 0.5F - t;
    tangents = shz_vec3_add(
        shz_vec3_scale(shz_vec3_init((Float)(next->key[0] - before->key[0]),
                                     (Float)(next->key[1] - before->key[1]),
                                     (Float)(next->key[2] - before->key[2])),
                       s),
        shz_vec3_scale(shz_vec3_init((Float)(after->key[0] - key->key[0]),
                                     (Float)(after->key[1] - key->key[1]),
                                     (Float)(after->key[2] - key->key[2])),
                       t));
    out[LINK_TANGENTS] = (Angle)tangents.x;
    out[LINK_TANGENTS + 1] = (Angle)tangents.y;
    out[LINK_TANGENTS + 2] = (Angle)tangents.z;
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_A *before = &keys[(index + nb - 1) % nb];
    NJS_MKEY_A *key = &keys[index];
    NJS_MKEY_A *next = &keys[(index + 1) % nb];
    NJS_MKEY_A *after = &keys[(index + 2) % nb];
    Float t;
    Float t2;
    Float t3;
    /* the Catmull-Rom weights of before, key, next and after */
    Float wa;
    Float wb;
    Float wc;
    Float wd;
    Float s;

    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motlink_data_info_[_nj_mot_current_data_].frame -
         (Float)key->keyframe) /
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
    t *= 0.5F;
    s = 0.5F - t;
    out[LINK_TANGENTS] = (Angle)(((Float)(next->key[0] - before->key[0]) * s) +
                                 ((Float)(after->key[0] - key->key[0]) * t));
    out[LINK_TANGENTS + 1] =
        (Angle)(((Float)(next->key[1] - before->key[1]) * s) +
                ((Float)(after->key[1] - key->key[1]) * t));
    out[LINK_TANGENTS + 2] =
        (Angle)(((Float)(next->key[2] - before->key[2]) * s) +
                ((Float)(after->key[2] - key->key[2]) * t));
#endif
}

void njCnkBezierMotLinkF(NJS_MKEY_F *keys, Uint32 index, Uint32 nb, Float *out)
{
    NJS_MKEY_F *before = &keys[(index + nb - 1) % nb];
    NJS_MKEY_F *key = &keys[index];
    NJS_MKEY_F *next = &keys[(index + 1) % nb];
    NJS_MKEY_F *after = &keys[(index + 2) % nb];
    /* the frames from next to after, before to key, and key to next */
    Float span_after;
    Float span_before;
    Float span;
    Float t;
    Float t2;
    Float s;
    Float s2;
    Float third;
    /* the weights of the slopes before key and after next in their keys'
     * tangents */
    Float before_weight;
    Float after_weight;
    Float b0;
    Float b1;
    Float b2;
    Float b3;
    Float d_before;
    Float d;
    Float d_after;
    Float tangent;
    Float next_tangent;
    Float p1;
    Float p2;
    Uint32 i;

    span = (Float)next->keyframe - (Float)key->keyframe;
    if (!(span > 0.0F)) {
        span = 1.0F;
    }
    span_after = (Float)after->keyframe - (Float)next->keyframe;
    if (!(span_after > 0.0F)) {
        span_after = 1.0F;
    }
    span_before = (Float)key->keyframe - (Float)before->keyframe;
    if (!(span_before > 0.0F)) {
        span_before = 1.0F;
    }
    t = SPAN_DIV(_nj_motlink_data_info_[_nj_mot_current_data_].frame -
                     (Float)key->keyframe,
                 span);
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
            p1 = key->key[i] + (third * tangent);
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
            p1 = key->key[i] + (third * tangent);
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
            p1 = key->key[i] + (third * tangent);
            p2 = next->key[i] - (third * next_tangent);
            out[i] = (b0 * key->key[i]) + (b1 * p1) + (b2 * p2) +
                     (b3 * next->key[i]);
        }
    }
}

void njCnkBezierMotLinkA(NJS_MKEY_A *keys, Uint32 index, Uint32 nb, Angle *out)
{
    NJS_MKEY_A *before = &keys[(index + nb - 1) % nb];
    NJS_MKEY_A *key = &keys[index];
    NJS_MKEY_A *next = &keys[(index + 1) % nb];
    NJS_MKEY_A *after = &keys[(index + 2) % nb];
    /* the frames from next to after, before to key, and key to next */
    Float span_after;
    Float span_before;
    Float span;
    Float t;
    Float t2;
    Float s;
    Float s2;
    Float third;
    /* the weights of the slopes before key and after next in their keys'
     * tangents */
    Float before_weight;
    Float after_weight;
    Float b0;
    Float b1;
    Float b2;
    Float b3;
    Float d_before;
    Float d;
    Float d_after;
    Float tangent;
    Float next_tangent;
    Float p1;
    Float p2;
    Uint32 i;

    span = (Float)next->keyframe - (Float)key->keyframe;
    if (!(span > 0.0F)) {
        span = 1.0F;
    }
    span_after = (Float)after->keyframe - (Float)next->keyframe;
    if (!(span_after > 0.0F)) {
        span_after = 1.0F;
    }
    span_before = (Float)key->keyframe - (Float)before->keyframe;
    if (!(span_before > 0.0F)) {
        span_before = 1.0F;
    }
    t = SPAN_DIV(_nj_motlink_data_info_[_nj_mot_current_data_].frame -
                     (Float)key->keyframe,
                 span);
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
            p1 = (Float)key->key[i] + (third * tangent);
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
            p1 = (Float)key->key[i] + (third * tangent);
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
            p1 = (Float)key->key[i] + (third * tangent);
            p2 = (Float)next->key[i] - (third * next_tangent);
            out[i] = (Angle)((b0 * (Float)key->key[i]) + (b1 * p1) + (b2 * p2) +
                             (b3 * (Float)next->key[i]));
        }
    }
}

void njCnkLinearMotLinkQ(NJS_MKEY_QUAT *keys, Uint32 index, Uint32 nb,
                         Float *out)
{
#ifdef NONMATCHING
    /* faster: avoid % nb software division, divisor[2] stack init, redundant
     * FSRRA when span <= 0, and use SH4ZAM's shz_quat_nlerp directly */
    NJS_MKEY_QUAT *key = &keys[index];
    NJS_MKEY_QUAT *next = &keys[key_next(index, nb)];
    Sint32 span = (Sint32)(next->keyframe - key->keyframe);
    Float dt = _nj_motlink_data_info_[_nj_mot_current_data_].frame -
               (Float)key->keyframe;
    Float t = (span > 0) ? shz_divf_fsrra(dt, (Float)span) : dt;

    shz_quat_store_wxyz(shz_quat_nlerp(shz_quat_load_wxyz(key->key),
                                       shz_quat_load_wxyz(next->key), t),
                        out);
#else
    /* @hack spelling: the divisor picked from an array of 1 and the span,
     * where a conditional would do */
    Float divisor[2] = {1.0F, 1.0F};
    NJS_MKEY_QUAT *key = &keys[index];
    NJS_MKEY_QUAT *next = &keys[(index + 1) % nb];
    Float t;
    Float s;
    Float dot;
    Float length2;
    Float scale;

    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motlink_data_info_[_nj_mot_current_data_].frame -
         (Float)key->keyframe) /
        divisor[(Sint32)(next->keyframe - key->keyframe) > 0];
    s = 1.0F - t;
    dot = (key->key[0] * next->key[0]) + (key->key[1] * next->key[1]) +
          (key->key[2] * next->key[2]) + (key->key[3] * next->key[3]);
    if (dot < 0.0F) {
        /* @hack spelling: t multiplied by -1, where its negation would do */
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

void njCnkLinearIntF(const Float *values, Float *out, Float rate)
{
    /* @hack spelling: t, a copy of rate, where rate itself would do */
    Float t = rate;
#ifdef NONMATCHING
#else
    Float s = 1.0F - rate;
#endif

#ifdef NONMATCHING
    /* faster: SH4ZAM's blend in place of the shipped products and sums */
    shz_vec3_deref(out) = shz_vec3_lerp(
        shz_vec3_deref(values), shz_vec3_deref(&values[LINK_VALUE(1)]), t);
#else
    out[0] = (values[0] * s) + (values[LINK_VALUE(1)] * t);
    out[1] = (values[1] * s) + (values[LINK_VALUE(1) + 1] * t);
    out[2] = (values[2] * s) + (values[LINK_VALUE(1) + 2] * t);
#endif
}

void njCnkLinearIntQ(const Float *values, Float *out, Float rate)
{
#ifdef NONMATCHING
    /* faster: use SH4ZAM's shz_quat_nlerp directly */
    shz_quat_store_wxyz(shz_quat_nlerp(shz_quat_load_wxyz(values),
                                       shz_quat_load_wxyz(&values[LINK_QUA(1)]),
                                       rate),
                        out);
#else
    /* @hack spelling: t, a copy of rate, where rate itself would do */
    Float t = rate;
    Float s = 1.0F - rate;
    Float dot;
    Float length2;
    Float scale;

    dot = (values[0] * values[LINK_QUA(1)]) +
          (values[1] * values[LINK_QUA(1) + 1]) +
          (values[2] * values[LINK_QUA(1) + 2]) +
          (values[3] * values[LINK_QUA(1) + 3]);
    if (dot < 0.0F) {
        /* @hack spelling: t multiplied by -1, where its negation would do */
        t *= -1.0F;
    }
    out[0] = (values[0] * s) + (values[LINK_QUA(1)] * t);
    out[1] = (values[1] * s) + (values[LINK_QUA(1) + 1] * t);
    out[2] = (values[2] * s) + (values[LINK_QUA(1) + 2] * t);
    out[3] = (values[3] * s) + (values[LINK_QUA(1) + 3] * t);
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

void njCnkLinearIntA(const Angle *values, Angle *out, Float rate)
{
    /* @hack spelling: t, a copy of rate, where rate itself would do */
    Float t = rate;
#ifdef NONMATCHING
#else
    Float s = 1.0F - rate;
#endif

#ifdef NONMATCHING
    /* faster: SH4ZAM's blend in place of the shipped products and sums */
    {
        shz_vec3_t blend = shz_vec3_lerp(
            shz_vec3_init((Float)values[0], (Float)values[1], (Float)values[2]),
            shz_vec3_init((Float)(&values[LINK_VALUE(1)])[0],
                          (Float)(&values[LINK_VALUE(1)])[1],
                          (Float)(&values[LINK_VALUE(1)])[2]),
            t);

        out[0] = (Angle)blend.x;
        out[1] = (Angle)blend.y;
        out[2] = (Angle)blend.z;
    }
#else
    out[0] =
        (Angle)(((Float)values[0] * s) + ((Float)values[LINK_VALUE(1)] * t));
    out[1] = (Angle)(((Float)values[1] * s) +
                     ((Float)values[LINK_VALUE(1) + 1] * t));
    out[2] = (Angle)(((Float)values[2] * s) +
                     ((Float)values[LINK_VALUE(1) + 2] * t));
#endif
}

void njCnkHermiteIntF(const Float *values, Float *out, Float rate)
{
    Float t2;
    Float t3;
    /* the Hermite weights of slot 0's value, slot 1's, and their tangents */
    Float h0;
    Float h1;
    Float h2;
    Float h3;

    t2 = rate * rate;
    t3 = t2 * rate;
    h0 = (2.0F * t3) - (3.0F * t2) + 1.0F;
    h1 = (3.0F * t2) - (2.0F * t3);
    h2 = rate - (2.0F * t2) + t3;
    h3 = t3 - t2;
#ifdef NONMATCHING
    /* faster: SH4ZAM's dot products weigh the keys in place of the shipped sums
     */
    shz_vec3_deref(&out[0]) =
        shz_vec4_dot3(shz_vec4_init(h0, h1, h2, h3),
                      shz_vec4_init(values[0], values[LINK_VALUE(1) + 0],
                                    values[LINK_TANGENTS + 0],
                                    values[LINK_VALUE(1) + LINK_TANGENTS + 0]),
                      shz_vec4_init(values[1], values[LINK_VALUE(1) + 1],
                                    values[LINK_TANGENTS + 1],
                                    values[LINK_VALUE(1) + LINK_TANGENTS + 1]),
                      shz_vec4_init(values[2], values[LINK_VALUE(1) + 2],
                                    values[LINK_TANGENTS + 2],
                                    values[LINK_VALUE(1) + LINK_TANGENTS + 2]));
#else
    out[0] = (h0 * values[0]) + (h1 * values[LINK_VALUE(1)]) +
             (h2 * values[LINK_TANGENTS]) +
             (h3 * values[LINK_VALUE(1) + LINK_TANGENTS]);
    out[1] = (h0 * values[1]) + (h1 * values[LINK_VALUE(1) + 1]) +
             (h2 * values[LINK_TANGENTS + 1]) +
             (h3 * values[LINK_VALUE(1) + (LINK_TANGENTS + 1)]);
    out[2] = (h0 * values[2]) + (h1 * values[LINK_VALUE(1) + 2]) +
             (h2 * values[LINK_TANGENTS + 2]) +
             (h3 * values[LINK_VALUE(1) + (LINK_TANGENTS + 2)]);
#endif
}

void njCnkHermiteIntA(const Angle *values, Angle *out, Float rate)
{
    Float t2;
    Float t3;
    /* the Hermite weights of slot 0's value, slot 1's, and their tangents */
    Float h0;
    Float h1;
    Float h2;
    Float h3;

    t2 = rate * rate;
    t3 = t2 * rate;
    h0 = (2.0F * t3) - (3.0F * t2) + 1.0F;
    h1 = (3.0F * t2) - (2.0F * t3);
    h2 = rate - (2.0F * t2) + t3;
    h3 = t3 - t2;
#ifdef NONMATCHING
    /* faster: SH4ZAM's dot products weigh the keys in place of the shipped sums
     */
    {
        shz_vec3_t blend = shz_vec4_dot3(
            shz_vec4_init(h0, h1, h2, h3),
            shz_vec4_init((Float)values[0], (Float)values[LINK_VALUE(1) + 0],
                          (Float)values[LINK_TANGENTS + 0],
                          (Float)values[LINK_VALUE(1) + LINK_TANGENTS + 0]),
            shz_vec4_init((Float)values[1], (Float)values[LINK_VALUE(1) + 1],
                          (Float)values[LINK_TANGENTS + 1],
                          (Float)values[LINK_VALUE(1) + LINK_TANGENTS + 1]),
            shz_vec4_init((Float)values[2], (Float)values[LINK_VALUE(1) + 2],
                          (Float)values[LINK_TANGENTS + 2],
                          (Float)values[LINK_VALUE(1) + LINK_TANGENTS + 2]));

        out[0] = (Angle)blend.x;
        out[0 + 1] = (Angle)blend.y;
        out[0 + 2] = (Angle)blend.z;
    }
#else
    out[0] =
        (Angle)((h0 * (Float)values[0]) + (h1 * (Float)values[LINK_VALUE(1)]) +
                (h2 * (Float)values[LINK_TANGENTS]) +
                (h3 * (Float)values[LINK_VALUE(1) + LINK_TANGENTS]));
    out[1] = (Angle)((h0 * (Float)values[1]) +
                     (h1 * (Float)values[LINK_VALUE(1) + 1]) +
                     (h2 * (Float)values[LINK_TANGENTS + 1]) +
                     (h3 * (Float)values[LINK_VALUE(1) + (LINK_TANGENTS + 1)]));
    out[2] = (Angle)((h0 * (Float)values[2]) +
                     (h1 * (Float)values[LINK_VALUE(1) + 2]) +
                     (h2 * (Float)values[LINK_TANGENTS + 2]) +
                     (h3 * (Float)values[LINK_VALUE(1) + (LINK_TANGENTS + 2)]));
#endif
}

void njCnkMotLinkIntTranslate(NJS_CNK_OBJECT *object)
{
    NJS_MKEY_F *keys;
    Uint32 nb;
    Uint32 frame;
    Uint32 low;
    Uint32 high;
    Uint32 middle;

    keys = _nj_motlink_data_info_[_nj_mot_current_data_]
               .p[_nj_motlink_data_info_[_nj_mot_current_data_].factor];
    if (keys != NULL) {
        nb = _nj_motlink_data_info_[_nj_mot_current_data_]
                 .nb[_nj_motlink_data_info_[_nj_mot_current_data_].factor];
        low = 0;
        high = nb;
        frame = (Uint32)_nj_motlink_data_info_[_nj_mot_current_data_].frame;
        while (high - low > 1) {
            middle = (low + high) >> 1;
            if (frame >= keys[middle].keyframe) {
                low = middle;
            } else {
                high = middle;
            }
        }
        _nj_motion_int_f_func_(
            keys, low, nb,
            &_nj_motion_link_pos_[LINK_VALUE(_nj_mot_current_data_)]);
        _nj_pos_int_flag_ |= SLOT_BIT(_nj_mot_current_data_);
    } else {
        _nj_motion_link_pos_[LINK_VALUE(_nj_mot_current_data_)] =
            object->pos[0];
        _nj_motion_link_pos_[LINK_VALUE(_nj_mot_current_data_) + 1] =
            object->pos[1];
        _nj_motion_link_pos_[LINK_VALUE(_nj_mot_current_data_) + 2] =
            object->pos[2];
    }
    _nj_motlink_data_info_[_nj_mot_current_data_].factor++;
}

void njCnkMotLinkIntScale(NJS_CNK_OBJECT *object)
{
    NJS_MKEY_F *keys;
    Uint32 nb;
    Uint32 frame;
    Uint32 low;
    Uint32 high;
    Uint32 middle;

    keys = _nj_motlink_data_info_[_nj_mot_current_data_]
               .p[_nj_motlink_data_info_[_nj_mot_current_data_].factor];
    if (keys != NULL) {
        nb = _nj_motlink_data_info_[_nj_mot_current_data_]
                 .nb[_nj_motlink_data_info_[_nj_mot_current_data_].factor];
        low = 0;
        high = nb;
        frame = (Uint32)_nj_motlink_data_info_[_nj_mot_current_data_].frame;
        while (high - low > 1) {
            middle = (low + high) >> 1;
            if (frame >= keys[middle].keyframe) {
                low = middle;
            } else {
                high = middle;
            }
        }
        _nj_motion_int_f_func_(
            keys, low, nb,
            &_nj_motion_link_scl_[LINK_VALUE(_nj_mot_current_data_)]);
        _nj_scl_int_flag_ |= SLOT_BIT(_nj_mot_current_data_);
    } else {
        _nj_motion_link_scl_[LINK_VALUE(_nj_mot_current_data_)] =
            object->scl[0];
        _nj_motion_link_scl_[LINK_VALUE(_nj_mot_current_data_) + 1] =
            object->scl[1];
        _nj_motion_link_scl_[LINK_VALUE(_nj_mot_current_data_) + 2] =
            object->scl[2];
    }
    _nj_motlink_data_info_[_nj_mot_current_data_].factor++;
}

void njCnkMotLinkIntRotate(NJS_CNK_OBJECT *object)
{
    NJS_MKEY_A *keys;
    Uint32 nb;
    Uint32 frame;
    Uint32 low;
    Uint32 high;
    Uint32 middle;

    keys = _nj_motlink_data_info_[_nj_mot_current_data_]
               .p[_nj_motlink_data_info_[_nj_mot_current_data_].factor];
    if (keys != NULL) {
        nb = _nj_motlink_data_info_[_nj_mot_current_data_]
                 .nb[_nj_motlink_data_info_[_nj_mot_current_data_].factor];
        low = 0;
        high = nb;
        frame = (Uint32)_nj_motlink_data_info_[_nj_mot_current_data_].frame;
        while (high - low > 1) {
            middle = (low + high) >> 1;
            if (frame >= keys[middle].keyframe) {
                low = middle;
            } else {
                high = middle;
            }
        }
        _nj_motion_int_a_func_(
            keys, low, nb,
            &_nj_motion_link_ang_[LINK_VALUE(_nj_mot_current_data_)]);
        _nj_ang_int_flag_ |= SLOT_BIT(_nj_mot_current_data_);
    } else {
        _nj_motion_link_ang_[LINK_VALUE(_nj_mot_current_data_)] =
            object->ang[0];
        _nj_motion_link_ang_[LINK_VALUE(_nj_mot_current_data_) + 1] =
            object->ang[1];
        _nj_motion_link_ang_[LINK_VALUE(_nj_mot_current_data_) + 2] =
            object->ang[2];
    }
    _nj_motlink_data_info_[_nj_mot_current_data_].factor++;
}

void njCnkMotLinkIntQuaternion(NJS_CNK_OBJECT *object)
{
    NJS_MKEY_QUAT *keys;
    Uint32 nb;
    Uint32 frame;
    Uint32 low;
    Uint32 high;
    Uint32 middle;
    /* @hack redundant: four floats of the frame, which nothing reads */
    Float unused[4];

    keys = _nj_motlink_data_info_[_nj_mot_current_data_]
               .p[_nj_motlink_data_info_[_nj_mot_current_data_].factor];
    if (keys != NULL) {
        nb = _nj_motlink_data_info_[_nj_mot_current_data_]
                 .nb[_nj_motlink_data_info_[_nj_mot_current_data_].factor];
        low = 0;
        high = nb;
        frame = (Uint32)_nj_motlink_data_info_[_nj_mot_current_data_].frame;
        while (high - low > 1) {
            middle = (low + high) >> 1;
            if (frame >= keys[middle].keyframe) {
                low = middle;
            } else {
                high = middle;
            }
        }
        njCnkLinearMotLinkQ(
            keys, low, nb,
            &_nj_motion_link_qua_[LINK_QUA(_nj_mot_current_data_)]);
        _nj_ang_int_flag_ |= SLOT_BIT(_nj_mot_current_data_);
    } else {
        njAng2Quat(object->ang,
                   &_nj_motion_link_qua_[LINK_QUA(_nj_mot_current_data_)],
                   _nj_rotate_func_flag_);
    }
    _nj_motlink_data_info_[_nj_mot_current_data_].factor++;
}

void njCnkMotLinkObjTranslate(NJS_CNK_OBJECT *object)
{
    _nj_motion_link_pos_[LINK_VALUE(_nj_mot_current_data_)] = object->pos[0];
    _nj_motion_link_pos_[LINK_VALUE(_nj_mot_current_data_) + 1] =
        object->pos[1];
    _nj_motion_link_pos_[LINK_VALUE(_nj_mot_current_data_) + 2] =
        object->pos[2];
}

void njCnkMotLinkObjRotate(NJS_CNK_OBJECT *object)
{
    _nj_motion_link_ang_[LINK_VALUE(_nj_mot_current_data_)] = object->ang[0];
    _nj_motion_link_ang_[LINK_VALUE(_nj_mot_current_data_) + 1] =
        object->ang[1];
    _nj_motion_link_ang_[LINK_VALUE(_nj_mot_current_data_) + 2] =
        object->ang[2];
}

void njCnkMotLinkObjScale(NJS_CNK_OBJECT *object)
{
    _nj_motion_link_scl_[LINK_VALUE(_nj_mot_current_data_)] = object->scl[0];
    _nj_motion_link_scl_[LINK_VALUE(_nj_mot_current_data_) + 1] =
        object->scl[1];
    _nj_motion_link_scl_[LINK_VALUE(_nj_mot_current_data_) + 2] =
        object->scl[2];
}

void njCnkMotLinkData0(NJS_CNK_OBJECT *object)
{
    _nj_cnk_motlink_translate_data_[_nj_mot_current_data_](object);
    _nj_cnk_motlink_rotate_data_[_nj_mot_current_data_](object);
    _nj_cnk_motlink_scale_data_[_nj_mot_current_data_](object);
}

void njCnkMotLinkData1(NJS_CNK_OBJECT *object)
{
    NJS_MDATA1 *entry = _nj_motlink_data_info_[_nj_mot_current_data_].mdata;

    _nj_motlink_data_info_[_nj_mot_current_data_].p = entry->p;
    _nj_motlink_data_info_[_nj_mot_current_data_].nb = entry->nb;
    _nj_motlink_data_info_[_nj_mot_current_data_].factor = 0;
    _nj_cnk_motlink_translate_data_[_nj_mot_current_data_](object);
    _nj_cnk_motlink_rotate_data_[_nj_mot_current_data_](object);
    _nj_cnk_motlink_scale_data_[_nj_mot_current_data_](object);
    _nj_motlink_data_info_[_nj_mot_current_data_].mdata = entry + 1;
}

void njCnkMotLinkData2(NJS_CNK_OBJECT *object)
{
    NJS_MDATA2 *entry = _nj_motlink_data_info_[_nj_mot_current_data_].mdata;

    _nj_motlink_data_info_[_nj_mot_current_data_].p = entry->p;
    _nj_motlink_data_info_[_nj_mot_current_data_].nb = entry->nb;
    _nj_motlink_data_info_[_nj_mot_current_data_].factor = 0;
    _nj_cnk_motlink_translate_data_[_nj_mot_current_data_](object);
    _nj_cnk_motlink_rotate_data_[_nj_mot_current_data_](object);
    _nj_cnk_motlink_scale_data_[_nj_mot_current_data_](object);
    _nj_motlink_data_info_[_nj_mot_current_data_].mdata = entry + 1;
}

void njCnkMotLinkData3(NJS_CNK_OBJECT *object)
{
    NJS_MDATA3 *entry = _nj_motlink_data_info_[_nj_mot_current_data_].mdata;

    _nj_motlink_data_info_[_nj_mot_current_data_].p = entry->p;
    _nj_motlink_data_info_[_nj_mot_current_data_].nb = entry->nb;
    _nj_motlink_data_info_[_nj_mot_current_data_].factor = 0;
    _nj_cnk_motlink_translate_data_[_nj_mot_current_data_](object);
    _nj_cnk_motlink_rotate_data_[_nj_mot_current_data_](object);
    _nj_cnk_motlink_scale_data_[_nj_mot_current_data_](object);
    _nj_motlink_data_info_[_nj_mot_current_data_].mdata = entry + 1;
}

void njCnkMotLinkData4(NJS_CNK_OBJECT *object)
{
    NJS_MDATA4 *entry = _nj_motlink_data_info_[_nj_mot_current_data_].mdata;

    _nj_motlink_data_info_[_nj_mot_current_data_].p = entry->p;
    _nj_motlink_data_info_[_nj_mot_current_data_].nb = entry->nb;
    _nj_motlink_data_info_[_nj_mot_current_data_].factor = 0;
    _nj_cnk_motlink_translate_data_[_nj_mot_current_data_](object);
    _nj_cnk_motlink_rotate_data_[_nj_mot_current_data_](object);
    _nj_cnk_motlink_scale_data_[_nj_mot_current_data_](object);
    _nj_motlink_data_info_[_nj_mot_current_data_].mdata = entry + 1;
}

void njCnkMakeMotionLink(void)
{
    /* BOTH_SLOTS under a spline count of 1, else 0. an int flag above 0 and
     * below it holds one slot's bit alone. none does without a spline */
    Sint32 spline_both;
    Bool quaternion;
    /* @hack type: pos, scl and qua Float arrays, cast at their use, where an
     * NJS_VECTOR each and an NJS_QUATERNION would do */
    Float pos[3];
    Float scl[3];
    Float qua[4];
    Angle ang[3];

    quaternion = FALSE;
    spline_both = _nj_mot_spline_cnt_ * BOTH_SLOTS;
    if ((_nj_motlink_data_type_[0] | _nj_motlink_data_type_[1]) &
        NJD_MTYPE_QUAT_1) {
        quaternion = TRUE;
    }
    if (_nj_pos_int_flag_ > 0) {
        /* one slot alone has keys. _nj_pos_int_flag_ becomes the index of the
         * slot without keys, whose tangent is set here */
        if (_nj_pos_int_flag_ < spline_both) {
            _nj_pos_int_flag_--;
            _nj_pos_int_flag_ ^= 1;
            _nj_motion_link_pos_[LINK_VALUE(_nj_pos_int_flag_) +
                                 LINK_TANGENTS] =
                (_nj_motion_link_pos_[LINK_VALUE(1)] -
                 _nj_motion_link_pos_[0]) *
                0.5F;
            /* @hack spelling: the tangent's second and third places written
             * (_nj_pos_int_flag_ * 3) + 7 and + 8, where
             * LINK_VALUE(_nj_pos_int_flag_) + LINK_TANGENTS + 1 and + 2 would
             * do */
            _nj_motion_link_pos_[(_nj_pos_int_flag_ * 3) + 7] =
                (_nj_motion_link_pos_[LINK_VALUE(1) + 1] -
                 _nj_motion_link_pos_[1]) *
                0.5F;
            _nj_motion_link_pos_[(_nj_pos_int_flag_ * 3) + 8] =
                (_nj_motion_link_pos_[LINK_VALUE(1) + 2] -
                 _nj_motion_link_pos_[2]) *
                0.5F;
        }
        _nj_int_f_func_(_nj_motion_link_pos_, pos, _nj_mot_current_frame_);
    } else {
        pos[0] = _nj_motion_link_pos_[0];
        pos[1] = _nj_motion_link_pos_[1];
        pos[2] = _nj_motion_link_pos_[2];
    }
    if (quaternion) {
        if (!(_nj_motlink_data_type_[0] & NJD_MTYPE_QUAT_1)) {
            njAng2Quat(_nj_motion_link_ang_, _nj_motion_link_qua_,
                       _nj_rotate_func_flag_);
        }
        if (!(_nj_motlink_data_type_[1] & NJD_MTYPE_QUAT_1)) {
            njAng2Quat(&_nj_motion_link_ang_[LINK_VALUE(1)],
                       &_nj_motion_link_qua_[LINK_QUA(1)],
                       _nj_rotate_func_flag_);
        }
        if (_nj_ang_int_flag_ > 0) {
            njCnkLinearIntQ(_nj_motion_link_qua_, qua, _nj_mot_current_frame_);
        } else {
            qua[0] = _nj_motion_link_qua_[0];
            qua[1] = _nj_motion_link_qua_[1];
            qua[2] = _nj_motion_link_qua_[2];
            qua[3] = _nj_motion_link_qua_[3];
        }
    } else if (_nj_ang_int_flag_ > 0) {
        if (_nj_ang_int_flag_ < spline_both) {
            _nj_ang_int_flag_--;
            _nj_ang_int_flag_ ^= 1;
            _nj_motion_link_ang_[LINK_VALUE(_nj_ang_int_flag_) +
                                 LINK_TANGENTS] =
                (Angle)((Float)(_nj_motion_link_ang_[LINK_VALUE(1)] -
                                _nj_motion_link_ang_[0]) *
                        0.5F);
            /* @hack spelling: the tangent's second and third places written
             * (_nj_ang_int_flag_ * 3) + 7 and + 8, where
             * LINK_VALUE(_nj_ang_int_flag_) + LINK_TANGENTS + 1 and + 2 would
             * do */
            _nj_motion_link_ang_[(_nj_ang_int_flag_ * 3) + 7] =
                (Angle)((Float)(_nj_motion_link_ang_[LINK_VALUE(1) + 1] -
                                _nj_motion_link_ang_[1]) *
                        0.5F);
            _nj_motion_link_ang_[(_nj_ang_int_flag_ * 3) + 8] =
                (Angle)((Float)(_nj_motion_link_ang_[LINK_VALUE(1) + 2] -
                                _nj_motion_link_ang_[2]) *
                        0.5F);
        }
        _nj_int_a_func_(_nj_motion_link_ang_, ang, _nj_mot_current_frame_);
    } else {
        ang[0] = _nj_motion_link_ang_[0];
        ang[1] = _nj_motion_link_ang_[1];
        ang[2] = _nj_motion_link_ang_[2];
    }
    if (_nj_scl_int_flag_ > 0) {
        if (_nj_scl_int_flag_ < spline_both) {
            _nj_scl_int_flag_--;
            _nj_scl_int_flag_ ^= 1;
            _nj_motion_link_scl_[LINK_VALUE(_nj_scl_int_flag_) +
                                 LINK_TANGENTS] =
                (_nj_motion_link_scl_[LINK_VALUE(1)] -
                 _nj_motion_link_scl_[0]) *
                0.5F;
            /* @hack spelling: the tangent's second and third places written
             * (_nj_scl_int_flag_ * 3) + 7 and + 8, where
             * LINK_VALUE(_nj_scl_int_flag_) + LINK_TANGENTS + 1 and + 2 would
             * do */
            _nj_motion_link_scl_[(_nj_scl_int_flag_ * 3) + 7] =
                (_nj_motion_link_scl_[LINK_VALUE(1) + 1] -
                 _nj_motion_link_scl_[1]) *
                0.5F;
            _nj_motion_link_scl_[(_nj_scl_int_flag_ * 3) + 8] =
                (_nj_motion_link_scl_[LINK_VALUE(1) + 2] -
                 _nj_motion_link_scl_[2]) *
                0.5F;
        }
        _nj_int_f_func_(_nj_motion_link_scl_, scl, _nj_mot_current_frame_);
    } else {
        scl[0] = _nj_motion_link_scl_[0];
        scl[1] = _nj_motion_link_scl_[1];
        scl[2] = _nj_motion_link_scl_[2];
    }
    njTranslateEx((NJS_VECTOR *)pos);
    if (quaternion) {
        njQuaternionEx((NJS_QUATERNION *)qua);
    } else {
        njRotateEx(ang, _nj_rotate_func_flag_);
    }
    njScaleEx((NJS_VECTOR *)scl);
}

void njCnkLinearMotLinkAOld(NJS_MKEY_A *keys, Uint32 index, Uint32 nb,
                            Angle *out)
{
#ifdef NONMATCHING
    /* faster: avoid % nb software division, divisor[2] stack init, and
     * redundant FSRRA when span <= 0; blend via SH4ZAM */
    NJS_MKEY_A *key = &keys[index];
    NJS_MKEY_A *next = &keys[key_next(index, nb)];
    Sint32 span = (Sint32)(next->keyframe - key->keyframe);
    Float dt = _nj_motlink_data_info_[_nj_mot_current_data_].frame -
               (Float)key->keyframe;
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
    NJS_MKEY_A *key = &keys[index];
    NJS_MKEY_A *next = &keys[(index + 1) % nb];
    Float t;
    Float s;
    /* the next key's angles. each is moved a turn toward key's where the two
     * lie over half a turn apart */
    Angle x;
    Angle y;
    Angle z;

    divisor[1] = (Float)(next->keyframe - key->keyframe);
    t = (_nj_motlink_data_info_[_nj_mot_current_data_].frame -
         (Float)key->keyframe) /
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

void njCnkLinearIntAOld(const Angle *values, Angle *out, Float rate)
{
    /* @hack spelling: t, a copy of rate, where rate itself would do */
    Float t = rate;
#ifdef NONMATCHING
#else
    Float s = 1.0F - rate;
#endif
    /* slot 1's angles. each is moved a turn toward slot 0's where the two lie
     * over half a turn apart */
    Angle x;
    Angle y;
    Angle z;

    x = values[LINK_VALUE(1)] - values[0];
    if (x > HALF_TURN) {
        x -= TURN;
    } else if (x < -HALF_TURN) {
        x += TURN;
    }
    x += values[0];
    y = values[LINK_VALUE(1) + 1] - values[1];
    if (y > HALF_TURN) {
        y -= TURN;
    } else if (y < -HALF_TURN) {
        y += TURN;
    }
    y += values[1];
    z = values[LINK_VALUE(1) + 2] - values[2];
    if (z > HALF_TURN) {
        z -= TURN;
    } else if (z < -HALF_TURN) {
        z += TURN;
    }
    z += values[2];
#ifdef NONMATCHING
    /* faster: SH4ZAM's blend in place of the shipped products and sums */
    {
        shz_vec3_t blend = shz_vec3_lerp(
            shz_vec3_init((Float)values[0], (Float)values[1], (Float)values[2]),
            shz_vec3_init((Float)x, (Float)y, (Float)z), t);

        out[0] = (Angle)blend.x;
        out[1] = (Angle)blend.y;
        out[2] = (Angle)blend.z;
    }
#else
    out[0] = (Angle)(((Float)values[0] * s) + ((Float)x * t));
    out[1] = (Angle)(((Float)values[1] * s) + ((Float)y * t));
    out[2] = (Angle)(((Float)values[2] * s) + ((Float)z * t));
#endif
}

void njCnkBezierMotLinkAOld(NJS_MKEY_A *keys, Uint32 index, Uint32 nb,
                            Angle *out)
{
    NJS_MKEY_A *before = &keys[(index + nb - 1) % nb];
    NJS_MKEY_A *key = &keys[index];
    NJS_MKEY_A *next = &keys[(index + 1) % nb];
    NJS_MKEY_A *after = &keys[(index + 2) % nb];
    /* the frames from next to after, before to key, and key to next */
    Float span_after;
    Float span_before;
    Float span;
    Float t;
    Float t2;
    Float s;
    Float s2;
    Float third;
    /* the weights of the slopes before key and after next in their keys'
     * tangents */
    Float before_weight;
    Float after_weight;
    Float b0;
    Float b1;
    Float b2;
    Float b3;
    Float d_before;
    Float d;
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

    span = (Float)next->keyframe - (Float)key->keyframe;
    if (!(span > 0.0F)) {
        span = 1.0F;
    }
    span_after = (Float)after->keyframe - (Float)next->keyframe;
    if (!(span_after > 0.0F)) {
        span_after = 1.0F;
    }
    span_before = (Float)key->keyframe - (Float)before->keyframe;
    if (!(span_before > 0.0F)) {
        span_before = 1.0F;
    }
    t = SPAN_DIV(_nj_motlink_data_info_[_nj_mot_current_data_].frame -
                     (Float)key->keyframe,
                 span);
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
