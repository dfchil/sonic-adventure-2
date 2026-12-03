/* TOGGLE_SUPER_FORM (engine/dc/ultimate/super_form.c and
 * super_form_table.c) on the host: the draw's action tables against the
 * game's own, the tuning's exact round trip, the stage test, and the
 * manager's life: wrap, Up at 50 rings, the drain, the turns back, a failed
 * load, the heap guard, a killed task and the stage's end. The engine calls
 * are stubs below. */
#include <assert.h>
#include <string.h>
#include <ninja.h>
#include <shinobi.h>
#include "engine/dc/ultimate/toggles.h"
#include "engine/dc/ultimate/super_form.h"
#include "engine/dc/online/online.h"
#include "player/player.h"
#include "save/save.h"
#include "sound/adx.h"
#include "stage/stage.h"
#include "system/game_state.h"
#include "system/pad.h"
#include "system/task.h"

static const struct player_action sonic_animations[SUPER_FORM_ANIMS] = {
#include "player/sonic/sonic_animations.inc"
};
static const struct player_action shadow_animations[SUPER_FORM_ANIMS] = {
#include "player/sonic/shadow_animations.inc"
};

/* ---- stubs ---- */
struct save_data save_data;
struct game_state game_state;
struct model_entry model_table[MODEL_SLOTS];
struct task *player_tasks[PLAYER_SLOTS];
struct player *player_records[PLAYER_SLOTS];
PDS_PERIPHERAL player_pad_records[PAD_PLAYERS];
Uint32 online_remote_slots;
struct sound_streams *sound_streams;
static Uint8 effective[TOGGLE_COUNT];
static int stage_id = 13, stage_mode = STAGE_PLAY;
static Uint32 heap_block = 0x200000;
static Bool fail_models, fail_textures;
static int model_reads, model_frees, texture_loads, texture_frees;
static int music_next, music_drops;
static struct task *tasks_made[16];
static int task_count, tasks_destroyed;

Sint32 ultimate_toggle_value(enum ultimate_toggle t) { return effective[t]; }
int stage_current_id(void) { return stage_id; }
int stage_get_mode(void) { return stage_mode; }
Sint16 ring_count(int player) { return game_state.rings[player & 1]; }
void ring_add(int player, Sint16 count)
{
    game_state.rings[player & 1] += count;
    if (game_state.rings[player & 1] < 0) game_state.rings[player & 1] = 0;
}
void music_play_next(const char *name) { assert(!strcmp(name, "boss_07.adx")); music_next++; }
void music_drop_played(void) { music_drops++; }
void syMallocStat(Uint32 *free_bytes, Uint32 *block) { *free_bytes = *block = heap_block; }
void syFree(void *p) { (void)p; }

/* a model file: the super body and head, and a copy of the body's slot
 * (which the player's own file already holds) and of slot 7 (empty) */
static NJS_CNK_OBJECT objects[8];
static struct model_entry sonic_file[6];
static NJS_TEXLIST textures;
struct model_entry *model_file_read(const char *name)
{
    struct model_entry *list = sonic_file;
    Bool shadow = strcmp(name, "SSHADOWMDL.PRS") == 0;
    int base = shadow ? SUPER_FORM_SUPER_SHADOW_BODY : SUPER_FORM_SUPER_SONIC_BODY;
    int body = shadow ? SUPER_FORM_SHADOW_BODY : SUPER_FORM_SONIC_BODY;
    int i;

    model_reads++;
    if (fail_models) return NULL;
    list[0].index = base;          list[0].object = &objects[0];
    list[1].index = base + 3;      list[1].object = &objects[1];
    list[2].index = body;          list[2].object = &objects[2];
    list[3].index = body + 7;      list[3].object = &objects[3];
    list[4].index = base + 25;     list[4].object = &objects[4];
    list[5].index = -1;            list[5].object = NULL;
    for (i = 0; list[i].index != -1; i++)
        if (model_table[list[i].index].object == NULL)
            model_table[list[i].index].object = list[i].object;
    return list;
}
void model_file_free(struct model_entry *list)
{
    int i;
    model_frees++;
    for (i = 0; list[i].index != -1; i++)
        if (model_table[list[i].index].object == list[i].object)
            model_table[list[i].index].object = NULL;
}
NJS_TEXLIST *texture_load_pvm_alloc(const char *name)
{
    (void)name;
    texture_loads++;
    return fail_textures ? NULL : &textures;
}
Sint32 njReleaseTexture(NJS_TEXLIST *list) { (void)list; texture_frees++; return 0; }

