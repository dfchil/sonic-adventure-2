/* the messenger where the heap has no room for its collider's collision
 * record, and a placed one and a summoned one where it has none for the
 * body */
#include <assert.h>
#include <string.h>

#include <ninja.h>
#include <shinobi.h>

#include "hud/message_window.h"
#include "object/placement.h"
#include "player/player.h"
#include "shared/common_object.h"
#include "shared/messenger.h"
#include "shared/messenger_art.h"
#include "sound/sound.h"
#include "system/game_state.h"
#include "system/task.h"
#include "tests/stages/object_world.h"

struct game_state game_state;
struct task_work *player_work[PLAYER_SLOTS];
struct trail_style messenger_trail_style;

/* TRUE where body_init gives no body */
static Bool body_fails;
/* the sounds sound_play has played */
static int sounds;

void body_init(struct task *task)
{
    task->force.p = body_fails ? NULL : syCalloc(1, sizeof(struct body));
}

void body_destroy(struct task *task)
{
    syFree(task->force.p);
    task->force.p = NULL;
}

struct trail *trail_alloc(struct trail_style *style, int count)
{
    return NULL;
}

void trail_free(struct trail_style *style, struct trail *trail)
{
}

Bool player_get_past(int slot, int back, NJS_POINT3 *pos, struct angles *ang)
{
    return FALSE;
}

int player_character(int slot)
{
    return 0;
}

struct task *message_window_open_at_voice(int kind, const char *text, int time,
                                          int language, struct task **owner,
                                          int voice_base)
{
    return NULL;
}

Sint8 sound_play(int id, const void *key, Sint8 priority, Sint16 volume)
{
    sounds++;
    return 0;
}

int main(void)
{
    struct placement placement;
    struct task *messenger;
    struct task *summoned;
    NJS_POINT3 pos = {0.0F, 0.0F, 0.0F};

    memset(&placement, 0, sizeof(placement));
    task_init();
    /* without collision records, the messenger keeps no collider */
    collision_fails = TRUE;
    messenger =
        object_start(TASK_MOTION | TASK_WORK, messenger_init, &placement);
    assert(messenger != NULL && messenger->force.p != NULL);
    assert(messenger->child == NULL);
    task_destroy(messenger);
    assert(heap_live == 0);
    /* a placed messenger without a body makes no collider. it ends at its
     * next step */
    collision_fails = FALSE;
    body_fails = TRUE;
    messenger =
        object_start(TASK_MOTION | TASK_WORK, messenger_init, &placement);
    assert(messenger != NULL && messenger->step == task_destroy);
    assert(messenger->child == NULL);
    task_step_level(OBJECT_LEVEL);
    assert(task_levels[OBJECT_LEVEL] == NULL && heap_live == 0);
    /* a summon without a body leaves nothing behind, and makes no sound */
    summoned = messenger_create(&pos, 0, 0, 0, MESSENGER_SUMMON, NULL);
    assert(summoned == NULL);
    /* a summon without a parent is a root task of level 2, OBJECT_LEVEL */
    assert(task_levels[OBJECT_LEVEL] == NULL && sounds == 0);
    assert(heap_live == 0);
    return 0;
}
