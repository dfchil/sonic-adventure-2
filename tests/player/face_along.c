/* Turn a player along each signed axis, along none as an earthquake's knock
 * does, along a direction off the axes, along two level directions just off x
 * whose cut heading leaves the arccosine's quotient past 1, and along one just
 * off the y-z plane whose cut ang_x leaves the second arcsine's past 1. The
 * sanitizer stops a run that divides a float by 0 or converts a NaN to an
 * Angle. */
#include <assert.h>
#include <math.h>

#include <ninja.h>
#include <sg_xpt.h>

#include "player/player.h"
#include "system/angle.h"
#include "system/task.h"

struct task_work *player_work[PLAYER_SLOTS];
struct player_motion *player_motion[PLAYER_SLOTS];

Float njSqrt(Float n)
{
    return sqrtf(n);
}
/* FSCA's sine, which is exact at each quarter turn */
Float njSin(Angle n)
{
    static const Float quarters[4] = {0.0F, 1.0F, 0.0F, -1.0F};

    if ((n & (QUARTER_TURN - 1)) == 0) {
        return quarters[(n >> 14) & 3];
    }
    return sinf((Float)(n & ANGLE_MASK) * (Float)(2 * NJD_PI / FULL_TURN));
}
/* the console runs SH4ZAM's acosf and asinf, which take an x past 1 in
 * magnitude to the nearer end's angle, where the shipped runtime's give a
 * NaN */
static Float zam_acosf(Float x)
{
    return acosf(fminf(fmaxf(x, -1.0F), 1.0F));
}
static Float zam_asinf(Float x)
{
    return asinf(fminf(fmaxf(x, -1.0F), 1.0F));
}
#define acosf zam_acosf
#define asinf zam_asinf

#include "extracted.inc"

static struct task_work work;
static struct player_motion motion;

/* turn along (x, y, z), and check the turns of the work's angles */
static void face(Float x, Float y, Float z, Uint16 ang_x, Uint16 ang_y,
                 Uint16 ang_z)
{
    player_face_along(0, x, y, z);
    assert((Uint16)work.ang.x == ang_x && (Uint16)work.ang.y == ang_y &&
           (Uint16)work.ang.z == ang_z);
    assert(motion.aim_y == work.ang.y);
}

int main(void)
{
    Float length = sqrtf(1.0F + 0.25F + 4.0F);
    Angle ang_y = (Angle)(atan2f(-2.0F, 1.0F) * ANGLE_PER_RADIAN);
    Float reach = fabsf(length * njSin(ang_y));
    Angle ang_x = (Angle)(acosf(2.0F / reach) * ANGLE_PER_RADIAN);
    Float across = sqrtf(1.0F + 0.25F);
    Angle ang_z =
        (Angle)(asinf(0.5F / across) * ANGLE_PER_RADIAN) -
        (Angle)(asinf(reach * njSin(ang_x) / across) * ANGLE_PER_RADIAN);

    player_work[0] = &work;
    player_motion[0] = &motion;
    face(1.0F, 0.0F, 0.0F, 0, 0, 0);
    face(-1.0F, 0.0F, 0.0F, 0, HALF_TURN, 0);
    face(0.0F, 1.0F, 0.0F, 0, 0, QUARTER_TURN);
    face(0.0F, -1.0F, 0.0F, 0, 0, (Uint16)-QUARTER_TURN);
    face(0.0F, 0.0F, 1.0F, HALF_TURN, QUARTER_TURN, 0);
    face(0.0F, 0.0F, -1.0F, 0, (Uint16)-QUARTER_TURN, 0);
    /* the knock's (0, 0, 0), negated. the heading is atan2f's of two zeros */
    player_face_along(0, -0.0F, 0.0F, -0.0F);
    assert((Uint16)work.ang.x == 0 && (Uint16)work.ang.z == 0);
    /* off the axes, the angles the shipped expressions give */
    face(1.0F, 0.5F, -2.0F, (Uint16)ang_x, (Uint16)ang_y, (Uint16)ang_z);
    /* a heading of 1.27 turns, cut to 1, whose reach falls short of z: the
     * shipped NaN's turn of 0, not the nearer end's half turn. then its
     * reflection in x, whose quotient passes 1 above */
    face(1.0F, 0.0F, 1.0F / 8192.0F, 0, 1, 0);
    face(1.0F, 0.0F, -1.0F / 8192.0F, 0, (Uint16)-1, 0);
    /* just off the y-z plane with z above 0, the cut ang_x leaves the second
     * arcsine's quotient past 1: it takes the shipped NaN's turn of 0, so
     * ang_z is the first arcsine's alone, about a quarter turn, not about 0 */
    player_face_along(0, 1.0F / 256.0F, 1.0F, 2.0F);
    assert((Uint16)work.ang.z ==
           (Uint16)(Angle)(asinf(1.0F / sqrtf((1.0F / 65536.0F) + 1.0F)) *
                           ANGLE_PER_RADIAN));
    return 0;
}
