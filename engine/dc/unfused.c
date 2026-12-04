/* polygon_normal for make dc, which compiles this with each product and sum
 * rounded on its own, outside the link-time compile (config/gcc.mk's
 * GCC_UNFUSED). src/collision/polygon.c's tests call it in place of their
 * twin, triangle_normal.
 *
 * a component is a difference of two products, as the normal's z,
 * (uy * vx) - (ux * vy). where the products are equal, as on a face that
 * holds the z axis's direction, two FMULs round them alike, and the z is
 * exactly 0, as the shipped code's is. an FMAC would take one product
 * unrounded and leave the other's rounding error there, a z of about 1e-10
 * whose sign a turn about the normal then reads */
#include <sg_xpt.h>

#include "collision/polygon.h"

void polygon_normal(const Float *v0, const Float *v1, const Float *v2,
                    Float *normal)
{
    Float ux = v1[0] - v0[0];
    Float uy = v1[1] - v0[1];
    Float uz = v1[2] - v0[2];
    Float vx = v0[0] - v2[0];
    Float vy = v0[1] - v2[1];
    Float vz = v0[2] - v2[2];

    normal[0] = (uz * vy) - (uy * vz);
    normal[1] = (ux * vz) - (uz * vx);
    normal[2] = (uy * vx) - (ux * vy);
}
