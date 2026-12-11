/* the SH4ZAM names that a game source's non-matching side spells, for a host
 * build of the tree's C. support.compile_host includes this header first in
 * each build that defines NONMATCHING. such a build defines no DREAMCAST, so
 * mathf.h and ninja.h include no SH4ZAM header, and these stand in.
 *
 * each routine here computes in plain C what its SH4ZAM namesake computes,
 * with no SH-4 approximation: a reciprocal by FSRRA takes 1 over the root of
 * the divisor's square, as SH4ZAM's does, so a divisor whose square is 0
 * gives an infinity and one whose square is infinite 0. the tests check what
 * a source does with the results, not their bits. the header reads as C89,
 * since most of the host builds do, and takes the compiler's builtins, since
 * some builds read the SDK's headers in place of the host's.
 *
 * a build that runs SH4ZAM's own headers, as test_kernels' models do,
 * defines ZAM_HOST_SH4ZAM and names the configured SH4ZAM's include
 * directory. it takes those headers instead, so that a source that includes
 * them sees one definition of each name. no other build looks for them, so
 * a copy on the host's include path changes no build */
#ifndef ZAM_HOST_H
#define ZAM_HOST_H

#ifdef ZAM_HOST_SH4ZAM
#include <sh4zam/shz_sh4zam.h>
#else
typedef struct {
    float x;
    float y;
    float z;
} shz_vec3_t;

typedef struct {
    float x;
    float y;
    float z;
    float w;
} shz_vec4_t;

typedef struct {
    float sin;
    float cos;
} shz_sincos_t;

typedef struct {
    float w;
    float x;
    float y;
    float z;
} shz_quat_t;

typedef struct {
    float elem[16];
} shz_mat4x4_t;

typedef struct {
    float elem[9];
} shz_mat3x3_t;

/* a vector of the floats at ptr, which can be stored to. as SH4ZAM's own
 * does, it reaches them through a type that may alias any other, since
 * they may be an NJS_POINT3's or a float[3] */
typedef struct __attribute__((__may_alias__)) {
    shz_vec3_t value;
} zam_host_vec3_alias_t;

typedef struct __attribute__((__may_alias__)) {
    shz_vec4_t value;
} zam_host_vec4_alias_t;

#define shz_vec3_deref(ptr) ((*(zam_host_vec3_alias_t *)(ptr)).value)
#define shz_vec4_deref(ptr) ((*(zam_host_vec4_alias_t *)(ptr)).value)

/* a prefetch changes nothing a test reads */
#define SHZ_PREFETCH(ptr) ((void)(ptr))

static __inline__ float shz_opaquef(float value)
{
    __asm__("" : "+g"(value));
    return value;
}

static __inline__ float shz_fmaf(float a, float b, float c)
{
    return a * b + c;
}

static __inline__ float shz_lerpf(float a, float b, float t)
{
    return a + (b - a) * t;
}

static __inline__ float shz_mag_sqr3f(float x, float y, float z)
{
    return x * x + y * y + z * z;
}

static __inline__ float shz_mag_sqr4f(float x, float y, float z, float w)
{
    return x * x + y * y + z * z + w * w;
}

static __inline__ float shz_dot6f(float x1, float y1, float z1, float x2,
                                  float y2, float z2)
{
    return x1 * x2 + y1 * y2 + z1 * z2;
}

static __inline__ float shz_sqrtf(float x)
{
    return __builtin_sqrtf(x);
}

static __inline__ float shz_inv_sqrtf_fsrra(float x)
{
    return 1.0F / __builtin_sqrtf(x);
}

static __inline__ float shz_sqrtf_fsrra(float x)
{
    return x * shz_inv_sqrtf_fsrra(x);
}

static __inline__ float shz_sqrtf_fsrra_safe(float x)
{
    return x == 0.0F ? 0.0F : shz_sqrtf_fsrra(x);
}

/* 0 for 0, as SH4ZAM's guarded root gives */
static __inline__ float shz_inv_sqrtf(float x)
{
    return x == 0.0F ? 0.0F : 1.0F / __builtin_sqrtf(x);
}

