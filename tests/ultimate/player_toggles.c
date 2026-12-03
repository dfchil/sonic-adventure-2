/* The player toggles' resident helpers (engine/dc/ultimate/player_toggles.c)
 * and sequence.c's Full Story chaining: the character picker's lists, the
 * makers' gate, break_upgrades, the light dash button, the mech rows, and a
 * story table's end running on into the next story. */
#include <assert.h>
#include <stddef.h>
#include <string.h>
#include <ninja.h>
#include <shinobi.h>
#include "engine/dc/ultimate/toggles.h"
#include "engine/dc/ultimate/player_toggles.h"
#include "main.h"
#include "player/player.h"
#include "save/save.h"
#include "stage/stage.h"
#include "system/flags.h"
#include "system/game_state.h"
#include "system/pad.h"
#include "system/sequence.h"

struct save_data save_data;
struct game_state game_state;
Uint8 game_flags[GAME_FLAGS];
Uint8 game_bits[GAME_BITS];
PDS_PERIPHERAL player_pad_records[PAD_PLAYERS];
static int stage_id = -1, stage_char;
int online_lobby_state(void) { return 0; }
int online_room_number(void) { return 0; }
Bool online_hosting(void) { return FALSE; }
int stage_current_id(void) { return stage_id; }
void stage_set_current(int stage) { stage_id = stage; }
void stage_set_character(int slot, int character)
{
    if (slot == 0) stage_char = character;
}
int player_character(int slot) { (void)slot; return stage_char; }
/* toggles.c's callees the tests never reach */
void ultimate_taint_judge(void) {}
void ultimate_taint_snapshot(void) {}
void ultimate_stage_reset(void) {}

/* player.c's rows: Sonic's and the mechs' (6 and 7) as the image holds them */
struct character_constants character_constants[CHARACTER_KINDS] = {
    {60, 2.0F, 16.0F, 16.0F, 3.0F, 0.6F, 1.66F, 3.0F, 0.23F, 0.46F, 1.39F,
     2.3F, 3.7F, 5.09F, 0.076F, 0.05F, 0.031F, -0.06F, -0.18F, -0.17F,
     -0.028F, {-0.008F, -0.01F, -0.4F}, -0.1F, -0.6F, -0.2825F, 0.3F, 4.0F,
     10.0F, 0.08F, 7.0F, 5.4F},
    {0}, {0}, {0}, {0}, {0},
    {16, 3.0F, 16.0F, 16.0F, 1.0F, 1.0F, 2.6F, 3.0F, 0.23F, 0.46F, 1.39F,
     1.8F, 2.0F, 3.0F, 0.19F, 0.1F, 0.031F, -0.1F, -0.18F, -0.17F,
     -0.028F, {-0.014F, -0.02F, -0.4F}, -0.1F, -0.6F, -0.3375F, 0.3F, 8.0F,
     21.0F, 0.2F, 20.0F, 15.0F},
    {16, 3.0F, 16.0F, 16.0F, 1.0F, 1.0F, 2.6F, 3.0F, 0.23F, 0.46F, 1.39F,
     1.8F, 2.0F, 3.0F, 0.19F, 0.1F, 0.031F, -0.1F, -0.18F, -0.17F,
     -0.028F, {-0.014F, -0.02F, -0.4F}, -0.1F, -0.6F, -0.3375F, 0.3F, 8.0F,
     21.0F, 0.2F, 20.0F, 15.0F},
};

static void set(enum ultimate_toggle t, int value)
{
    ULT_BLOCK[ULT_EFFECTIVE + t] = value;
}

static void choose(enum ultimate_toggle t, int value)
{
    assert(ultimate_toggle_set(t, value));
}

