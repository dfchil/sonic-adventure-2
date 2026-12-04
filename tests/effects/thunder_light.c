/* a bolt whose segment passes its length: thunder_step kills the segment's
 * light only where the heap gave one, flashes, and leaves Ninja's matrix stack
 * as deep as it found it */
#include <assert.h>
#include <stdlib.h>

#include "effect/thunder.c"

struct game_state game_state;
struct player_hooks player_hooks;
struct task_work *player_work[PLAYER_SLOTS];
struct player *player_records[PLAYER_SLOTS];
/* the light's task and record the heap gives where give_light is set */
static struct task light_task;
static struct thunder_light light;
static Bool give_light;
static int kills;
/* the matrices pushed and not yet popped */
static int depth;

/* the heap gives the light's task only where give_light is set, so
 * thunder_light_task_create otherwise returns null */
struct task *task_create(Uint16 flags, int level,
                         void (*step)(struct task *task), const char *name)
{
    return give_light ? &light_task : NULL;
}

void task_kill(struct task *task)
{
    assert(task == &light_task);
    kills++;
}

void task_destroy(struct task *task)
{
}

void *syMalloc(Uint32 size)
{
    assert(size == sizeof(light));
    return &light;
}

Bool njPushMatrixEx(void)
{
    depth++;
    return TRUE;
}

Bool njPopMatrixEx(void)
{
    assert(depth > 0);
    depth--;
    return TRUE;
}

void njUnitMatrix(NJS_MATRIX *m)
{
}

void njAddVector(NJS_VECTOR *vd, NJS_VECTOR *vs)
{
    vd->x += vs->x;
    vd->y += vs->y;
    vd->z += vs->z;
}

void njSubVector(NJS_VECTOR *vd, NJS_VECTOR *vs)
{
    vd->x -= vs->x;
    vd->y -= vs->y;
    vd->z -= vs->z;
}

Float njUnitVector(NJS_VECTOR *v)
{
    return 0.0F;
}

Float njDistanceP2L(NJS_POINT3 *p, NJS_LINE *l, NJS_POINT3 *cp)
{
    *cp = *p;
    return 0.0F;
}

/* every distance is 0, past the bolt's length of -1 */
Float njDistanceP2P(NJS_POINT3 *p1, NJS_POINT3 *p2)
{
    return 0.0F;
}

void line_queue(NJS_POINT3 *points, NJS_COLOR *colors, enum line_kind kind)
{
}

static int flashes;

static void count_flash(Float x, Float y, Float z, Float scale, Uint8 sparks,
                        Float depth_bias)
{
    flashes++;
}

/* step a bolt of one step whose length, -1, its first segment passes */
static void step_bolt(void)
{
    struct thunder_bolt bolt = {0};
    struct task task = {0};

    bolt.steps = 1;
    bolt.length = -1.0F;
    task.extra.p = &bolt;
    thunder_step(&task);
}

int main(void)
{
    player_hooks.flash = count_flash;
    step_bolt();
    assert(kills == 0 && flashes == 1 && depth == 0);
    give_light = TRUE;
    step_bolt();
    assert(kills == 1 && flashes == 2 && depth == 0);
    return 0;
}
