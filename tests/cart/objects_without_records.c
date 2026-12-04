/* the checkpoint's and the jump ramp's first steps where the heap withholds
 * each record the step takes: its collision record, the record's copy of its
 * shape, or its land. the scheduler and the collision allocator are the
 * game's. a step that lacks a record kills its task, and the next walk of the
 * level destroys it: no block stays held, and no land stays in the world.
 * test_objects.py's ObjectInitFailures empties each object's draw and the
 * functions no step here reaches */
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <ninja.h>
#include <shinobi.h>

#include "cart/objects.h"
#include "cart/race.h"
#include "cart/ramp_art.h"
#include "cart/vehicle.h"
#include "collision/collision.h"
#include "collision/world.h"
#include "object/set.h"
#include "sound/sound.h"
#include "system/game_state.h"
#include "system/task.h"
#include "system/timer.h"
#include "vmu/vibration.h"

struct game_state game_state;
struct cart_race cart_race;
struct task *cart_racers[CART_RACERS];
NJS_OBJECT cart_jump_land;

/* the blocks task_create takes for a task and its work */
enum { TASK_BLOCKS = 2 };
/* the blocks each step takes: the collision record, its shape's copy and the
 * land. the checkpoint takes them in that order, and the ramp takes its land
 * first */
enum { STEP_BLOCKS = 3 };
/* the count of blocks the heap has given, the count at which it gives none,
 * the blocks it holds out, and the lands in the world */
static int allocations, fail_at, live_blocks, lands;

void *syMalloc(Uint32 size)
{
    void *block;
    if (++allocations == fail_at) {
        return NULL;
    }
    block = malloc(size);
    assert(block != NULL);
    live_blocks++;
    return block;
}

void *syCalloc(Uint32 count, Uint32 size)
{
    void *block = syMalloc(count * size);
    if (block != NULL) {
        memset(block, 0, count * size);
    }
    return block;
}

void syFree(void *block)
{
    assert(block != NULL && live_blocks > 0);
    live_blocks--;
    free(block);
}

void world_add(Sint32 flags, struct task *task, NJS_OBJECT *object)
{
    (void)flags;
    assert(object != NULL && object == task->motion.p);
    lands++;
}

void world_remove(struct task *task, NJS_OBJECT *object)
{
    assert(object != NULL && object == task->motion.p && lands > 0);
    lands--;
}

Bool cart_out_of_range(NJS_POINT3 *pos)
{
    (void)pos;
    return FALSE;
}

Bool placement_try_leave(struct task *task)
{
    (void)task;
    return FALSE;
}

void sound_detach_task(const struct task *task)
{
    (void)task;
}

void profile_step_start(void (*step)(struct task *), const char *name)
{
    (void)step;
    (void)name;
}

void profile_step_end(void (*step)(struct task *))
{
    (void)step;
}

void njMemCopy(void *dest, const void *source, Sint32 size)
{
    memcpy(dest, source, (size_t)size);
}

Float njSqrt(Float value)
{
    return (Float)sqrt(value);
}

Float njScalor(NJS_VECTOR *v)
{
    return njSqrt(v->x * v->x + v->y * v->y + v->z * v->z);
}

/* no step here reaches past its first: no racer touches an object */
static void unreached(void)
{
    assert(!"a step ran past its first");
}

Bool cart_is_racer(struct task *task)
{
    (void)task;
    unreached();
    return FALSE;
}

void cart_show_time_extension(void)
{
    unreached();
}

Sint8 sound_play(int id, const void *key, Sint8 priority, Sint16 volume)
{
    (void)id;
    (void)key;
    (void)priority;
    (void)volume;
    unreached();
    return 0;
}

void cart_launch(struct task *task, NJS_VECTOR *velocity)
{
    (void)task;
    (void)velocity;
    unreached();
}

Bool cart_driver_sound(struct task *task, int sound)
{
    (void)task;
    (void)sound;
    unreached();
    return FALSE;
}

void vibration_start(int player, int power, int freq, int time)
{
    (void)player;
    (void)power;
    (void)freq;
    (void)time;
    unreached();
}

Bool njPushMatrixEx(void)
{
    unreached();
    return TRUE;
}

Bool njPopMatrixEx(void)
{
    unreached();
    return TRUE;
}

void njUnitMatrix(NJS_MATRIX *m)
{
    (void)m;
    unreached();
}

void njRotateY(NJS_MATRIX *m, Angle ang)
{
    (void)m;
    (void)ang;
    unreached();
}

void njCalcVector(NJS_MATRIX *m, NJS_VECTOR *vs, NJS_VECTOR *vd)
{
    (void)m;
    (void)vs;
    (void)vd;
    unreached();
}

/* make an object whose first step is step, while the heap withholds the
 * failure'th block that step takes, or none where failure is 0. run its first
 * step, then destroy it */
static void make(void (*step)(struct task *task), int failure)
{
    struct task *task;

    allocations = 0;
    fail_at = failure ? TASK_BLOCKS + failure : 0;
    task = task_create(TASK_WORK, 2, step, "object");
    assert(task != NULL && live_blocks == TASK_BLOCKS);
    task_step_level(2);
    if (failure) {
        assert(task->step == task_destroy);
        task_step_level(2);
    } else {
        assert(task->step == step && task->work->collision != NULL);
        assert(live_blocks == TASK_BLOCKS + STEP_BLOCKS && lands == 1);
        task_destroy(task);
    }
    assert(task_levels[2] == NULL);
    assert(live_blocks == 0 && lands == 0);
}

int main(void)
{
    int failure;

    task_init();
    for (failure = 0; failure <= STEP_BLOCKS; failure++) {
        make(cart_checkpoint_step, failure);
        make(cart_jump_step, failure);
    }
    return 0;
}
