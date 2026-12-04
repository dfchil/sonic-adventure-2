#include <ninja.h>
#include <sg_xpt.h>

#ifdef NONMATCHING
/* faster: SH4ZAM's vector math and one FSRRA in place of the shipped sums,
 * FDIV and njInvertSqrt's FSRRA. inverse is FSRRA of the vector's squared
 * length, 1 over its length: the distance is height times it, and the foot
 * lies height times its square back along the vector. a squared length is
 * never below 0, so njInvertSqrt's test of its sign never fired. it must be
 * a normal float, from 2^-126 to under 2^128, as each of the game's planes'
 * is. a vector of 0 gives a NaN distance and foot, as the shipped code does */
Float njDistanceP2PL(NJS_POINT3 *p, NJS_PLANE *pl, NJS_POINT3 *cp)
{
    shz_vec3_t point = shz_vec3_deref(&p->x);
    shz_vec3_t normal = shz_vec3_deref(&pl->vx);
    Float height =
        shz_vec3_dot(normal, shz_vec3_sub(point, shz_vec3_deref(&pl->px)));
    Float inverse = shz_vec3_magnitude_inv_fsrra(normal);

    if (cp != NULL) {
        shz_vec3_deref(&cp->x) = shz_vec3_sub(
            point, shz_vec3_scale(normal, height * inverse * inverse));
    }
    return njAbs(height) * inverse;
}
#else
Float njDistanceP2PL(NJS_POINT3 *p, NJS_PLANE *pl, NJS_POINT3 *cp)
{
    /* @hack redundant: register on d, height, length2 and t */
    /* @hack spelling: d, a local for the inner product of pl's point and
     * vector, negated, where the product subtracted in height's sum would do */
    register Float d;
    register Float height;
    register Float length2;
    register Float t;

    /* pl holds the points q where v . q + d = 0, for v its vector. height is
     * v . p + d, p's signed distance from pl times the length of v */
    d = -((pl->vx * pl->px) + (pl->vy * pl->py) + (pl->vz * pl->pz));
    height = (pl->vx * p->x) + (pl->vy * p->y) + (pl->vz * p->z) + d;
    length2 = (pl->vx * pl->vx) + (pl->vy * pl->vy) + (pl->vz * pl->vz);
    if (cp != NULL) {
        t = -height / length2;
        cp->x = p->x + (t * pl->vx);
        cp->y = p->y + (t * pl->vy);
        cp->z = p->z + (t * pl->vz);
    }
    return njAbs(height) * njInvertSqrt(length2);
}
#endif
