/* the non-matching code's inline helpers for Ninja's matrix stack, its
 * transforms, and its vector and scalar math. ninja.h includes this header
 * under NONMATCHING and DREAMCAST, after its prototypes.
 *
 * a function's helper is named zam_ and the function's name. the function's own
 * source defines the function from it. where a function-like macro of the name
 * follows the helper, each C call runs the helper inline. the macro expands
 * only where a ( follows the name. so the function's address, and a call from
 * assembly, still reach the definition. the helper keeps the function's
 * contract and its type. ZAM_ASSERT_COMPATIBLE checks the type alone.
 *
 * the shipped body of a function is its code in the image. each helper runs
 * SH4ZAM's routine for what the shipped body computes, which may round
 * otherwise than the console does (PORTS.md#floats). each instruction the
 * helpers run that GCC doesn't compile from C is SH4ZAM's.
 *
 * SH4ZAM's matrices are column-major, and Ninja's take a point as a row on
 * their left. so SH4ZAM's column i of XMTRX is row i of a Ninja matrix */
#ifndef NINJA_ZAM_H
#define NINJA_ZAM_H
#include <zam.h>
#include <assert.h>
#include <stdint.h>
#include <sh4zam/shz_matrix.h>
#include <sh4zam/shz_scalar.h>
#include <sh4zam/shz_trig.h>
#include <sh4zam/shz_vector.h>
#include <sh4zam/shz_xmtrx.h>

/* the matrix stack's room, in matrices: njInitMatrix's n */
extern Sint32 _nj_max_stack_size_;
/* njInitMatrix's flag. while it isn't 0, njCalcVector scales each vector it
 * writes to unit length */
extern Int _nj_matrix_flag_;

/* the helpers cast an NJS_MATRIX pointer to shz_mat4x4_t *, and a pointer into
 * a matrix to shz_vec4_t *. so each of those SH4ZAM types must have the size of
 * what it stands for. it must also align no more strictly. ninja.h says what
 * keeps a caller's matrix on 8. an shz_vec3_t becomes an NJS_POINT3 by value,
 * through SH4ZAM's shz_vec3_to, which holds the two types to one size itself */
_Static_assert(sizeof(shz_mat4x4_t) == sizeof(NJS_MATRIX),
               "an shz_mat4x4_t isn't an NJS_MATRIX's size");
_Static_assert(_Alignof(shz_mat4x4_t) <= _Alignof(NJS_MATRIX),
               "an shz_mat4x4_t aligns past an NJS_MATRIX");
_Static_assert(sizeof(shz_vec4_t) == 4 * sizeof(Float),
               "an shz_vec4_t isn't four Floats' size");
_Static_assert(_Alignof(shz_vec4_t) <= _Alignof(Float),
               "an shz_vec4_t aligns past a Float");

/* p's x, y and z as an SH4ZAM vector. the helper reads them as p's members,
 * where SH4ZAM's shz_vec3_from(*p) reads p whole. at -Os, GCC then copies some
 * callers' vectors to the stack before it reads them, and
 * src/object/mover.c's code grows by a fifth. read as members, a warning that
 * one is unset also names the caller's variable */
ZAM_INLINE shz_vec3_t zam_load_vec3(const NJS_POINT3 *p)
{
    return shz_vec3_init(p->x, p->y, p->z);
}

/* store v in p's x, y and z */
ZAM_INLINE void zam_store_vec3(NJS_POINT3 *p, shz_vec3_t v)
{
    *p = shz_vec3_to(NJS_POINT3, v);
}

/* the square of v's length, by SH4ZAM's sum of squares */
ZAM_INLINE Float zam_squared_length(shz_vec3_t v)
{
    return shz_mag_sqr3f(v.x, v.y, v.z);
}

/* v turned by m, a matrix in memory, as the shipped njCalcVector turns it,
 * with no translation. SH4ZAM's shz_mat4x4_transform_vec3 makes each float
 * by an FMUL and two FMACs, from loads of single floats */
ZAM_INLINE shz_vec3_t zam_fipr_columns(NJS_MATRIX *m, shz_vec3_t v)
{
    return shz_mat4x4_transform_vec3((const shz_mat4x4_t *)m, v);
}

