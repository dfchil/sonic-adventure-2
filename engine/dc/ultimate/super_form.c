/* TOGGLE_SUPER_FORM (HANDOFF_super_form.md): Super Sonic and Super Shadow in
 * the action stages once Last Story is cleared. D-pad Up at 50 rings turns
 * the player super; Up again, 0 rings, a miss or the stage's end turns him
 * back.
 *
 * Resident in the Ultimate area. toggles_stage.c calls
 * ultimate_super_started after the stage overlay's init (the players exist
 * and their own files are in) and ultimate_super_stopping before its exit.
 * Started makes one manager task (PLAYER_LEVEL, so a miss's
 * task_destroy_levels_2_to_5 keeps it) that wraps each Sonic or Shadow
 * player task's step, draw and destructor. The super files (the DC disc's
 * Final Hazard SSONICMDL/SSHADOWMDL and their PVMs) load into the heap when
 * a player is wrapped and free when it is unwrapped or destroyed. A load
 * that fails, or a heap without SUPER_HEAP_RESERVE to spare after it, leaves
 * the form off for that character until the next stage: never a crash. */
#include <string.h>
#include <ninja.h>
#include <shinobi.h>
#include "engine/dc/ultimate/toggles.h"
#include "engine/dc/ultimate/super_form.h"
#include "engine/dc/online/online.h"
#include "hud/hud.h"
#include "player/player.h"
#include "save/save.h"
#include "sound/adx.h"
#include "stage/stage.h"
#include "system/game_state.h"
#include "system/pad.h"
#include "system/task.h"
#include "system/texture.h"

/* the slots wrapped: the local player (0) and an online remote (1) */
#define SLOTS 2
/* the biggest heap block a load must leave free besides its own file: room
 * for the stage's own allocations in play (tasks, effects, texture lists) */
#define SUPER_HEAP_RESERVE 0x28000
/* Shadow's run parts (sonic.c SHADOW_RUN_PART_1): nulled for the super draw,
 * which skips the block that draws them */
#define SHADOW_RUN_PART_1 92
#define SUPER_MUSIC "boss_07.adx"

Uint8 ultimate_super_bits;
Uint8 ultimate_super_remote;

/* a character's super files, shared by the slots that play it */
struct super_files {
    const char *models_name;
    const char *textures_name;
    Uint32 size; /* the decoded model file, for the heap test */
    int body; /* the character's body slot */
    int super_body; /* its super body's slot */
    const Uint8 *nodes; /* body-relative slots the motion callback watches */
    int node_count;
    struct model_entry *models;
    NJS_TEXLIST *textures;
    int users;
    Bool failed; /* a load failed this stage: no retry until the next */
};

/* the nodes sonic_motion_callback and shadow_motion_callback compare, less
 * the body (0: the LOD swap), the ball (6: none in the super sets), the head
 * shadow (7) and the quills (21: the jiggle's). their super twins lie
 * super_body - body further on. during a super draw they stand in, so the
 * callback keeps unk_230 and the rest on the super body */
static const Uint8 sonic_nodes[] = {1, 2, 3, 4, 5, 8, 9, 10, 11, 12,
                                    15, 16, 17, 18, 22, 23, 24};
static const Uint8 shadow_nodes[] = {1, 2, 3, 4, 5, 8, 9, 10, 11, 12,
                                     15, 16, 17, 18, 22, 23, 24, 25, 26};
#define NODES_MOST (sizeof(shadow_nodes))

static struct super_files files[2] = {
    {"SSONICMDL.PRS", "SSONICTEX", 81456, SUPER_FORM_SONIC_BODY,
     SUPER_FORM_SUPER_SONIC_BODY, sonic_nodes, sizeof(sonic_nodes)},
    {"SSHADOWMDL.PRS", "SSHADOWTEX", 95144, SUPER_FORM_SHADOW_BODY,
     SUPER_FORM_SUPER_SHADOW_BODY, shadow_nodes, sizeof(shadow_nodes)},
};

struct super_slot {
    struct task *task; /* the player task wrapped, or null */
    void (*step)(struct task *task);
    void (*draw)(struct task *task);
    void (*destructor)(struct task *task);
    struct super_files *files;
    /* the record's table that actions was made from: the draw swaps only
     * while the record still plays it */
    const struct player_action *source;
    struct player_action actions[SUPER_FORM_ANIMS];
    Bool super;
    Bool music; /* this slot started the super music */
    Sint32 drain; /* steps to the next ring drained */
    Float saved[SUPER_FORM_TUNED];
};