static struct task task_store[16];
struct task *task_create(Uint16 flags, int level, void (*step)(struct task *task),
                         const char *name)
{
    struct task *task = &task_store[task_count];
    (void)flags; (void)level; (void)name;
    memset(task, 0, sizeof(*task));
    task->step = step;
    tasks_made[task_count++] = task;
    return task;
}
void task_destroy(struct task *task)
{
    if (task->destructor) task->destructor(task);
    task->destructor = NULL;
    tasks_destroyed++;
}

/* the player: its step counts, its draw checks what the wrap set */
static NJS_CNK_OBJECT own_body, own_head;
static struct player record;
static struct task_work work;
static struct task player_task;
static int steps, draws, destroys;
static NJS_TEXLIST own_textures;
static const struct player_action *drawn_actions;
static NJS_TEXLIST *drawn_textures;
static Uint32 drawn_upgrades;
static NJS_CNK_OBJECT *drawn_head;
static void player_step(struct task *task) { (void)task; steps++; }
static void player_draw(struct task *task)
{
    (void)task;
    draws++;
    drawn_actions = record.anim.actions;
    drawn_textures = record.by_character.sonic.texlist;
    drawn_upgrades = record.upgrades;
    drawn_head = model_table[3].object;
}
static void player_destroy(struct task *task) { (void)task; destroys++; }

static void make_player(int character, const struct player_action *table)
{
    memset(&record, 0, sizeof(record));
    memset(&player_task, 0, sizeof(player_task));
    record.character = (Sint8)character;
    record.anim.actions = (struct player_action *)table;
    record.consts.top_speed = 3.0F;
    record.consts.full_speed = 5.09F;
    record.consts.ground_accel = 0.076F;
    record.consts.air_accel = 0.05F;
    record.consts.jump_speed = 1.66F;
    record.consts.speed_limit = 16.0F;
    record.upgrades = 5;
    record.by_character.sonic.texlist = &own_textures;
    player_task.step = player_step;
    player_task.draw = player_draw;
    player_task.destructor = player_destroy;
    player_task.extra.p = &record;
    player_task.work = &work;
    player_tasks[0] = &player_task;
    player_records[0] = &record;
}

static void press_up(void) { player_pad_records[0].press = PDD_DGT_KU; }
static void frame(void)
{
    if (tasks_made[task_count - 1]->step) tasks_made[task_count - 1]->step(tasks_made[task_count - 1]);
    if (player_task.step) player_task.step(&player_task);
    player_pad_records[0].press = 0;
}
static void reset_world(void)
{
    memset(model_table, 0, sizeof(model_table));
    memset(&game_state, 0, sizeof(game_state));
    memset(&save_data, 0, sizeof(save_data));
    memset(effective, 0, sizeof(effective));
    model_table[0].object = &own_body;
    model_table[3].object = &own_head;
    model_table[65].object = &own_body;
    model_table[68].object = &own_head;
    save_data.awards[SAVE_AWARD_LAST_STORY] = 1;
    effective[TOGGLE_SUPER_FORM] = SUPER_FORM_ON;
    stage_id = 13;
    stage_mode = STAGE_PLAY;
    heap_block = 0x200000;
    fail_models = fail_textures = FALSE;
    online_remote_slots = 0;
    ultimate_super_remote = 0;
}

static void test_tables(const struct player_action *table, int body, int super_body)
{
    struct player_action out[SUPER_FORM_ANIMS];
    int i;

    super_form_actions(table, out, SUPER_FORM_ANIMS, body, super_body);
    for (i = 0; i < SUPER_FORM_ANIMS; i++) {
        if (i == SUPER_FORM_ANIM_BALL) {
            assert(out[i].motion == table[SUPER_FORM_ANIM_SPIN].motion);
            assert(out[i].mode == table[SUPER_FORM_ANIM_SPIN].mode);
            assert(out[i].rate == table[SUPER_FORM_ANIM_SPIN].rate);
            assert(out[i].model == super_body);
            continue;
        }
        assert(out[i].motion == table[i].motion && out[i].mode == table[i].mode);
        assert(out[i].next == table[i].next && out[i].rate == table[i].rate);
        assert(out[i].blend_step == table[i].blend_step);
        assert(out[i].model == (table[i].model == body ? super_body : table[i].model));
    }
}

