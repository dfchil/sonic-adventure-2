/* Grade an approach first against a held offer and then against the
 * last side contact. Losing both must leave the player's aim alone. */
#include <assert.h>
#include <math.h>
#include <string.h>

#include <ninja.h>
#include <sg_xpt.h>

#include "collision/collision.h"
#include "player/player.h"
#include "system/angle.h"
#include "system/task.h"
#include "system/util.h"

static struct task_work work, other;
static struct task offer;
static struct player record;
static struct player_motion motion;
static struct collision_work contact;
static int searches, reads;
static Angle stick;
static Float stroke;
NJS_VECTOR world_gravity;

static int player_offer_flags(struct task_work *w, struct player *p)
{
    searches++;
    return 0;
}

Bool player_read_stick(struct task_work *w, struct player *p, Angle *angle,
                       Float *strength)
{
    reads++;
    if (!stroke) {
        return FALSE;
    }
    if (angle) {
        *angle = stick;
    }
    if (strength) {
        *strength = stroke;
    }
    return TRUE;
}

void turn_from_world(struct task_work *w, NJS_VECTOR *v)
{
}

Float njScalor(NJS_VECTOR *v)
{
    return sqrtf((v->x * v->x) + (v->y * v->y) + (v->z * v->z));
}
Float njScalor2(NJS_VECTOR *v)
{
    return (v->x * v->x) + (v->y * v->y) + (v->z * v->z);
}
Float njUnitVector(NJS_VECTOR *v)
{
    Float length = njScalor(v);

    v->x /= length;
    v->y /= length;
    v->z /= length;
    return length;
}
void njSubVector(NJS_VECTOR *vd, NJS_VECTOR *vs)
{
    vd->x -= vs->x;
    vd->y -= vs->y;
    vd->z -= vs->z;
}
Float njInnerProduct(NJS_VECTOR *v1, NJS_VECTOR *v2)
{
    return (v1->x * v2->x) + (v1->y * v2->y) + (v1->z * v2->z);
}
#include "contact.inc"
#include "turn.inc"
#include "extracted.inc"
#include "start.inc"

static void approach(Float x, Float y, Float z, int grade)
{
    motion.spd = (NJS_VECTOR){x, y, z};
    assert(player_move_into_offer(&work, &motion, &record) == grade);
}

/* The object is on the player's right, or the wall faces left. */
static void grades(void)
{
    approach(2, 0, 0, PLAYER_WALL_HEAD_ON);
    approach(1, 0, 1, PLAYER_WALL_ASKEW);
    approach(0, 0, 2, PLAYER_WALL_ACROSS);
    approach(-2, 0, 0, PLAYER_WALL_AWAY);
    approach(0, 0, 0, PLAYER_WALL_NONE);
    approach(0, 2, 0, PLAYER_WALL_ACROSS);
    work.ang.y = stick = 0x1800;
    assert(player_face_offer(&work, &motion, &record) == PLAYER_WALL_HEAD_ON);
    assert(player_stick_into_offer(&work, &record) == PLAYER_WALL_ASKEW);
}

static void push(Angle angle, Float strength, Float expected)
{
    stick = angle;
    stroke = strength;
    reads = searches = 0;
    record.accel.x = 99;
    player_accel_push(&work, &motion, &record);
    assert(reads == 1 &&
           searches == (record.hold_offer == NULL && work.collision != NULL));
    assert(record.accel.x == expected);
}

int main(void)
{
    work.collision = &contact;
    contact.flags = COLLISION_SIDE;
    contact.normal = (NJS_VECTOR){0, 9, 1};
    record.spd.x = 1;
    record.consts.ground_accel = 4;
    record.consts.ground_drag = 1;
    record.hold_offer = &offer;
    offer.work = &other;
    other.pos.x = 4;
    stroke = 1;
    grades();
    other.pos = (NJS_POINT3){0, 3, 0};
    approach(0, 1, 0, PLAYER_WALL_HEAD_ON);

    /* A vertical separation still grades motion. For yaw only the
     * side contact can supply a heading. Without it keep the aim. */
    work.ang.y = stick = 0xc000;
    assert(player_face_offer(&work, &motion, &record) == PLAYER_WALL_HEAD_ON);
    assert(player_stick_into_offer(&work, &record) == PLAYER_WALL_HEAD_ON);
    player_start_push(&work, &motion, &record);
    assert((motion.aim_y & ANGLE_MASK) == 0xc000);
    contact.flags = 0;
    motion.aim_y = 100;
    work.ang.y = 200;
    player_start_push(&work, &motion, &record);
    push(0, 1, -1);
    assert(motion.aim_y == 100 && work.ang.y == 200);
    assert(player_face_offer(&work, &motion, &record) == PLAYER_WALL_NONE);
    assert(player_stick_into_offer(&work, &record) == PLAYER_WALL_NONE);

    contact.flags = COLLISION_SIDE;
    other.pos.y = 0;
    contact.normal.x = -1;
    contact.normal.z = 0;
    grades();
    record.hold_offer = NULL;
    grades();

    player_start_push(&work, &motion, &record);
    assert(motion.aim_y == 0 && record.anim.next == ANIM_PUSH_START);
    push(0x1400, .5F, 2);
    assert(work.ang.y == 0);
    push(0x1401, .5F, -1);
    push(0x6000, .5F, -1);
    push(0x6001, .5F, -2);
    push(0, 0, -1);

    contact.flags = 0;
    motion.aim_y = 100;
    work.ang.y = 200;
    player_start_push(&work, &motion, &record);
    push(0, 1, -1);
    assert(motion.aim_y == 100 && work.ang.y == 200);
    assert(player_face_offer(&work, &motion, &record) == PLAYER_WALL_NONE);
    assert(player_stick_into_offer(&work, &record) == PLAYER_WALL_NONE);
    approach(1, 0, 0, PLAYER_WALL_NONE);
    contact.flags = COLLISION_SIDE;
    contact.normal.x = 0;
    approach(1, 0, 0, PLAYER_WALL_NONE);
    work.collision = NULL;
    push(0, 1, -1);
    return 0;
}