static void picker(void)
{
    /* types come from the cell's character; excluded stages */
    assert(ultimate_play_as_stage(STAGE_CITY_ESCAPE, PLAYER_SONIC));
    assert(!ultimate_play_as_stage(STAGE_GREEN_HILL, PLAYER_SONIC));
    assert(!ultimate_play_as_stage(STAGE_RELAY_SONIC, PLAYER_SONIC));
    assert(!ultimate_play_as_stage(STAGE_RELAY_FIRST, PLAYER_TAILS_MECH));
    assert(!ultimate_play_as_stage(STAGE_CART_1, PLAYER_SONIC));
    assert(!ultimate_play_as_stage(STAGE_CHAO, PLAYER_SONIC));
    assert(!ultimate_play_as_stage(STAGE_CITY_ESCAPE, PLAYER_TAILS));
    /* the cell's character starts the cycle */
    assert(ultimate_play_as_first(PLAYER_SONIC) == 0);
    assert(ultimate_play_as_first(PLAYER_SHADOW) == 1);
    assert(ultimate_play_as_first(PLAYER_ROUGE) == 1);
    assert(ultimate_play_as_first(PLAYER_EGGMAN_MECH) == 1);
    /* closed alts are skipped */
    memset(save_data.awards, 0, sizeof(save_data.awards));
    assert(ultimate_play_as_next(PLAYER_SONIC, 0) == 1);
    assert(ultimate_play_as_next(PLAYER_SONIC, 1) == 0);
    assert(ultimate_play_as_next(PLAYER_SHADOW, 1) == 0);
    /* Amy opens by Sonic's top award; Metal Sonic by Shadow's */
    save_data.awards[SAVE_AWARD_SONIC_TOP] = 1;
    assert(ultimate_play_as_next(PLAYER_SONIC, 1) == 2);
    assert(ultimate_play_as_character(PLAYER_SONIC, 2) == PLAYER_SONIC);
    assert(ultimate_play_as_is_alt(PLAYER_SONIC, 2));
    assert(ultimate_play_as_next(PLAYER_SONIC, 2) == 0);
    save_data.awards[SAVE_AWARD_SHADOW_TOP] = 1;
    assert(ultimate_play_as_next(PLAYER_SONIC, 2) == 3);
    assert(ultimate_play_as_character(PLAYER_SONIC, 3) == PLAYER_SHADOW);
    assert(ultimate_play_as_next(PLAYER_SONIC, 3) == 0);
    /* costume themes close every other look */
    game_state.theme = THEME_COSTUME_X;
    assert(ultimate_play_as_next(PLAYER_SONIC, 1) == 0);
    game_state.theme = THEME_COSTUME_H;
    assert(!ultimate_play_as_open(PLAYER_SONIC, 2));
    game_state.theme = 0;
    /* hunt and mech lists, and their awards */
    assert(ultimate_play_as_character(PLAYER_KNUCKLES, 1) == PLAYER_ROUGE);
    assert(!ultimate_play_as_open(PLAYER_KNUCKLES, 2));
    save_data.awards[SAVE_AWARD_KNUCKLES_TOP] = 1;
    assert(ultimate_play_as_open(PLAYER_KNUCKLES, 2));
    assert(!ultimate_play_as_open(PLAYER_KNUCKLES, 3));
    save_data.awards[SAVE_AWARD_ROUGE_TOP] = 1;
    assert(ultimate_play_as_open(PLAYER_ROUGE, 3));
    assert(ultimate_play_as_character(PLAYER_TAILS_MECH, 1) == PLAYER_EGGMAN_MECH);
    assert(!ultimate_play_as_open(PLAYER_TAILS_MECH, 2));
    save_data.awards[SAVE_AWARD_TAILS_TOP] = 1;
    assert(ultimate_play_as_open(PLAYER_EGGMAN_MECH, 2));
    assert(ultimate_play_as_character(PLAYER_EGGMAN_MECH, 2) == PLAYER_TAILS_MECH);
    assert(!ultimate_play_as_open(PLAYER_EGGMAN_MECH, 3));
    save_data.awards[SAVE_AWARD_EGGMAN_TOP] = 1;
    assert(ultimate_play_as_open(PLAYER_EGGMAN_MECH, 3));
    memset(save_data.awards, 0, sizeof(save_data.awards));
}

static struct player shadow_record(void)
{
    struct player record;

    memset(&record, 0, sizeof(record));
    record.slot = 0;
    record.character = PLAYER_SHADOW;
    record.upgrades = UPGRADE_BIT(UPGRADE_SHADOW_FLAMERING);
    return record;
}