static struct super_slot slots[SLOTS];
static struct task *manager;
static Bool local_unlocked;

/* TRUE where model_table[slot] holds list's own entry for slot */
static Bool owned(const struct model_entry *list, int slot)
{
    int i;

    if (list == NULL || model_table[slot].object == NULL) {
        return FALSE;
    }
    for (i = 0; list[i].index != -1; i++) {
        if (list[i].index == slot) {
            return list[i].object == model_table[slot].object;
        }
    }
    return FALSE;
}

/* the file's copies of the character's own slots (below super_body) take
 * only slots the player's file left empty. take them back out, so the
 * player's table is as its own file made it */
static void drop_copies(struct super_files *f)
{
    int i;
    int slot;

    for (i = 0; f->models[i].index != -1; i++) {
        slot = f->models[i].index;
        if (slot >= 0 && slot < f->super_body &&
            model_table[slot].object == f->models[i].object &&
            f->models[i].object != NULL) {
            model_table[slot].object = NULL;
        }
    }
}

static struct super_files *files_get(int character)
{
    struct super_files *f = &files[character == PLAYER_SHADOW];
    Uint32 free_bytes;
    Uint32 block;

    if (f->users > 0) {
        f->users++;
        return f;
    }
    if (f->failed) {
        return NULL;
    }
    f->failed = TRUE; /* until every step below holds */
    syMallocStat(&free_bytes, &block);
    if (block < f->size + SUPER_HEAP_RESERVE) {
        return NULL;
    }
    if ((f->models = model_file_read(f->models_name)) == NULL) {
        return NULL;
    }
    drop_copies(f);
    if (!owned(f->models, f->super_body)) {
        /* the super slots were taken: not ours to draw */
        model_file_free(f->models);
        f->models = NULL;
        return NULL;
    }
    if ((f->textures = texture_load_pvm_alloc(f->textures_name)) == NULL) {
        model_file_free(f->models);
        f->models = NULL;
        return NULL;
    }
    f->failed = FALSE;
    f->users = 1;
    return f;
}

static void files_put(struct super_files *f)
{
    if (f == NULL || f->users <= 0 || --f->users > 0) {
        return;
    }
    njReleaseTexture(f->textures);
    syFree(f->textures);
    f->textures = NULL;
    model_file_free(f->models);
    f->models = NULL;
}

/* forget SUPER_MUSIC wherever the music system still holds it. with
 * restart, and the super music still current (waiting or playing), the
 * stage's music starts again (music_drop_played) */
static void drop_music(Bool restart)
{
    struct sound_streams *streams = sound_streams;
    Bool ours = FALSE;

    if (streams == NULL) {
        return;
    }
    if (streams->next != NULL && strcmp(streams->next, SUPER_MUSIC) == 0) {
        syFree(streams->next);
        streams->next = NULL;
        ours = TRUE;
    }
    if (streams->played != NULL && strcmp(streams->played, SUPER_MUSIC) == 0) {
        ours = TRUE;
        if (!restart) {
            syFree(streams->played);
            streams->played = NULL;
        }
    }
    if (restart && ours) {
        music_drop_played();
    }
}

static void enter(struct super_slot *s, struct player *record, Bool local)
{
    super_form_tune(&record->consts, s->saved);
    s->super = TRUE;
    s->drain = SUPER_FORM_DRAIN_STEPS;
    if (local && ultimate_toggle_value(TOGGLE_SUPER_FORM) == SUPER_FORM_ON) {
        music_play_next(SUPER_MUSIC);
        s->music = TRUE;
    }
}

/* restart: bring the stage's music back now (a turn back in play). a miss
 * or the stage's end leaves the music to the stage */
static void leave(struct super_slot *s, struct player *record, Bool restart)
{
    if (!s->super) {
        return;
    }
    super_form_untune(&record->consts, s->saved);
    record->flags &= ~PLAYER_INVINCIBLE;
    s->super = FALSE;
    if (s->music) {
        s->music = FALSE;
        drop_music(restart);
    }
}

static struct super_slot *find(struct task *task)
{
    int i;

    for (i = 0; i < SLOTS; i++) {
        if (slots[i].task == task && task != NULL) {
            return &slots[i];
        }
    }
    return NULL;
}