/* FSCA's sine and cosine of ang, by SH4ZAM's SH-4 back end. the public
 * shz_sincosu16 takes a constant Angle to radians and back. that can land a
 * 65536th of a turn short. FSCA reads FPUL's low 16 bits alone, so the
 * conversion to uint16_t changes no bit it reads */
ZAM_INLINE shz_sincos_t zam_fsca(Angle ang)
{
    return shz_sincosu16_sh4((uint16_t)ang);
}

/* FSRRA's 1 over the square root of n, by SH4ZAM's SH-4 back end. the public
 * shz_inv_sqrtf_fsrra takes a constant's root by FSQRT and FDIV instead */
ZAM_INLINE Float zam_fsrra(Float n)
{
    return shz_inv_sqrtf_fsrra_sh4(n);
}

/* copy ms's 16 floats to md by SH4ZAM's matrix copy, whose pair moves need
 * both on 8, as an NJS_MATRIX lies */
ZAM_INLINE void zam_copy_matrix(NJS_MATRIX *md, const NJS_MATRIX *ms)
{
    shz_mat4x4_copy((shz_mat4x4_t *)md, (const shz_mat4x4_t *)ms);
}

/* the matrix stack's helpers. XMTRX holds the current matrix. a push stores it
 * in the slot at _nj_current_matrix_ptr_, and moves the pointer up a slot. a
 * pop moves the pointer down, and loads XMTRX from the slot there by
 * shz_xmtrx_load_4x4. njInitMatrix's m must lie on 32 bytes, and a slot is 64.
 * so each slot is two whole lines of the operand cache, which is what
 * SH4ZAM's shz_xmtrx_store_aligned32_4x4 asks of the matrix it stores. its
 * MOVCA.Ls claim both lines unread, and its pair stores then fill them */

/* store XMTRX in the current slot by shz_xmtrx_store_aligned32_4x4, and move
 * _nj_current_matrix_ptr_ up a slot. it returns the slot the pointer moves
 * to. the shipped pushes write the pointer between the claims and the pair
 * stores. here the write follows the stores, which neither the slot's floats
 * nor the pointer's value shows */
ZAM_INLINE NJS_MATRIX *zam_push_xmtrx(void)
{
    NJS_MATRIX *slot = _nj_current_matrix_ptr_;

    shz_xmtrx_store_aligned32_4x4((shz_mat4x4_t *)slot);
    _nj_current_matrix_ptr_ = slot + 1;
    return slot + 1;
}

/* the push fails where the stack already holds _nj_max_stack_size_ matrices.
 * the test is signed, as the shipped body's CMP/GE is */
ZAM_INLINE Bool zam_njPushMatrixEx(void)
{
    if (_nj_stack_size_ >= _nj_max_stack_size_) {
        return FALSE;
    }
    _nj_stack_size_++;
    zam_push_xmtrx();
    return TRUE;
}
ZAM_ASSERT_COMPATIBLE(njPushMatrixEx);
#define njPushMatrixEx() zam_njPushMatrixEx()

/* the pop fails where it would leave the stack no matrix. the test is signed,
 * as the shipped body's CMP/PL is */
ZAM_INLINE_FLAT Bool zam_njPopMatrixEx(void)
{
    Sint32 depth = _nj_stack_size_ - 1;

    if (depth <= 0) {
        return FALSE;
    }
    _nj_stack_size_ = depth;
    _nj_current_matrix_ptr_--;
    shz_xmtrx_load_4x4((const shz_mat4x4_t *)_nj_current_matrix_ptr_);
    return TRUE;
}
ZAM_ASSERT_COMPATIBLE(njPopMatrixEx);
#define njPopMatrixEx() zam_njPopMatrixEx()

/* the push fails as zam_njPushMatrixEx's does. it stores XMTRX in the current
 * slot before it loads m, as the shipped body does. m is loaded by pairs, so
 * it must lie on 8, as the shipped body's must */
ZAM_INLINE Bool zam_njPushMatrix(NJS_MATRIX *m)
{
    NJS_MATRIX *next;

    if (_nj_stack_size_ >= _nj_max_stack_size_) {
        return FALSE;
    }
    _nj_stack_size_++;
    next = zam_push_xmtrx();
    if (m == NULL) {
        shz_xmtrx_store_aligned32_4x4((shz_mat4x4_t *)next);
    } else {
        shz_xmtrx_load_4x4((const shz_mat4x4_t *)m);
    }
    return TRUE;
}
ZAM_ASSERT_COMPATIBLE(njPushMatrix);
#define njPushMatrix(m) zam_njPushMatrix(m)