static void play_as(void)
{
    struct player record = shadow_record();
    const Uint32 bounce = UPGRADE_BIT(UPGRADE_SONIC_RUBBERUNIT);

    /* nothing set: the Dreamcast's gate and upgrades */
    ultimate_play_as_clear();
    stage_id = STAGE_CITY_ESCAPE;
    assert(!ultimate_play_as_alt(0));
    assert(!ultimate_play_as_swapped());
    assert(ultimate_break_upgrades(&record) == record.upgrades);
    /* Shadow on Sonic's stage counts the bounce bracelet */
    ultimate_play_as_set(STAGE_CITY_ESCAPE, PLAYER_SONIC, PLAYER_SHADOW, FALSE);
    assert(ultimate_play_as_swapped());
    assert(!ultimate_play_as_alt(0));
    assert(ultimate_break_upgrades(&record) == (record.upgrades | bounce));
    /* only in that stage, 1P, not a demo, slot 0 */
    stage_id = STAGE_PYRAMID_CAVE;
    assert(ultimate_break_upgrades(&record) == record.upgrades);
    stage_id = STAGE_CITY_ESCAPE;
    game_state.two_players = 1;
    assert(ultimate_break_upgrades(&record) == record.upgrades);
    game_state.two_players = 0;
    game_state.demo = 1;
    assert(!ultimate_play_as_swapped());
    game_state.demo = 0;
    record.slot = 1;
    assert(ultimate_break_upgrades(&record) == record.upgrades);
    record.slot = 0;
    /* Shadow on his own stage, Sonic, Knuckles: no bit */
    ultimate_play_as_set(STAGE_RADICAL_HIGHWAY, PLAYER_SHADOW, PLAYER_SHADOW, FALSE);
    stage_id = STAGE_RADICAL_HIGHWAY;
    assert(!ultimate_play_as_swapped());
    assert(ultimate_break_upgrades(&record) == record.upgrades);
    ultimate_play_as_set(STAGE_CITY_ESCAPE, PLAYER_SONIC, PLAYER_SONIC, FALSE);
    stage_id = STAGE_CITY_ESCAPE;
    record.character = PLAYER_SONIC;
    assert(ultimate_break_upgrades(&record) == record.upgrades);
    ultimate_play_as_set(STAGE_PUMPKIN_HILL, PLAYER_ROUGE, PLAYER_KNUCKLES, FALSE);
    stage_id = STAGE_PUMPKIN_HILL;
    record.character = PLAYER_KNUCKLES;
    record.upgrades = 0;
    assert(ultimate_play_as_swapped());
    assert(ultimate_break_upgrades(&record) == 0);
    /* an other look: the makers' gate opens for slot 0 alone */
    ultimate_play_as_set(STAGE_CITY_ESCAPE, PLAYER_SONIC, PLAYER_SONIC, TRUE);
    stage_id = STAGE_CITY_ESCAPE;
    assert(ultimate_play_as_alt(0));
    assert(!ultimate_play_as_alt(1));
    assert(ultimate_play_as_swapped());
    /* the menus' entry clears it */
    ultimate_player_menu_entered();
    assert(!ultimate_play_as_alt(0));
    assert(!ultimate_play_as_swapped());
    stage_id = -1;
}

static int pick(struct player *record, Uint32 press, int action)
{
    player_pad_records[record->slot].press = press;
    return ultimate_light_dash_pick(record, action);
}

static void light_dash(void)
{
    struct player record;

    memset(&record, 0, sizeof(record));
    record.slot = 1;
    record.actions[0] = PLAYER_MODE_SONIC_LIGHT_DASH;
    record.actions[1] = PLAYER_MODE_PICK_UP;
    record.action_count = 2;
    /* off: B and X both take the chosen action */
    set(TOGGLE_LIGHT_DASH_BUTTON, 0);
    assert(pick(&record, PDD_DGT_TB, PLAYER_MODE_SONIC_LIGHT_DASH) ==
           PLAYER_MODE_SONIC_LIGHT_DASH);
    assert(pick(&record, PDD_DGT_TX, PLAYER_MODE_PICK_UP) == PLAYER_MODE_PICK_UP);
    /* on: B takes the other offer, X the dash */
    set(TOGGLE_LIGHT_DASH_BUTTON, 1);
    assert(pick(&record, PDD_DGT_TB, PLAYER_MODE_SONIC_LIGHT_DASH) ==
           PLAYER_MODE_PICK_UP);
    assert(pick(&record, PDD_DGT_TB, PLAYER_MODE_PICK_UP) == PLAYER_MODE_PICK_UP);
    assert(pick(&record, PDD_DGT_TX, PLAYER_MODE_PICK_UP) ==
           PLAYER_MODE_SONIC_LIGHT_DASH);
    assert(pick(&record, PDD_DGT_TX | PDD_DGT_TB, PLAYER_MODE_PICK_UP) ==
           PLAYER_MODE_SONIC_LIGHT_DASH);
    /* the dash alone: B takes nothing (the somersault runs), X the dash */
    record.action_count = 1;
    assert(pick(&record, PDD_DGT_TB, PLAYER_MODE_SONIC_LIGHT_DASH) == -1);
    assert(pick(&record, PDD_DGT_TX, PLAYER_MODE_SONIC_LIGHT_DASH) ==
           PLAYER_MODE_SONIC_LIGHT_DASH);
    /* no dash offered: X does the chosen action as before */
    record.actions[0] = PLAYER_MODE_PICK_UP;
    assert(pick(&record, PDD_DGT_TX, PLAYER_MODE_PICK_UP) == PLAYER_MODE_PICK_UP);
    assert(pick(&record, PDD_DGT_TB, PLAYER_MODE_PICK_UP) == PLAYER_MODE_PICK_UP);
    set(TOGGLE_LIGHT_DASH_BUTTON, 0);
}

