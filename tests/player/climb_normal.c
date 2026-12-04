/* Run player_collide_climb for a player that a pusher touches at a side, with
 * no world to climb. The getter gives the pusher's normal its x and z alone,
 * so the facing reads the y this side sets. */
#include <assert.h>
#include <math.h>

#include <ninja.h>
#include <sg_xpt.h>

#include "collision/collision.h"
#include "collision/polygon.h"
#include "collision/world.h"
#include "player/player.h"
#include "system/angle.h"
#include "system/matrix.h"
#include "system/task.h"
#include "system/vector.h"

Sint16 world_count;
struct world_object *world_objects;
struct polygon_contact polygon_contacts[POLYGON_CONTACTS];

static struct task pusher;

static struct task *player_last_side_pusher(struct task_work *work,
                                            struct player *record)
{
    return &pusher;
}
/* collision.c's: the record's normal's x and z alone */
Bool collision_get_normal(struct task_work *work, NJS_VECTOR *normal)
{
    normal->x = work->collision->normal.x;
    normal->z = work->collision->normal.z;
    return TRUE;
}
Float njScalor(NJS_VECTOR *v)
{
    return sqrtf((v->x * v->x) + (v->y * v->y) + (v->z * v->z));
}
Float njUnitVector(NJS_VECTOR *v)
{
    Float length = njScalor(v);

    v->x /= length;
    v->y /= length;
    v->z /= length;
    return length;
}
Float njInnerProduct(NJS_VECTOR *v1, NJS_VECTOR *v2)
{
    return (v1->x * v2->x) + (v1->y * v2->y) + (v1->z * v2->z);
}
void njAddVector(NJS_VECTOR *vd, NJS_VECTOR *vs)
{
    vd->x += vs->x;
    vd->y += vs->y;
    vd->z += vs->z;
}
/* a player whose up is the world's */
void turn_to_world(struct task_work *work, NJS_VECTOR *vector)
{
}
int polygon_collect_near(struct polygon_ball *ball)
{
    return 0;
}
/* with no world, nothing below this reaches these */
Bool polygon_sweep(struct polygon_ball *ball, NJS_OBJECT *object, Uint32 flags,
                   Bool loose)
{
    assert(0);
    return FALSE;
}
Bool player_read_stick(struct task_work *work, struct player *record,
                       Angle *angle, Float *strength)
{
    assert(0);
    return FALSE;
}
Float njScalor2(NJS_VECTOR *v)
{
    assert(0);
    return 0.0F;
}
Float njOuterProduct(NJS_VECTOR *v1, NJS_VECTOR *v2, NJS_VECTOR *ov)
{
    assert(0);
    return 0.0F;
}
Float njDistancePL2PL(NJS_PLANE *pl1, NJS_PLANE *pl2, NJS_LINE *l)
{
    assert(0);
    return 0.0F;
}
Float vector_distance(const NJS_POINT3 *from, const NJS_POINT3 *to)
{
    assert(0);
    return 0.0F;
}
Bool matrix_push_unit(void)
{
    assert(0);
    return FALSE;
}
Bool njPopMatrixEx(void)
{
    assert(0);
    return FALSE;
}
void njRotateX(NJS_MATRIX *m, Angle ang)
{
    assert(0);
}
void njRotateZ(NJS_MATRIX *m, Angle ang)
{
    assert(0);
}
void njCalcVector(NJS_MATRIX *m, NJS_VECTOR *vs, NJS_VECTOR *vd)
{
    assert(0);
}

#include "extracted.inc"

/* climb at spd against a pusher whose normal faces along -x */
static void climb(NJS_VECTOR spd, NJS_VECTOR left)
{
    static struct polygon_ball ball;
    static struct collision_work collision;
    struct task_work work = {0};
    struct player_motion motion = {0};
    struct player record = {0};

    collision.normal.x = -1.0F;
    work.collision = &collision;
    record.ball = &ball;
    record.consts.running_speed = 1.0F;
    motion.spd = spd;
    assert(player_collide_climb(&work, &motion, &record) == PLAYER_BUMPED);
    assert(motion.spd.x == left.x && motion.spd.y == left.y &&
           motion.spd.z == left.z);
}

int main(void)
{
    /* down and into the pusher, which stops the motion along x and z */
    climb((NJS_VECTOR){1.0F, -1.0F, 0.5F}, (NJS_VECTOR){0.0F, -1.0F, 0.0F});
    /* up and into it */
    climb((NJS_VECTOR){1.0F, 1.0F, 0.5F}, (NJS_VECTOR){0.0F, 1.0F, 0.0F});
    /* down and away from it, which keeps the motion */
    climb((NJS_VECTOR){-1.0F, -1.0F, 0.5F}, (NJS_VECTOR){-1.0F, -1.0F, 0.5F});
    return 0;
}