/* the pop fails where it would leave the stack no matrix. the shipped body's
 * unsigned test fails only an n of the depth, and pops a greater n below the
 * stack. a pop of 0 loads the slot at the pointer, as the shipped body does */
ZAM_INLINE_FLAT Bool zam_njPopMatrix(Uint32 n)
{
    if (_nj_stack_size_ <= 0 || n >= (Uint32)_nj_stack_size_) {
        return FALSE;
    }
    _nj_stack_size_ -= (Sint32)n;
    _nj_current_matrix_ptr_ -= n;
    shz_xmtrx_load_4x4((const shz_mat4x4_t *)_nj_current_matrix_ptr_);
    return TRUE;
}
ZAM_ASSERT_COMPATIBLE(njPopMatrix);
#define njPopMatrix(n) zam_njPopMatrix(n)

/* a matrix in memory must lie on 8. m's row 3 becomes (x, y, z, 1) times m,
 * w as well, as the shipped body's FIPRs make it. SH4ZAM's own translate of a
 * matrix in memory sets the row's x, y and z alone. the helper flattens. at
 * -Os GCC would keep SH4ZAM's transform out of line, and copy the point to it
 * and the product back through the stack by memcpy */
ZAM_INLINE_FLAT void zam_njTranslate(NJS_MATRIX *m, Float x, Float y, Float z)
{
    if (m == NULL) {
        shz_xmtrx_translate(x, y, z);
        return;
    }
    assert((uintptr_t)m % 8 == 0);
    shz_vec4_deref(&(*m)[12]) = shz_mat4x4_transform_vec4(
        (const shz_mat4x4_t *)m, shz_vec4_init(x, y, z, 1.0F));
}
ZAM_ASSERT_COMPATIBLE(njTranslate);
#define njTranslate(m, x, y, z) zam_njTranslate(m, x, y, z)

/* zam_njTranslate by v's x, y and z */
ZAM_INLINE void zam_njTranslateV(NJS_MATRIX *m, NJS_VECTOR *v)
{
    shz_vec3_t by = zam_load_vec3(v);

    zam_njTranslate(m, by.x, by.y, by.z);
}
ZAM_ASSERT_COMPATIBLE(njTranslateV);
#define njTranslateV(m, v) zam_njTranslateV(m, v)

/* SH4ZAM's translation runs the shipped body's FTRV of v and 1. the product
 * becomes XMTRX's row 3 */
ZAM_INLINE void zam_njTranslateEx(NJS_VECTOR *v)
{
    shz_xmtrx_translate(v->x, v->y, v->z);
}
ZAM_ASSERT_COMPATIBLE(njTranslateEx);
#define njTranslateEx(v) zam_njTranslateEx(v)

/* each element of m's rows 0 to 2 takes one FMUL by its row's factor, by
 * SH4ZAM's scale of a matrix in memory */
ZAM_INLINE void zam_njScale(NJS_MATRIX *m, Float sx, Float sy, Float sz)
{
    if (m == NULL) {
        shz_xmtrx_scale(sx, sy, sz);
        return;
    }
    shz_mat4x4_scale((shz_mat4x4_t *)m, sx, sy, sz);
}
ZAM_ASSERT_COMPATIBLE(njScale);
#define njScale(m, sx, sy, sz) zam_njScale(m, sx, sy, sz)

/* zam_njScale by v's x, y and z */
ZAM_INLINE void zam_njScaleV(NJS_MATRIX *m, NJS_VECTOR *v)
{
    shz_vec3_t by = zam_load_vec3(v);

    zam_njScale(m, by.x, by.y, by.z);
}
ZAM_ASSERT_COMPATIBLE(njScaleV);
#define njScaleV(m, v) zam_njScaleV(m, v)

/* SH4ZAM's scale takes one FMUL for each element of XMTRX's rows 0 to 2. the
 * element is FMUL's Rn, and its row's factor is Rm, as in the shipped body */