static void mechs(void)
{
    struct character_constants before[CHARACTER_KINDS];
    const struct character_constants *row;
    int v;
    int r;

    memcpy(before, character_constants, sizeof(before));
    /* OFF writes nothing */
    set(TOGGLE_FAST_MECHS, FAST_MECHS_OFF);
    ultimate_fast_mechs_apply();
    assert(memcmp(before, character_constants, sizeof(before)) == 0);
    for (v = FAST_MECHS_GROUND; v <= FAST_MECHS_FULL; ++v) {
        set(TOGGLE_FAST_MECHS, v);
        ultimate_fast_mechs_apply();
        ultimate_fast_mechs_apply(); /* a second stage start: idempotent */
        for (r = PLAYER_TAILS_MECH; r <= PLAYER_EGGMAN_MECH; ++r) {
            row = &character_constants[r];
            assert(row->jump_hold_steps == (v == FAST_MECHS_FULL ? 60 : 16));
            assert(row->snap == 3.0F);
            assert(row->top_speed == 2.5F);
            assert(row->push_speed == 1.0F);
            assert(row->jump_speed == (v == FAST_MECHS_FULL ? 2.0F : 2.6F));
            assert(row->trot_speed == 1.0F);
            assert(row->running_speed == 2.0F);
            assert(row->sprint_speed == 2.5F);
            assert(row->crash_speed == 3.7F);
            assert(row->full_speed == 5.09F);
            assert(row->jump_lift == (v == FAST_MECHS_FULL ? 0.09F : 0.19F));
            assert(row->ground_accel == (v == FAST_MECHS_FULL ? 0.06F : 0.1F));
            assert(row->ground_drag == -0.06F);
            assert(row->brake_drag == -0.25F);
            assert(row->resist.x == -0.008F);
            assert(row->resist.y == -0.01F);
            assert(row->resist.z == before[r].resist.z);
            assert(row->still_grip == (v == FAST_MECHS_FULL ? -0.9F : -0.3375F));
            assert(row->gravity == (v == FAST_MECHS_FULL ? 0.1F : 0.2F));
            /* sizes and the rest stay the walker's */
            assert(row->radius == before[r].radius);
            assert(row->height == before[r].height);
            assert(row->speed_limit == before[r].speed_limit);
            assert(row->air_accel == before[r].air_accel);
            assert(row->air_resist == before[r].air_resist);
            assert(memcmp((const char *)row + offsetof(struct character_constants, radius),
                          (const char *)&before[r] + offsetof(struct character_constants, radius),
                          sizeof(*row) - offsetof(struct character_constants, radius)) == 0 ||
                   v == FAST_MECHS_FULL); /* FULL's gravity lies past radius */
        }
        /* Sonic's row never changes */
        assert(memcmp(&before[PLAYER_SONIC], &character_constants[PLAYER_SONIC],
                      sizeof(before[0])) == 0);
        ultimate_fast_mechs_restore();
        assert(memcmp(before, character_constants, sizeof(before)) == 0);
    }
    /* the menus' entry restores, and OFF at the next stage start does too */
    set(TOGGLE_FAST_MECHS, FAST_MECHS_GROUND);
    ultimate_fast_mechs_apply();
    ultimate_player_menu_entered();
    assert(memcmp(before, character_constants, sizeof(before)) == 0);
    ultimate_fast_mechs_apply();
    set(TOGGLE_FAST_MECHS, FAST_MECHS_OFF);
    ultimate_fast_mechs_apply();
    assert(memcmp(before, character_constants, sizeof(before)) == 0);
}

/* run sequence's table end as the game reaches it after the ending */
static void end_of(int sequence)
{
    game_flags[FLAG_SEQUENCE] = sequence;
    game_flags[FLAG_SEQUENCE_STEP] = 200; /* past every table: the end */
    game_state.mode = 0;
}

