/* Picking up one object or shaking the other depends on which touch wins
 * a tie. The distance estimate in the port's inline njDistanceP2P separates
 * these two by one bit. */
#include <assert.h>
#include <math.h>

#include "collision/collision.h"
#include "object/fall.h"
#include "player/player.h"
#include "system/angle.h"
#include "system/math.h"
#include "system/task.h"

struct task *player_tasks[PLAYER_SLOTS];

void task_destroy(struct task *task)
{
    assert(0);
}

struct task *collision_first_with_id(struct task *task, Uint8 id)
{
    assert(0);
    return NULL;
}

#include "turn.inc"
#include "extracted.inc"

int main(void)
{
    struct task tasks[3] = {0};
    struct task_work work[3] = {0};
    struct collision_work contacts[3] = {0};
    struct collision_shape shapes[3] = {0};
    struct player record = {0};
    int i;

    for (i = 0; i < 3; i++) {
        tasks[i].work = &work[i];
        work[i].collision = &contacts[i];
        contacts[i].shapes = &shapes[i];
    }
    player_tasks[0] = &tasks[0];
    record.character = PLAYER_SONIC;
    work[0].ang.y = QUARTER_TURN;
    contacts[0].flags = COLLISION_TOUCHED | COLLISION_SIDE;
    contacts[0].hits[0].task = &tasks[1];
    contacts[0].hits[1].task = &tasks[2];
    work[1].pos = (NJS_POINT3){2.25F, 3.0F / 4096, 1.6875F};
    work[1].id = FALL_KIND_NORMAL;
    work[1].flags = FALL_OFFERABLE | FALL_UNK_200;
    work[2].pos = (NJS_POINT3){-2.25F, 0, 1.6875F};
    work[2].id = FALL_KIND_SHAKE;
    work[2].flags = FALL_OFFERABLE | FALL_SHAKABLE;
    assert(player_action_flags(work, &record) == ACTION_FLAG_200);
    assert(record.hold_offer == &tasks[1]);

    record.hold_offer = NULL;
    shapes[1].id = SHAPE_ID_NO_OFFER;
    assert(player_action_flags(work, &record) == ACTION_FLAG_800);
    assert(record.hold_offer == &tasks[2]);
    return 0;
}
