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

static __inline__ float shz_fmaf(float a, float b, float c)
{
    return a * b + c;
}

static __inline__ float shz_sqrtf(float x)
{
    return __builtin_sqrtf(x);
}

static __inline__ float shz_inv_sqrtf_fsrra(float x)
{
    return 1.0F / __builtin_sqrtf(x);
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

static __inline__ void *shz_memmove(void *dst, const void *src,
                                    __SIZE_TYPE__ bytes)
{
    return __builtin_memmove(dst, src, bytes);
}

/* a host has no XMTRX. a harness that reaches one of SH4ZAM's routines of it
 * defines the routine, as it defines Ninja's matrix calls */
void shz_xmtrx_rotate_zxy_u16(unsigned short z, unsigned short x,
                              unsigned short y);
void shz_xmtrx_invert_rigid(void);
void shz_xmtrx_transpose(void);

static __inline__ float shz_fabsf(float x)
{
    return __builtin_fabsf(x);
}
#endif

#endif
