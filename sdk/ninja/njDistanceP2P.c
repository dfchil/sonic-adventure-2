#include <ninja.h>
#include <sg_xpt.h>

/* the distance squared below which the two points count as one */
#define SAME_POINT 0.025F

#ifdef NONMATCHING
/* faster: SH4ZAM's vector math in place of the shipped sums. this body
 * spells ninja_zam.h's zam_njDistanceP2P rather than calling it: tests build
 * this source for the host, where ninja.h includes no ninja_zam.h */
#undef njDistanceP2P
Float njDistanceP2P(NJS_POINT3 *p1, NJS_POINT3 *p2)
{
    Float d2 =
        shz_vec3_distance_sqr(shz_vec3_deref(&p1->x), shz_vec3_deref(&p2->x));

    return d2 < SAME_POINT ? 0.0F : shz_sqrtf(d2);
}
#else
Float njDistanceP2P(NJS_POINT3 *p1, NJS_POINT3 *p2)
{
    Float d2;

    d2 = ((p1->x - p2->x) * (p1->x - p2->x)) +
         ((p1->y - p2->y) * (p1->y - p2->y)) +
         ((p1->z - p2->z) * (p1->z - p2->z));
    /* @hack spelling: an else after the arm that returns, where the call
     * after the if would do */
    if (d2 < SAME_POINT) {
        return 0.0F;
    } else {
        return njSqrt(d2);
    }
}
#endif