static void set_bit(int slot, Bool on)
{
    if (on) {
        ultimate_super_bits |= (Uint8)(1 << slot);
    } else {
        ultimate_super_bits &= (Uint8) ~(1 << slot);
    }
}

static void step_wrap(struct task *task);
static void draw_wrap(struct task *task);
static void destroy_wrap(struct task *task);

/* leave the form quietly, free the files and forget the task. the task's
 * pointers must already be its own again, or the task about to go */
static void slot_clear(struct super_slot *s)
{
    int slot = (int)(s - slots);

    if (s->task != NULL && s->task->extra.p != NULL) {
        leave(s, (struct player *)s->task->extra.p, FALSE);
    } else if (s->music) {
        drop_music(FALSE);
    }
    files_put(s->files);
    memset(s, 0, sizeof(*s));
    set_bit(slot, FALSE);
}

static void unwrap(struct super_slot *s)
{
    struct task *task = s->task;

    if (task == NULL) {
        return;
    }
    /* task_kill may have made task_destroy the step: keep that */
    if (task->step == step_wrap) {
        task->step = s->step;
    }
    if (task->draw == draw_wrap) {
        task->draw = s->draw;
    }
    if (task->destructor == destroy_wrap) {
        task->destructor = s->destructor;
    }
    slot_clear(s);
}

static Bool wrappable(int slot, struct task *task)
{
    const struct player *record = player_records[slot];

    if (task == NULL || record == NULL || task->extra.p == NULL ||
        task->draw == NULL || task->step == NULL ||
        (record->character != PLAYER_SONIC &&
         record->character != PLAYER_SHADOW) ||
        record->kind == PLAYER_KIND_AMY ||
        record->kind == PLAYER_KIND_METALSONIC ||
        record->anim.actions == NULL) {
        return FALSE;
    }
    /* the local player needs Last Story; a remote follows its console */
    return ONLINE_REMOTE(slot) || local_unlocked;
}

static void wrap(int slot, struct task *task)
{
    struct super_slot *s = &slots[slot];
    struct player *record = player_records[slot];
    struct super_files *f = files_get(record->character);

    if (f == NULL) {
        return;
    }
    s->task = task;
    s->files = f;
    s->step = task->step;
    s->draw = task->draw;
    s->destructor = task->destructor;
    s->source = record->anim.actions;
    super_form_actions(s->source, s->actions, SUPER_FORM_ANIMS, f->body,
                       f->super_body);
    task->step = step_wrap;
    task->draw = draw_wrap;
    task->destructor = destroy_wrap;
}

static void update(int slot, struct super_slot *s, struct task *task)
{
    struct player *record = (struct player *)task->extra.p;
    struct task_work *work = task->work;
    Bool local = !ONLINE_REMOTE(slot);
    Bool missed = (record->flags & PLAYER_MISSED) != 0;
    Bool playing = stage_get_mode() == STAGE_PLAY && game_state.cleared != 1;

    if (local) {
        if (playing && slot < PAD_PLAYERS &&
            (player_pad_records[slot].press & PDD_DGT_KU)) {
            if (s->super) {
                leave(s, record, TRUE);
            } else if (local_unlocked &&
                       ring_count(slot) >= SUPER_FORM_RINGS && !missed &&
                       work->mode != PLAYER_MODE_EVENT) {
                enter(s, record, TRUE);
            }
        }
    } else if ((ultimate_super_remote & 1) && !missed) {
        if (!s->super) {
            enter(s, record, FALSE);
        }
    } else {
        leave(s, record, FALSE);
    }
    if (s->super) {
        record->flags |= PLAYER_INVINCIBLE;
        if (local && playing && --s->drain <= 0) {
            ring_add(slot, -1);
            s->drain = SUPER_FORM_DRAIN_STEPS;
        }
        if (missed) {
            leave(s, record, FALSE);
        } else if (local && ring_count(slot) <= 0) {
            leave(s, record, TRUE);
        }
    }
    set_bit(slot, s->super);
}

static void step_wrap(struct task *task)
{
    struct super_slot *s = find(task);

    if (s == NULL) {
        return;
    }
    s->step(task);
    /* the step may have ended the task (destroy_wrap cleared the slot) */
    if (s->task == task && task->step == step_wrap) {
        update((int)(s - slots), s, task);
    }
}