ZAM_INLINE void zam_njScaleEx(NJS_VECTOR *v)
{
    shz_xmtrx_scale(v->x, v->y, v->z);
}
ZAM_ASSERT_COMPATIBLE(njScaleEx);
#define njScaleEx(v) zam_njScaleEx(v)

/* a null md multiplies ms before XMTRX here. any other md calls the body,
 * which keeps XMTRX */
ZAM_INLINE void zam_njMultiMatrix(NJS_MATRIX *md, NJS_MATRIX *ms)
{
    if (md == NULL) {
        shz_xmtrx_apply_4x4((const shz_mat4x4_t *)ms);
    } else {
        (njMultiMatrix)(md, ms);
    }
}
ZAM_ASSERT_COMPATIBLE(njMultiMatrix);
#define njMultiMatrix(md, ms) zam_njMultiMatrix(md, ms)

/* the helper turns XMTRX in the shipped body's order. it turns about z, y and
 * x, or about y, x and z where lv is above 0. so a point takes the turns in the
 * reverse order, as ninja.h says. zero angles return immediately, a single
 * non-zero axis runs one FSCA and two FTRVs without FRCHG or FR12-15 spills,
 * and two or three non-zero axes run SH4ZAM's fused turn */
ZAM_INLINE_FLAT void zam_njRotateEx(Angle *ang, Sint32 lv)
{
    uint16_t x = (uint16_t)ang[0];
    uint16_t y = (uint16_t)ang[1];
    uint16_t z = (uint16_t)ang[2];

    if ((x | y | z) == 0) {
        return;
    }
    if ((y | z) == 0) {
        shz_xmtrx_rotate_x_u16(x);
        return;
    }
    if ((x | z) == 0) {
        shz_xmtrx_rotate_y_u16(y);
        return;
    }
    if ((x | y) == 0) {
        shz_xmtrx_rotate_z_u16(z);
        return;
    }
    if (lv > 0) {
        shz_xmtrx_rotate_yxz_u16(y, x, z);
    } else {
        shz_xmtrx_rotate_zyx_u16(z, y, x);
    }
}
ZAM_ASSERT_COMPATIBLE(njRotateEx);
#define njRotateEx(ang, lv) zam_njRotateEx(ang, lv)

/* a null m turns XMTRX here by SH4ZAM's turn about x, one FSCA and two FTRVs.
 * any other m calls the body, which keeps XMTRX. the turns about y and z below
 * do the same */
ZAM_INLINE void zam_njRotateX(NJS_MATRIX *m, Angle ang)
{
    if (m == NULL) {
        shz_xmtrx_rotate_x_u16((uint16_t)ang);
    } else {
        (njRotateX)(m, ang);
    }
}
ZAM_ASSERT_COMPATIBLE(njRotateX);
#define njRotateX(m, ang) zam_njRotateX(m, ang)

ZAM_INLINE void zam_njRotateY(NJS_MATRIX *m, Angle ang)
{
    if (m == NULL) {
        shz_xmtrx_rotate_y_u16((uint16_t)ang);
    } else {
        (njRotateY)(m, ang);
    }
}
ZAM_ASSERT_COMPATIBLE(njRotateY);
#define njRotateY(m, ang) zam_njRotateY(m, ang)

ZAM_INLINE void zam_njRotateZ(NJS_MATRIX *m, Angle ang)
{
    if (m == NULL) {
        shz_xmtrx_rotate_z_u16((uint16_t)ang);
    } else {
        (njRotateZ)(m, ang);
    }
}
ZAM_ASSERT_COMPATIBLE(njRotateZ);
#define njRotateZ(m, ang) zam_njRotateZ(m, ang)

/* a null matrix selects XMTRX. a matrix in memory lies on 8, for SH4ZAM's
 * transform of a point by it. the helper flattens, as zam_njTranslate does */
ZAM_INLINE_FLAT void zam_njCalcPoint(NJS_MATRIX *m, NJS_POINT3 *ps,
                                     NJS_POINT3 *pd)
{
    shz_vec3_t point = zam_load_vec3(ps);

    if (m == NULL) {
        point = shz_xmtrx_transform_point3(point);
    } else {
        assert((uintptr_t)m % 8 == 0);
        point = shz_mat4x4_transform_point3((const shz_mat4x4_t *)m, point);
    }
    zam_store_vec3(pd, point);
}
ZAM_ASSERT_COMPATIBLE(njCalcPoint);
#define njCalcPoint(m, ps, pd) zam_njCalcPoint(m, ps, pd)

