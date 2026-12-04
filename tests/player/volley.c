/* Draw and step a volley shot whose victim's slot is empty: drawn before its
 * first step, as special_1_fire's shot is, after a step that kills it early,
 * after one that finds the slot empty, and after the slot empties between a
 * step and the draw. A draw at an empty slot makes no render call, and one at
 * a live victim draws its sprite. */
#include <assert.h>
#include <stdlib.h>

#include <ninja.h>
#include <sg_xpt.h>

#include "collision/collision.h"
#include "object/set.h"
#include "player/player.h"
#include "player/walker_weapons.h"
#include "system/game_state.h"
#include "system/task.h"
#include "system/util.h"

struct game_state game_state;
struct task *player_tasks[PLAYER_SLOTS];
struct task_work *player_work[PLAYER_SLOTS];

static NJS_SPRITE volley_sprite[1];
static int kills;
/* the draw's render calls, its sprites among them, and whether fog is on */
static int calls;
static int sprites;
static int fog = 1;

void task_kill(struct task *task)
{
    kills++;
}

void njFogDisable(void)
{
    calls++;
    fog = 0;
}
void njFogEnable(void)
{
    calls++;
    fog = 1;
}
void njColorBlendingMode(Int target, Int mode)
{
    calls++;
}
Sint32 njSetTexture(NJS_TEXLIST *texlist)
{
    calls++;
    return 1;
}
void njDrawSprite3D(NJS_SPRITE *sp, Int n, Uint32 attr)
{
    calls++;
    sprites++;
}

/* the shot reaches none of these at an empty slot */
Float njScalor(NJS_VECTOR *v)
{
    abort();
}
void njSubVector(NJS_VECTOR *vd, NJS_VECTOR *vs)
{
    abort();
}
void njAddVector(NJS_VECTOR *vd, NJS_VECTOR *vs)
{
    abort();
}
Float njUnitVector(NJS_VECTOR *v)
{
    abort();
}
Float njInnerProduct(NJS_VECTOR *v1, NJS_VECTOR *v2)
{
    abort();
}
Bool njPushMatrixEx(void)
{
    abort();
}
Bool njPopMatrixEx(void)
{
    abort();
}
void njUnitMatrix(NJS_MATRIX *m)
{
    abort();
}
void njRotate(NJS_MATRIX *m, NJS_VECTOR *v, Angle ang)
{
    abort();
}
void njCalcVector(NJS_MATRIX *m, NJS_VECTOR *vs, NJS_VECTOR *vd)
{
    abort();
}
Float njDistanceP2P(NJS_POINT3 *p1, NJS_POINT3 *p2)
{
    abort();
}
void walker_tracer_create(int player, NJS_POINT3 *from, NJS_POINT3 *to)
{
    abort();
}
void collision_get_shape_center(struct task_work *work,
                                const struct collision_shape *shape,
                                NJS_POINT3 *pos)
{
    abort();
}
Bool placement_try_leave_by(struct task *task, Float range)
{
    abort();
}
Bool collision_register(struct task *task)
{
    abort();
}

#include "extracted.inc"

/* draw the shot, and check that it made no render call */
static void draw_nothing(struct task *task)
{
    calls = 0;
    task->draw(task);
    assert(calls == 0 && sprites == 0 && fog == 1);
}

int main(void)
{
    struct homing shot = {0, 1};
    struct task task = {0};
    struct task parent = {0};
    struct task_work work = {0};
    struct task victim = {0};
    struct player record = {0};
    NJS_TEXLIST texlist = {0};

    task.parent = &parent;
    task.work = &work;
    task.extra.p = &shot;
    task.draw = volley_draw;
    draw_nothing(&task);
    game_state.steps = 1;
    volley_step(&task);
    assert(kills == 1);
    draw_nothing(&task);
    game_state.steps = 2;
    volley_step(&task);
    assert(kills == 2);
    draw_nothing(&task);
    /* a live victim's sprite, then the slot emptied before the next draw */
    record.by_character.mech.effects_texlist = &texlist;
    victim.extra.p = &record;
    player_tasks[1] = &victim;
    task.draw(&task);
    assert(sprites == 1 && fog == 1 && volley_sprite->tlist == &texlist);
    sprites = 0;
    player_tasks[1] = NULL;
    draw_nothing(&task);
    return 0;
}