static __inline__ float shz_invf_fsrra(float x)
{
    return shz_inv_sqrtf_fsrra(x * x);
}

/* 1 over x, with x's sign */
static __inline__ float shz_invf(float x)
{
    return 1.0F / x;
}

static __inline__ float shz_divf_fsrra(float num, float denom)
{
    return num * shz_invf_fsrra(denom);
}

static __inline__ float shz_divf(float num, float denom)
{
    return num / denom;
}

/* x to the power n, a whole number, by squares, as SH4ZAM's takes it. n's
 * magnitude is unsigned, which INT_MIN's needs */
static __inline__ float shz_powif(float x, int n)
{
    float power = 1.0F;
    unsigned int left = n < 0 ? 0U - (unsigned int)n : (unsigned int)n;

    for (; left != 0U; left >>= 1) {
        if (left & 1U) {
            power *= x;
        }
        x *= x;
    }
    return n < 0 ? 1.0F / power : power;
}

/* the sine and cosine of a turn of 65536 units */
static __inline__ shz_sincos_t shz_sincosu16(unsigned short ang)
{
    shz_sincos_t pair;
    double radians = ang * (6.283185307179586 / 65536.0);

    pair.sin = (float)__builtin_sin(radians);
    pair.cos = (float)__builtin_cos(radians);
    return pair;
}

static __inline__ shz_vec3_t shz_vec3_init(float x, float y, float z)
{
    shz_vec3_t v;

    v.x = x;
    v.y = y;
    v.z = z;
    return v;
}

static __inline__ shz_vec4_t shz_vec4_init(float x, float y, float z, float w)
{
    shz_vec4_t v;

    v.x = x;
    v.y = y;
    v.z = z;
    v.w = w;
    return v;
}

static __inline__ shz_vec3_t shz_vec3_add(shz_vec3_t a, shz_vec3_t b)
{
    return shz_vec3_init(a.x + b.x, a.y + b.y, a.z + b.z);
}

static __inline__ shz_vec3_t shz_vec3_sub(shz_vec3_t a, shz_vec3_t b)
{
    return shz_vec3_init(a.x - b.x, a.y - b.y, a.z - b.z);
}

static __inline__ shz_vec3_t shz_vec3_scale(shz_vec3_t v, float s)
{
    return shz_vec3_init(v.x * s, v.y * s, v.z * s);
}