static void test_tuning(void)
{
    struct character_constants c, before;
    Float saved[SUPER_FORM_TUNED];

    memset(&c, 0, sizeof(c));
    c.top_speed = 3.0F; c.full_speed = 5.09F; c.ground_accel = 0.076F;
    c.air_accel = 0.05F; c.jump_speed = 1.66F; c.speed_limit = 16.0F;
    c.fall_limit = 16.0F;
    before = c;
    super_form_tune(&c, saved);
    assert(c.top_speed == 3.0F * 1.5F && c.full_speed == 5.09F * 1.4F);
    assert(c.ground_accel == 0.076F * 1.5F && c.air_accel == 0.05F * 1.5F);
    assert(c.jump_speed == 1.66F * 1.15F);
    assert(c.speed_limit == 16.0F && c.fall_limit == 16.0F);
    super_form_untune(&c, saved);
    assert(memcmp(&c, &before, sizeof(c)) == 0); /* bit-equal */
}

static void test_stages(void)
{
    assert(super_form_stage_ok(13) && super_form_stage_ok(14));
    assert(!super_form_stage_ok(STAGE_BOSS_BIGFOOT));
    assert(!super_form_stage_ok(STAGE_VERSUS_SONIC_1));
    assert(!super_form_stage_ok(STAGE_VERSUS_SONIC_2));
    assert(!super_form_stage_ok(STAGE_CART_1) && !super_form_stage_ok(-1));
}