/* the helper reads m[12] to m[14] as Floats. at -Os, GCC would copy them as
 * one shz_vec3_t through the stack, by two calls of libgcc's copy */
ZAM_INLINE void zam_njGetTranslation(NJS_MATRIX *m, NJS_POINT3 *p)
{
    if (m == NULL) {
        zam_store_vec3(p, shz_xmtrx_get_translation());
    } else {
        zam_store_vec3(p, shz_mat4x4_get_translation((const shz_mat4x4_t *)m));
    }
}
ZAM_ASSERT_COMPATIBLE(njGetTranslation);
#define njGetTranslation(m, p) zam_njGetTranslation(m, p)

/* the dot product of v1 and v2, by SH4ZAM's */
ZAM_INLINE Float zam_njInnerProduct(NJS_VECTOR *v1, NJS_VECTOR *v2)
{
    return shz_vec3_dot(zam_load_vec3(v1), zam_load_vec3(v2));
}
ZAM_ASSERT_COMPATIBLE(njInnerProduct);
#define njInnerProduct(v1, v2) zam_njInnerProduct(v1, v2)

/* v1 cross v2, stored in ov, returning ov's length. callers that discard the
 * return value let GCC dead-code-eliminate the square root */
ZAM_INLINE Float zam_njOuterProduct(NJS_VECTOR *v1, NJS_VECTOR *v2,
                                    NJS_VECTOR *ov)
{
    shz_vec3_t out = shz_vec3_cross(zam_load_vec3(v1), zam_load_vec3(v2));

    zam_store_vec3(ov, out);
    return shz_vec3_magnitude(out);
}
ZAM_ASSERT_COMPATIBLE(njOuterProduct);
#define njOuterProduct(v1, v2, ov) zam_njOuterProduct(v1, v2, ov)

/* v's length, by SH4ZAM's: FSQRT of the sum of its squares */
ZAM_INLINE Float zam_njScalor(NJS_VECTOR *v)
{
    return shz_vec3_magnitude(zam_load_vec3(v));
}
ZAM_ASSERT_COMPATIBLE(njScalor);
#define njScalor(v) zam_njScalor(v)

/* the square of v's length, by SH4ZAM's */
ZAM_INLINE Float zam_njScalor2(NJS_VECTOR *v)
{
    return shz_vec3_magnitude_sqr(zam_load_vec3(v));
}
ZAM_ASSERT_COMPATIBLE(njScalor2);
#define njScalor2(v) zam_njScalor2(v)

/* vd plus vs, and vd less vs below, by SH4ZAM's vector sums */
ZAM_INLINE void zam_njAddVector(NJS_VECTOR *vd, NJS_VECTOR *vs)
{
    zam_store_vec3(vd, shz_vec3_add(zam_load_vec3(vs), zam_load_vec3(vd)));
}
ZAM_ASSERT_COMPATIBLE(njAddVector);
#define njAddVector(vd, vs) zam_njAddVector(vd, vs)

ZAM_INLINE void zam_njSubVector(NJS_VECTOR *vd, NJS_VECTOR *vs)
{
    zam_store_vec3(vd, shz_vec3_sub(zam_load_vec3(vd), zam_load_vec3(vs)));
}
ZAM_ASSERT_COMPATIBLE(njSubVector);
#define njSubVector(vd, vs) zam_njSubVector(vd, vs)

/* a null m turns vs by XMTRX here, scaled to unit length while
 * _nj_matrix_flag_ is set. any other m calls the body */
ZAM_INLINE void zam_njCalcVector(NJS_MATRIX *m, NJS_VECTOR *vs, NJS_VECTOR *vd)
{
    shz_vec3_t v;

    if (m != NULL) {
        (njCalcVector)(m, vs, vd);
        return;
    }
    v = shz_xmtrx_transform_vec3(zam_load_vec3(vs));
    if (_nj_matrix_flag_) {
        Float len2 = zam_squared_length(v);

        if (len2 > 0.0F) {
            v = shz_vec3_scale(v, zam_fsrra(len2));
        }
    }
    zam_store_vec3(vd, v);
}
ZAM_ASSERT_COMPATIBLE(njCalcVector);
#define njCalcVector(m, vs, vd) zam_njCalcVector(m, vs, vd)