static __inline__ float shz_vec3_dot(shz_vec3_t a, shz_vec3_t b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static __inline__ float shz_vec3_magnitude_sqr(shz_vec3_t v)
{
    return shz_vec3_dot(v, v);
}

static __inline__ float shz_vec3_magnitude(shz_vec3_t v)
{
    return shz_sqrtf(shz_vec3_magnitude_sqr(v));
}

static __inline__ float shz_vec3_magnitude_inv_fsrra(shz_vec3_t v)
{
    return shz_inv_sqrtf_fsrra(shz_vec3_magnitude_sqr(v));
}

static __inline__ float shz_vec3_distance_sqr(shz_vec3_t a, shz_vec3_t b)
{
    return shz_vec3_magnitude_sqr(shz_vec3_sub(a, b));
}

static __inline__ shz_vec3_t shz_vec3_cross(shz_vec3_t a, shz_vec3_t b)
{
    return shz_vec3_init(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
                         a.x * b.y - a.y * b.x);
}

static __inline__ shz_vec3_t shz_vec3_lerp(shz_vec3_t a, shz_vec3_t b, float t)
{
    return shz_vec3_add(a, shz_vec3_scale(shz_vec3_sub(b, a), t));
}

/* v made a unit vector, or alt where the square of its length is 0, as
 * SH4ZAM tests it */
static __inline__ shz_vec3_t shz_vec3_normalize_or(shz_vec3_t v, shz_vec3_t alt)
{
    float squared = shz_vec3_magnitude_sqr(v);

    return squared == 0.0F ? alt
                           : shz_vec3_scale(v, shz_inv_sqrtf_fsrra(squared));
}

static __inline__ shz_vec3_t shz_vec3_normalize_safe(shz_vec3_t v)
{
    return shz_vec3_normalize_or(v, shz_vec3_init(0.0F, 0.0F, 0.0F));
}

static __inline__ shz_vec4_t shz_vec4_add(shz_vec4_t a, shz_vec4_t b)
{
    return shz_vec4_init(a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w);
}

static __inline__ shz_vec4_t shz_vec4_scale(shz_vec4_t v, float s)
{
    return shz_vec4_init(v.x * s, v.y * s, v.z * s, v.w * s);
}

static __inline__ float shz_vec4_dot(shz_vec4_t a, shz_vec4_t b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

static __inline__ float shz_vec4_magnitude_sqr(shz_vec4_t v)
{
    return shz_vec4_dot(v, v);
}

/* l's dot products with r1, r2 and r3 */
static __inline__ shz_vec3_t shz_vec4_dot3(shz_vec4_t l, shz_vec4_t r1,
                                           shz_vec4_t r2, shz_vec4_t r3)
{
    return shz_vec3_init(shz_vec4_dot(l, r1), shz_vec4_dot(l, r2),
                         shz_vec4_dot(l, r3));
}

static __inline__ shz_quat_t shz_quat_init(float w, float x, float y, float z)
{
    shz_quat_t q;

    q.w = w;
    q.x = x;
    q.y = y;
    q.z = z;
    return q;
}

static __inline__ float shz_quat_dot(shz_quat_t a, shz_quat_t b)
{
    return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
}

static __inline__ shz_quat_t shz_quat_neg(shz_quat_t q)
{
    return shz_quat_init(-q.w, -q.x, -q.y, -q.z);
}

static __inline__ shz_quat_t shz_quat_scale(shz_quat_t q, float s)
{
    return shz_quat_init(q.w * s, q.x * s, q.y * s, q.z * s);
}

static __inline__ float shz_quat_magnitude_sqr(shz_quat_t q)
{
    return shz_mag_sqr4f(q.w, q.x, q.y, q.z);
}

static __inline__ shz_quat_t shz_quat_normalize(shz_quat_t q)
{
    float mag_sqr = shz_quat_magnitude_sqr(q);

    if (mag_sqr <= 0.0F) {
        __builtin_trap();
    }
    return shz_quat_scale(q, shz_inv_sqrtf_fsrra(mag_sqr));
}

static __inline__ shz_quat_t shz_quat_lerp(shz_quat_t a, shz_quat_t b, float t)
{
    if (shz_quat_dot(a, b) < 0.0F) {
        b = shz_quat_neg(b);
    }
    return shz_quat_init(shz_lerpf(a.w, b.w, t), shz_lerpf(a.x, b.x, t),
                         shz_lerpf(a.y, b.y, t), shz_lerpf(a.z, b.z, t));
}

static __inline__ shz_quat_t shz_quat_nlerp(shz_quat_t a, shz_quat_t b, float t)
{
    return shz_quat_normalize(shz_quat_lerp(a, b, t));
}

static __inline__ shz_vec3_t shz_vec3_rotate_x_u16(shz_vec3_t vec,
                                                   unsigned short radians16)
{
    shz_sincos_t sc = shz_sincosu16(radians16);

    return shz_vec3_init(vec.x, vec.y * sc.cos - vec.z * sc.sin,
                         vec.y * sc.sin + vec.z * sc.cos);
}

static __inline__ shz_vec3_t shz_vec3_rotate_y_u16(shz_vec3_t vec,
                                                   unsigned short radians16)
{
    shz_sincos_t sc = shz_sincosu16(radians16);

    return shz_vec3_init(vec.x * sc.cos + vec.z * sc.sin, vec.y,
                         vec.z * sc.cos - vec.x * sc.sin);
}

static __inline__ shz_vec3_t shz_vec3_rotate_z_u16(shz_vec3_t vec,
                                                   unsigned short radians16)
{
    shz_sincos_t sc = shz_sincosu16(radians16);

    return shz_vec3_init(vec.x * sc.cos - vec.y * sc.sin,
                         vec.x * sc.sin + vec.y * sc.cos, vec.z);
}

static __inline__ shz_vec3_t shz_vec3_rotate_xyz_u16(shz_vec3_t vec,
                                                     unsigned short xAngle,
                                                     unsigned short yAngle,
                                                     unsigned short zAngle)
{
    return shz_vec3_rotate_x_u16(
        shz_vec3_rotate_y_u16(shz_vec3_rotate_z_u16(vec, zAngle), yAngle),
        xAngle);
}

static __inline__ shz_vec3_t shz_vec3_rotate_zyx_u16(shz_vec3_t vec,
                                                     unsigned short zAngle,
                                                     unsigned short yAngle,
                                                     unsigned short xAngle)
{
    return shz_vec3_rotate_z_u16(
        shz_vec3_rotate_y_u16(shz_vec3_rotate_x_u16(vec, xAngle), yAngle),
        zAngle);
}

static __inline__ shz_vec3_t shz_vec3_rotate_zxy_u16(shz_vec3_t vec,
                                                     unsigned short zAngle,
                                                     unsigned short xAngle,
                                                     unsigned short yAngle)
{
    return shz_vec3_rotate_z_u16(
        shz_vec3_rotate_x_u16(shz_vec3_rotate_y_u16(vec, yAngle), xAngle),
        zAngle);
}

static __inline__ shz_vec3_t shz_vec3_rotate_yxz_u16(shz_vec3_t vec,
                                                     unsigned short yAngle,
                                                     unsigned short xAngle,
                                                     unsigned short zAngle)
{
    return shz_vec3_rotate_y_u16(
        shz_vec3_rotate_x_u16(shz_vec3_rotate_z_u16(vec, zAngle), xAngle),
        yAngle);
}

static __inline__ shz_vec3_t shz_vec3_rotate_yzx_u16(shz_vec3_t vec,
                                                     unsigned short yAngle,
                                                     unsigned short zAngle,
                                                     unsigned short xAngle)
{
    return shz_vec3_rotate_y_u16(
        shz_vec3_rotate_z_u16(shz_vec3_rotate_x_u16(vec, xAngle), zAngle),
        yAngle);
}

static __inline__ void shz_mat4x4_inverse_rigid(const shz_mat4x4_t *mtx,
                                                shz_mat4x4_t *out)
{
    const float *s = mtx->elem;
    float *d = out->elem;
    float m00 = s[0];
    float m01 = s[1];
    float m02 = s[2];
    float m10 = s[4];
    float m11 = s[5];
    float m12 = s[6];
    float m20 = s[8];
    float m21 = s[9];
    float m22 = s[10];
    float tx = s[12];
    float ty = s[13];
    float tz = s[14];

    d[0] = m00;
    d[1] = m10;
    d[2] = m20;
    d[3] = 0.0F;
    d[4] = m01;
    d[5] = m11;
    d[6] = m21;
    d[7] = 0.0F;
    d[8] = m02;
    d[9] = m12;
    d[10] = m22;
    d[11] = 0.0F;
    d[12] = -(m00 * tx + m01 * ty + m02 * tz);
    d[13] = -(m10 * tx + m11 * ty + m12 * tz);
    d[14] = -(m20 * tx + m21 * ty + m22 * tz);
    d[15] = 1.0F;
}

static __inline__ void *shz_memcpy(void *dst, const void *src,
                                   __SIZE_TYPE__ bytes)
{
    return __builtin_memcpy(dst, src, bytes);
}

static __inline__ void *shz_memcpy1(void *dst, const void *src,
                                    __SIZE_TYPE__ bytes)
{
    return __builtin_memcpy(dst, src, bytes);
}

static __inline__ void *shz_memcpy2(void *dst, const void *src,
                                    __SIZE_TYPE__ bytes)
{
    return __builtin_memcpy(dst, src, bytes);
}

static __inline__ void *shz_memcpy4(void *dst, const void *src,
                                    __SIZE_TYPE__ bytes)
{
    return __builtin_memcpy(dst, src, bytes);
}

static __inline__ void *shz_memmove(void *dst, const void *src,
                                    __SIZE_TYPE__ bytes)
{
    return __builtin_memmove(dst, src, bytes);
}

/* a host has no XMTRX. a harness that reaches one of SH4ZAM's routines of it
 * defines the routine, as it defines Ninja's matrix calls */
void shz_xmtrx_load_4x4(const shz_mat4x4_t *matrix);
void shz_xmtrx_apply_4x4(const shz_mat4x4_t *matrix);
void shz_xmtrx_apply_reverse_4x4(const shz_mat4x4_t *matrix);
void shz_xmtrx_set_translation(float x, float y, float z);
void shz_xmtrx_load_rows_3x4(const shz_vec4_t *r1, const shz_vec4_t *r2,
                             const shz_vec4_t *r3);
void shz_xmtrx_load_3x3(const shz_mat3x3_t *matrix);
shz_vec3_t shz_xmtrx_transform_point3(shz_vec3_t point);
shz_vec3_t shz_xmtrx_transform_vec3_transpose(shz_vec3_t vec);
void shz_xmtrx_rotate_x_u16(unsigned short ang);
void shz_xmtrx_rotate_y_u16(unsigned short ang);
void shz_xmtrx_rotate_z_u16(unsigned short ang);
void shz_xmtrx_rotate_yxz_u16(unsigned short y, unsigned short x,
                              unsigned short z);
void shz_xmtrx_rotate_zyx_u16(unsigned short z, unsigned short y,
                              unsigned short x);
void shz_xmtrx_rotate_zxy_u16(unsigned short z, unsigned short x,
                              unsigned short y);
void shz_xmtrx_rotate_yzx_u16(unsigned short y, unsigned short z,
                              unsigned short x);
void shz_xmtrx_init_rotation_yzx_u16(unsigned short y, unsigned short z,
                                     unsigned short x);
void shz_xmtrx_invert_rigid(void);
void shz_xmtrx_transpose(void);

static __inline__ float shz_fabsf(float x)
{
    return __builtin_fabsf(x);
}

static __inline__ float shz_sinf(float x)
{
    return (float)__builtin_sin((double)x);
}

static __inline__ float shz_cosf(float x)
{
    return (float)__builtin_cos((double)x);
}

static __inline__ float shz_acosf(float x)
{
    if (x >= 1.0F) {
        return 0.0F;
    }
    if (x <= -1.0F) {
        return 3.14159265358979323846F;
    }
    return (float)__builtin_acos((double)x);
}

static __inline__ float shz_asinf(float x)
{
    if (x >= 1.0F) {
        return 1.57079632679489661923F;
    }
    if (x <= -1.0F) {
        return -1.57079632679489661923F;
    }
    return (float)__builtin_asin((double)x);
}

static __inline__ float shz_atanf(float x)
{
    return (float)__builtin_atan((double)x);
}

static __inline__ float shz_atan2f(float y, float x)
{
    return (x == 0.0F && y == 0.0F)
               ? 0.0F
               : (float)__builtin_atan2((double)y, (double)x);
}

static __inline__ float shz_floorf(float x)
{
    return __builtin_floorf(x);
}

static __inline__ float shz_ceilf(float x)
{
    return __builtin_ceilf(x);
}

static __inline__ float shz_truncf(float x)
{
    return __builtin_truncf(x);
}

static __inline__ float shz_fmodf(float num, float denom)
{
    return __builtin_fmodf(num, denom);
}

static __inline__ float shz_wrapf(float value, float min, float max)
{
    float diff = max - min;
    float offset = value - min;
    float abs_diff = shz_fabsf(diff);
    float result;
    float wrapped;

    if (diff == 0.0F) {
        return min;
    }
    result = shz_fmodf(shz_fabsf(offset), abs_diff);
    if ((offset < 0.0F) != (diff < 0.0F) && result != 0.0F) {
        result = abs_diff - result;
    }
    wrapped = diff < 0.0F ? min - result : min + result;
    if (diff < 0.0F ? wrapped <= max : wrapped >= max) {
        return min;
    }
    return wrapped;
}

static __inline__ float shz_logf(float x)
{
    return (float)__builtin_log((double)x);
}

static __inline__ float shz_log10f(float x)
{
    return (float)__builtin_log10((double)x);
}

static __inline__ float shz_powf(float x, float p)
{
    return (float)__builtin_pow((double)x, (double)p);
}
#endif

#endif
