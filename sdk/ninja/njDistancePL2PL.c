#include <ninja.h>
#include <sg_xpt.h>

Float njDistancePL2PL(NJS_PLANE *pl1, NJS_PLANE *pl2, NJS_LINE *l)
{
    NJS_POINT3 p;
#ifdef NONMATCHING
    /* the vectors and the reciprocal of SH4ZAM's line below */
    shz_vec3_t v1;
    shz_vec3_t v2;
    shz_vec3_t lv;
    Float inverse;
#else
    Float d1;
    Float d2;
    Float d3;
    Float inv_det;
    /* @hack spelling: det_x, det_y and det_z, locals for the three
     * numerators, where each sum in its product with inv_det would do */
    Float det_x;
    Float det_y;
    Float det_z;
#endif

    if (njIsParalellPL2PL(pl1, pl2)) {
        p.x = pl1->px;
        p.y = pl1->py;
        p.z = pl1->pz;
        if (l != NULL) {
            l->px = 0.0F;
            l->py = 0.0F;
            l->pz = 0.0F;
            l->vx = 0.0F;
            l->vy = 0.0F;
            l->vz = 0.0F;
        }
        return njDistanceP2PL(&p, pl2, NULL);
    }
    if (l != NULL) {
#ifdef NONMATCHING
        /* faster: SH4ZAM's vector math and FSRRA in place of the shipped
         * determinants and FDIV. l's vector lv is pl1's vector v1 cross
         * pl2's v2, by the shipped products. l's point is where pl1, pl2 and
         * the plane through pl2's point with vector lv meet: d1 (v2 x lv) +
         * d2 (lv x v1) + d3 lv, over the three vectors' determinant, which
         * is v1 x v2 . lv, lv's squared length. FSRRA of that gives 1 over
         * lv's length, and inverse's square is 1 over the determinant. the
         * planes aren't parallel here: their vectors' cosine lies within
         * 0.975 of 0, so lv's length is at least 0.22 times the product of
         * theirs, and its square is a normal float for the game's planes.
         * vectors of 0 give a NaN point, as the shipped division does */
        v1 = shz_vec3_deref(&pl1->vx);
        v2 = shz_vec3_deref(&pl2->vx);
        lv = shz_vec3_cross(v1, v2);
        inverse = shz_vec3_magnitude_inv_fsrra(lv);
        shz_vec3_deref(&l->vx) = lv;
        shz_vec3_deref(&l->px) = shz_vec3_scale(
            shz_vec3_add(
                shz_vec3_add(
                    shz_vec3_scale(shz_vec3_cross(v2, lv),
                                   shz_vec3_dot(v1, shz_vec3_deref(&pl1->px))),
                    shz_vec3_scale(shz_vec3_cross(lv, v1),
                                   shz_vec3_dot(v2, shz_vec3_deref(&pl2->px)))),
                shz_vec3_scale(lv, shz_vec3_dot(lv, shz_vec3_deref(&pl2->px)))),
            inverse * inverse);
#else
        l->vx = (pl1->vy * pl2->vz) - (pl2->vy * pl1->vz);
        l->vy = (pl1->vz * pl2->vx) - (pl2->vz * pl1->vx);
        l->vz = (pl1->vx * pl2->vy) - (pl2->vx * pl1->vy);
        /* l's point is where pl1, pl2 and a third plane meet. the third
         * passes through pl2's point, and its vector is l's. plane k holds
         * the points q where vk . q = dk, for vk its vector and dk the
         * product vk . pk with its point pk. Cramer's rule solves the three.
         * inv_det is 1 over the determinant of the three vectors. det_x is
         * that determinant with d1, d2 and d3 in place of their x parts.
         * det_y and det_z replace the y and z parts likewise */
        d1 = (pl1->vx * pl1->px) + (pl1->vy * pl1->py) + (pl1->vz * pl1->pz);
        d2 = (pl2->vx * pl2->px) + (pl2->vy * pl2->py) + (pl2->vz * pl2->pz);
        d3 = (l->vx * pl2->px) + (l->vy * pl2->py) + (l->vz * pl2->pz);
        inv_det =
            1.0F / ((pl1->vx * pl2->vy * l->vz) + (pl1->vy * pl2->vz * l->vx) +
                    (pl1->vz * l->vy * pl2->vx) - (pl1->vz * pl2->vy * l->vx) -
                    (pl1->vy * pl2->vx * l->vz) - (pl1->vx * l->vy * pl2->vz));
        det_x = (d1 * pl2->vy * l->vz) + (pl1->vy * pl2->vz * d3) +
                (pl1->vz * l->vy * d2) - (pl1->vz * pl2->vy * d3) -
                (pl1->vy * d2 * l->vz) - (d1 * l->vy * pl2->vz);
        det_y = (pl1->vx * d2 * l->vz) + (d1 * pl2->vz * l->vx) +
                (pl1->vz * d3 * pl2->vx) - (pl1->vz * d2 * l->vx) -
                (d1 * pl2->vx * l->vz) - (pl1->vx * d3 * pl2->vz);
        det_z = (pl1->vx * pl2->vy * d3) + (pl1->vy * d2 * l->vx) +
                (d1 * l->vy * pl2->vx) - (d1 * pl2->vy * l->vx) -
                (pl1->vy * pl2->vx * d3) - (pl1->vx * l->vy * d2);
        l->px = inv_det * det_x;
        l->py = inv_det * det_y;
        l->pz = inv_det * det_z;
#endif
    }
    return 0.0F;
}