static void full_story(void)
{
    /* off: the arm does nothing and the end goes to the menus */
    ultimate_full_story_arm(SEQUENCE_HERO);
    end_of(SEQUENCE_HERO);
    assert(ultimate_full_story_next() == SEQUENCE_NONE);
    choose(TOGGLE_FULL_STORY, 1);
    /* only Hero and Dark arm */
    ultimate_full_story_arm(SEQUENCE_LAST);
    end_of(SEQUENCE_LAST);
    assert(ultimate_full_story_next() == SEQUENCE_NONE);
    /* Hero's end, Dark unseen: Dark */
    ultimate_full_story_arm(SEQUENCE_HERO);
    end_of(SEQUENCE_HERO);
    game_bits[28] = 1; /* Hero's ending seen this run */
    assert(ultimate_full_story_next() == SEQUENCE_DARK);
    /* Dark's end with both seen: Last */
    end_of(SEQUENCE_DARK);
    game_bits[131] = 1;
    assert(ultimate_full_story_next() == SEQUENCE_LAST);
    /* Last's end: the menus */
    end_of(SEQUENCE_LAST);
    assert(ultimate_full_story_next() == SEQUENCE_NONE);
    /* Dark first from a save with Hero's award: straight to Last */
    memset(game_bits, 0, sizeof(game_bits));
    save_data.awards[SAVE_AWARD_HERO_STORY] = 1;
    ultimate_full_story_arm(SEQUENCE_DARK);
    end_of(SEQUENCE_DARK);
    game_bits[131] = 1;
    assert(ultimate_full_story_next() == SEQUENCE_LAST);
    /* a run in another sequence than the armed one never chains */
    ultimate_full_story_arm(SEQUENCE_DARK);
    end_of(SEQUENCE_HERO);
    assert(ultimate_full_story_next() == SEQUENCE_NONE);
    /* disarmed (a chapter, the menus' entry) never chains */
    ultimate_full_story_arm(SEQUENCE_HERO);
    ultimate_full_story_disarm();
    end_of(SEQUENCE_HERO);
    assert(ultimate_full_story_next() == SEQUENCE_NONE);
    ultimate_full_story_arm(SEQUENCE_HERO);
    ultimate_player_menu_entered();
    assert(ultimate_full_story_next() == SEQUENCE_NONE);
    memset(game_bits, 0, sizeof(game_bits));
    memset(save_data.awards, 0, sizeof(save_data.awards));
}

/* sequence's STEP_TABLE_END, reached as after its ending */
static void table_end_of(int sequence)
{
    end_of(sequence);
    game_flags[FLAG_SEQUENCE_STEP] = sequence_step_count(sequence) - 1;
}

/* sequence.c itself: the table end chains into the next story's step */
static void sequence_chain(void)
{
    /* Hero's end, Dark unseen, Dark's progress at step 3: Dark resumes */
    save_data.progress[1] = 3;
    ultimate_full_story_arm(SEQUENCE_HERO);
    game_bits[28] = 1;
    table_end_of(SEQUENCE_HERO);
    sequence_apply_step();
    assert(game_flags[FLAG_SEQUENCE] == SEQUENCE_DARK);
    assert(game_flags[FLAG_SEQUENCE_STEP] == 3);
    assert(game_state.mode != GAME_MODE_TO_MENU);
    /* Dark's end with both seen, Last's progress past its table: step 0 */
    save_data.progress[2] = 200;
    game_bits[131] = 1;
    table_end_of(SEQUENCE_DARK);
    sequence_apply_step();
    assert(game_flags[FLAG_SEQUENCE] == SEQUENCE_LAST);
    assert(game_flags[FLAG_SEQUENCE_STEP] == 0);
    assert(game_state.mode == GAME_MODE_EVENT || game_state.mode == GAME_MODE_STAGE);
    /* Last's end: the menus */
    table_end_of(SEQUENCE_LAST);
    sequence_apply_step();
    assert(game_state.mode == GAME_MODE_TO_MENU);
    /* unarmed: the Dreamcast's end */
    table_end_of(SEQUENCE_HERO);
    sequence_apply_step();
    assert(game_state.mode == GAME_MODE_TO_MENU);
    assert(game_flags[FLAG_SEQUENCE] == SEQUENCE_HERO);
}

int main(void)
{
    picker();
    play_as();
    light_dash();
    mechs();
    full_story();
    sequence_chain();
    return 0;
}