static void draw_wrap(struct task *task)
{
    struct super_slot *s = find(task);
    struct super_files *f;
    struct player *sonic;
    struct player *record;
    struct player_action *keep_actions;
    NJS_TEXLIST *keep_textures;
    NJS_CNK_OBJECT *keep_nodes[NODES_MOST];
    NJS_CNK_OBJECT *keep_run = NULL;
    Uint32 keep_upgrades;
    Sint8 keep_costume;
    int i;
    int slot;

    if (s == NULL) {
        return;
    }
    f = s->files;
    sonic = (struct player *)task->extra.p;
    record = (struct player *)&sonic->slot;
    if (!s->super || record->anim.actions != s->source ||
        (task->work->mode == PLAYER_MODE_EVENT && record->event != NULL)) {
        s->draw(task);
        return;
    }
    keep_actions = record->anim.actions;
    keep_textures = sonic->by_character.sonic.texlist;
    keep_upgrades = record->upgrades;
    keep_costume = record->costume;
    for (i = 0; i < f->node_count; i++) {
        slot = f->body + f->nodes[i];
        keep_nodes[i] = model_table[slot].object;
        if (owned(f->models, f->super_body + f->nodes[i])) {
            model_table[slot].object =
                model_table[f->super_body + f->nodes[i]].object;
        }
    }
    if (record->character == PLAYER_SHADOW) {
        keep_run = model_table[SHADOW_RUN_PART_1].object;
        model_table[SHADOW_RUN_PART_1].object = NULL;
    }
    record->anim.actions = s->actions;
    sonic->by_character.sonic.texlist = f->textures;
    /* the upgrades' and costume's parts hang on nodes the super body lacks,
     * in the character's own textures */
    record->upgrades = 0;
    record->costume = 0;
    s->draw(task);
    record->costume = keep_costume;
    record->upgrades = keep_upgrades;
    sonic->by_character.sonic.texlist = keep_textures;
    record->anim.actions = keep_actions;
    if (record->character == PLAYER_SHADOW) {
        model_table[SHADOW_RUN_PART_1].object = keep_run;
    }
    for (i = 0; i < f->node_count; i++) {
        model_table[f->body + f->nodes[i]].object = keep_nodes[i];
    }
}

static void destroy_wrap(struct task *task)
{
    struct super_slot *s = find(task);
    void (*destructor)(struct task *task);

    if (s == NULL) {
        return;
    }
    destructor = s->destructor;
    task->destructor = destructor;
    slot_clear(s);
    if (destructor != NULL) {
        destructor(task);
    }
}

static void manager_step(struct task *task)
{
    int slot;
    struct super_slot *s;

    (void)task;
    for (slot = 0; slot < SLOTS; slot++) {
        s = &slots[slot];
        if (s->task != NULL && s->task != player_tasks[slot]) {
            /* another task took the slot without the old one's destructor:
             * forget the old one untouched */
            s->task = NULL;
            slot_clear(s);
        }
        if (s->task == NULL && wrappable(slot, player_tasks[slot])) {
            wrap(slot, player_tasks[slot]);
        }
    }
}

static void manager_destroy(struct task *task)
{
    int slot;

    (void)task;
    for (slot = 0; slot < SLOTS; slot++) {
        unwrap(&slots[slot]);
    }
    manager = NULL;
    ultimate_super_bits = 0;
}

void ultimate_super_stopping(void)
{
    if (manager != NULL) {
        task_destroy(manager); /* manager_destroy unwraps */
    }
    manager = NULL;
    ultimate_super_bits = 0;
}

void ultimate_super_started(void)
{
    ultimate_super_stopping();
    files[0].failed = files[1].failed = FALSE;
    if (ultimate_toggle_value(TOGGLE_SUPER_FORM) == SUPER_FORM_OFF ||
        game_state.two_players != 0 || game_state.demo != 0 ||
        !super_form_stage_ok(stage_current_id())) {
        return;
    }
    local_unlocked = save_data.awards[SAVE_AWARD_LAST_STORY] != 0;
    memset(slots, 0, sizeof(slots));
    manager = task_create(0, PLAYER_LEVEL, manager_step, "UltSuper");
    if (manager != NULL) {
        manager->destructor = manager_destroy;
        manager_step(manager); /* wrap now, while the stage loads */
    }
}
