/* vector arithmetic: sums, differences, a scale, a dot product and a
 * distance */
#ifndef SYSTEM_VECTOR_H
#define SYSTEM_VECTOR_H
#include <ninja.h>
#include <sg_xpt.h>

/* out = first + second. out may be first or second */
void vector_sum(const NJS_VECTOR *first, const NJS_VECTOR *second,
                NJS_VECTOR *out);
/* out = first - second. out may be first or second */
void vector_diff(const NJS_VECTOR *first, const NJS_VECTOR *second,
                 NJS_VECTOR *out);
/* out = first - second. out may be first but not second, since out takes
 * first before second is read */
void vector_subtract(NJS_VECTOR *first, NJS_VECTOR *second, NJS_VECTOR *out);
/* out = first + second. out may be first but not second, as for
 * vector_subtract */
void vector_add(NJS_VECTOR *first, NJS_VECTOR *second, NJS_VECTOR *out);
/* out = in times scale. out may be in */
void vector_scale(NJS_VECTOR *in, NJS_VECTOR *out, Float scale);
/* dot(first - from, second - from) */
Float vector_dot_from(const NJS_POINT3 *from, const NJS_POINT3 *first,
                      const NJS_POINT3 *second);
/* the distance between from and to */
Float vector_distance(const NJS_POINT3 *from, const NJS_POINT3 *to);

#ifdef DREAMCAST
#ifdef NONMATCHING
/* faster: inline SH4ZAM dot product and pipelined FSRRA distance, avoiding
 * out-of-line calls to vector.c's assembly */
ZAM_INLINE Float zam_vector_dot_from(const NJS_POINT3 *from,
                                     const NJS_POINT3 *first,
                                     const NJS_POINT3 *second)
{
    shz_vec3_t origin = zam_load_vec3(from);

    return shz_vec3_dot(shz_vec3_sub(zam_load_vec3(first), origin),
                        shz_vec3_sub(zam_load_vec3(second), origin));
}
ZAM_ASSERT_COMPATIBLE(vector_dot_from);
#define vector_dot_from(from, first, second)                                   \
    zam_vector_dot_from(from, first, second)

ZAM_INLINE Float zam_vector_distance(const NJS_POINT3 *from,
                                     const NJS_POINT3 *to)
{
    Float d2 = shz_vec3_distance_sqr(zam_load_vec3(from), zam_load_vec3(to));

    return d2 > 0.0F ? shz_sqrtf_fsrra(d2) : 0.0F;
}
ZAM_ASSERT_COMPATIBLE(vector_distance);
#define vector_distance(from, to) zam_vector_distance(from, to)
#endif
#endif

#endif