/* the distance squared below which njDistanceP2P's points count as one */
#define ZAM_SAME_POINT 0.025F
ZAM_INLINE Float zam_njDistanceP2P(NJS_POINT3 *p1, NJS_POINT3 *p2)
{
    Float d2 = shz_vec3_distance_sqr(zam_load_vec3(p1), zam_load_vec3(p2));

    return d2 < ZAM_SAME_POINT ? 0.0F : shz_sqrtf_fsrra(d2);
}
ZAM_ASSERT_COMPATIBLE(njDistanceP2P);
#define njDistanceP2P(p1, p2) zam_njDistanceP2P(p1, p2)

/* a null m loads the unit matrix into XMTRX here. any other m calls the
 * body */
ZAM_INLINE void zam_njUnitMatrix(NJS_MATRIX *m)
{
    if (m == NULL) {
        shz_xmtrx_init_identity();
    } else {
        (njUnitMatrix)(m);
    }
}
ZAM_ASSERT_COMPATIBLE(njUnitMatrix);
#define njUnitMatrix(m) zam_njUnitMatrix(m)

/* the length it returns is the squared length times FSRRA's 1 over its
 * root. the shipped body computes it so */
ZAM_INLINE Float zam_njUnitVector(NJS_VECTOR *v)
{
    shz_vec3_t unscaled = zam_load_vec3(v);
    Float squared = zam_squared_length(unscaled);
    Float scale = zam_fsrra(squared);

    zam_store_vec3(v, shz_vec3_scale(unscaled, scale));
    return squared * scale;
}
ZAM_ASSERT_COMPATIBLE(njUnitVector);
#define njUnitVector(v) zam_njUnitVector(v)

/* for an n below 0, njSqrt and njInvertSqrt take n's magnitude, and negate
 * the result. FSQRT and FSRRA make the results, as in the shipped bodies.
 * njSqrt's FSQRT is GCC's builtin, which SH4ZAM's shz_sqrtf runs under
 * -fno-math-errno too. shz_sqrtf's test for a constant changes how GCC lays
 * out some callers, and grows them */
ZAM_INLINE Float zam_njSqrt(Float n)
{
    return n < 0.0F ? -__builtin_sqrtf(-n) : __builtin_sqrtf(n);
}
ZAM_ASSERT_COMPATIBLE(njSqrt);
#define njSqrt(n) zam_njSqrt(n)

ZAM_INLINE Float zam_njRoundUp(Float n)
{
    return n < 0.0F ? -shz_ceilf(-n) : shz_ceilf(n);
}
ZAM_ASSERT_COMPATIBLE(njRoundUp);
#define njRoundUp(n) zam_njRoundUp(n)
ZAM_INLINE Float zam_njRoundOff(Float n)
{
    return shz_truncf(n);
}
ZAM_ASSERT_COMPATIBLE(njRoundOff);
#define njRoundOff(n) zam_njRoundOff(n)
ZAM_INLINE Float zam_njInvertSqrt(Float n)
{
    return n < 0.0F ? -zam_fsrra(-n) : zam_fsrra(n);
}
ZAM_ASSERT_COMPATIBLE(njInvertSqrt);
#define njInvertSqrt(n) zam_njInvertSqrt(n)

/* njSin and njCos return FSCA's sine and cosine, as the shipped bodies do.
 * njTan returns the sine over the cosine by SH4ZAM's divide, which takes
 * FSRRA's 1 over the cosine, with its sign, where the shipped body runs FDIV */
ZAM_INLINE Float zam_njSin(Angle n)
{
    return zam_fsca(n).sin;
}
ZAM_ASSERT_COMPATIBLE(njSin);
#define njSin(n) zam_njSin(n)
ZAM_INLINE Float zam_njCos(Angle n)
{
    return zam_fsca(n).cos;
}
ZAM_ASSERT_COMPATIBLE(njCos);
#define njCos(n) zam_njCos(n)
ZAM_INLINE Float zam_njTan(Angle n)
{
    return shz_sincos_tanf(zam_fsca(n));
}
ZAM_ASSERT_COMPATIBLE(njTan);
#define njTan(n) zam_njTan(n)

#endif