static void test_life(void)
{
    int i;

    /* wrap at start: files in, the copy of the taken body slot left out and
     * the copy of the empty slot 7 taken back out */
    reset_world();
    make_player(PLAYER_SONIC, sonic_animations);
    ultimate_super_started();
    assert(model_reads == 1 && texture_loads == 1);
    assert(player_task.step != player_step && player_task.draw != player_draw);
    assert(model_table[0].object == &own_body && model_table[7].object == NULL);
    assert(model_table[SUPER_FORM_SUPER_SONIC_BODY].object == &objects[0]);
    /* below 50 rings Up does nothing */
    game_state.rings[0] = 49;
    press_up(); frame();
    assert(steps == 1 && !(ultimate_super_bits & 1));
    /* at 50 rings Up turns super: consts, invincible, music, the draw */
    game_state.rings[0] = 50;
    press_up(); frame();
    assert(ultimate_super_bits & 1);
    assert(record.consts.top_speed == 3.0F * 1.5F);
    assert(record.flags & PLAYER_INVINCIBLE);
    assert(music_next == 1);
    player_task.draw(&player_task);
    assert(drawn_actions != sonic_animations && drawn_actions[0].model == SUPER_FORM_SUPER_SONIC_BODY);
    assert(drawn_textures == &textures && drawn_upgrades == 0);
    assert(drawn_head == &objects[1]); /* the callback's head node stands in */
    assert(record.anim.actions == sonic_animations && record.upgrades == 5);
    assert(record.by_character.sonic.texlist == &own_textures);
    assert(model_table[3].object == &own_head);
    /* a ring a second (the transform's step counts as the first); none
     * while paused */
    for (i = 0; i < 58; i++) frame();
    assert(game_state.rings[0] == 50);
    frame();
    assert(game_state.rings[0] == 49);
    stage_mode = STAGE_PAUSE;
    for (i = 0; i < 120; i++) frame();
    assert(game_state.rings[0] == 49);
    stage_mode = STAGE_PLAY;
    /* Up turns back: consts bit-equal, music back */
    press_up(); frame();
    assert(!(ultimate_super_bits & 1) && !(record.flags & PLAYER_INVINCIBLE));
    assert(record.consts.top_speed == 3.0F && record.consts.jump_speed == 1.66F);
    player_task.draw(&player_task);
    assert(drawn_actions == sonic_animations && drawn_textures == &own_textures);
    /* 0 rings turns back */
    game_state.rings[0] = 50;
    press_up(); frame();
    assert(ultimate_super_bits & 1);
    game_state.rings[0] = 1;
    for (i = 0; i < 60; i++) frame();
    assert(game_state.rings[0] == 0 && !(ultimate_super_bits & 1));
    assert(record.consts.top_speed == 3.0F);
    /* a miss turns back */
    game_state.rings[0] = 80;
    press_up(); frame();
    assert(ultimate_super_bits & 1);
    record.flags |= PLAYER_MISSED;
    frame();
    assert(!(ultimate_super_bits & 1) && record.consts.full_speed == 5.09F);
    record.flags &= ~PLAYER_MISSED;
    /* the stage's end while super: unwrapped, files freed, consts back */
    press_up(); frame();
    assert(ultimate_super_bits & 1);
    ultimate_super_stopping();
    assert(player_task.step == player_step && player_task.draw == player_draw);
    assert(player_task.destructor == player_destroy);
    assert(model_frees == 1 && texture_frees == 1);
    assert(record.consts.top_speed == 3.0F && !(record.flags & PLAYER_INVINCIBLE));
    assert(model_table[SUPER_FORM_SUPER_SONIC_BODY].object == NULL);
    assert(model_table[0].object == &own_body);

    /* a killed player task (task_kill makes task_destroy its step): the
     * stage's end keeps that step and gives the destructor back */
    reset_world();
    make_player(PLAYER_SONIC, sonic_animations);
    ultimate_super_started();
    destroys = 0;
    player_task.step = (void (*)(struct task *))task_destroy;
    ultimate_super_stopping();
    assert(model_frees == 2);
    assert(player_task.step == (void (*)(struct task *))task_destroy);
    assert(player_task.destructor == player_destroy);
    /* a player destroyed while wrapped: the wrapped destructor frees and
     * calls the player's own; the stage's end then finds nothing to do */
    reset_world();
    make_player(PLAYER_SONIC, sonic_animations);
    ultimate_super_started();
    game_state.rings[0] = 50;
    press_up(); frame();
    assert(ultimate_super_bits & 1);
    task_destroy(&player_task);
    assert(destroys == 1 && model_frees == 3 && !(ultimate_super_bits & 1));
    assert(record.consts.top_speed == 3.0F);
    player_tasks[0] = NULL;
    ultimate_super_stopping();
    assert(model_frees == 3);

    /* failed loads and the heap guard leave the form off, Up does nothing */
    reset_world();
    make_player(PLAYER_SHADOW, shadow_animations);
    fail_textures = TRUE;
    ultimate_super_started();
    assert(player_task.step == player_step);
    assert(model_table[SUPER_FORM_SUPER_SHADOW_BODY].object == NULL);
    i = model_reads;
    frame(); frame();
    assert(model_reads == i); /* no retry this stage */
    game_state.rings[0] = 99;
    press_up(); player_task.step(&player_task);
    assert(!(record.flags & PLAYER_INVINCIBLE));
    ultimate_super_stopping();
    reset_world();
    make_player(PLAYER_SHADOW, shadow_animations);
    heap_block = 95144;
    i = model_reads;
    ultimate_super_started();
    assert(model_reads == i && player_task.step == player_step);
    ultimate_super_stopping();

    /* off, locked, bosses, versus, 2P, Amy: nothing wrapped */
    reset_world();
    make_player(PLAYER_SONIC, sonic_animations);
    effective[TOGGLE_SUPER_FORM] = SUPER_FORM_OFF;
    ultimate_super_started();
    assert(player_task.step == player_step);
    ultimate_super_stopping();
    reset_world();
    make_player(PLAYER_SONIC, sonic_animations);
    save_data.awards[SAVE_AWARD_LAST_STORY] = 0;
    ultimate_super_started();
    assert(player_task.step == player_step);
    ultimate_super_stopping();
    reset_world();
    make_player(PLAYER_SONIC, sonic_animations);
    stage_id = STAGE_BOSS_BIGFOOT;
    ultimate_super_started();
    assert(player_task.step == player_step);
    ultimate_super_stopping();
    reset_world();
    make_player(PLAYER_SONIC, sonic_animations);
    game_state.two_players = 1;
    ultimate_super_started();
    assert(player_task.step == player_step);
    ultimate_super_stopping();
    reset_world();
    make_player(PLAYER_SONIC, sonic_animations);
    record.kind = PLAYER_KIND_AMY;
    ultimate_super_started();
    assert(player_task.step == player_step);
    ultimate_super_stopping();

    /* the stage's own music value: no super music */
    reset_world();
    make_player(PLAYER_SHADOW, shadow_animations);
    effective[TOGGLE_SUPER_FORM] = SUPER_FORM_STAGE_MUSIC;
    ultimate_super_started();
    i = music_next;
    game_state.rings[0] = 50;
    press_up(); frame();
    assert((ultimate_super_bits & 1) && music_next == i);
    assert(record.consts.top_speed == 3.0F * 1.5F);
    /* an Up while not in play does nothing */
    stage_mode = STAGE_PAUSE;
    press_up(); frame();
    assert(ultimate_super_bits & 1);
    ultimate_super_stopping();
    assert(record.consts.top_speed == 3.0F);
}

int main(void)
{
    test_tables(sonic_animations, SUPER_FORM_SONIC_BODY, SUPER_FORM_SUPER_SONIC_BODY);
    test_tables(shadow_animations, SUPER_FORM_SHADOW_BODY, SUPER_FORM_SUPER_SHADOW_BODY);
    test_tuning();
    test_stages();
    test_life();
    return 0;
}
