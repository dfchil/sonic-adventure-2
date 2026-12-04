/* Draw a ricochet whose player's slot is empty, with fog on and with it off:
 * the draw makes no render call, and leaves fog as it was. A ricochet whose
 * player is live draws its sprite. */
#include <assert.h>
#include <stdlib.h>

#include <ninja.h>
#include <sg_xpt.h>

#include "player/player.h"
#include "system/task.h"

/* the draw tests it only where the slot holds a task */
#define LASER_UPGRADES 0

struct task *player_tasks[PLAYER_SLOTS];
struct player *player_records[PLAYER_SLOTS];

static NJS_SPRITE ricochet_sprite[1];
/* the draw's render calls, its sprites among them, and whether fog is on */
static int calls;
static int sprites;
static int fog;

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

#include "extracted.inc"

int main(void)
{
    struct ricochet ricochet = {0, 1};
    struct task task = {0};
    struct task_work work = {0};
    struct task owner = {0};
    struct player record = {0};
    NJS_TEXLIST texlist = {0};

    task.work = &work;
    task.extra.p = &ricochet;
    ricochet_draw(&task);
    assert(calls == 0 && fog == 0);
    fog = 1;
    ricochet_draw(&task);
    assert(calls == 0 && fog == 1);
    /* a live player's ricochet draws its sprite, and turns fog back on */
    record.by_character.mech.effects_texlist = &texlist;
    owner.extra.p = &record;
    player_tasks[1] = &owner;
    player_records[1] = &record;
    fog = 0;
    ricochet_draw(&task);
    assert(sprites == 1 && fog == 1 && ricochet_sprite->tlist == &texlist);
    return 0;
}
