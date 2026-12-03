/* The player toggles' resident helpers (HANDOFF_toggles_player.md). They
 * read effective values (latched at stage and menu entry); the stage map's
 * picker reads the live choice, as TOGGLE_ALL_STAGES does. */
#include <string.h>
#include <ninja.h>
#include <shinobi.h>
#include "engine/dc/ultimate/toggles.h"
#include "engine/dc/ultimate/player_toggles.h"
#include "player/player.h"
#include "save/save.h"
#include "stage/stage.h"
#include "system/flags.h"
#include "system/game_state.h"
#include "system/pad.h"
#include "system/sequence.h"

/* ---- character select ---- */

/* the types' lists: two bases, then their other looks in the same order */
static const Sint8 speed_list[2] = {PLAYER_SONIC, PLAYER_SHADOW};
static const Sint8 hunt_list[2] = {PLAYER_KNUCKLES, PLAYER_ROUGE};
static const Sint8 mech_list[2] = {PLAYER_TAILS_MECH, PLAYER_EGGMAN_MECH};

static const Sint8 *type_list(int owner)
{
    switch (owner) {
    case PLAYER_SONIC:
    case PLAYER_SHADOW:
        return speed_list;
    case PLAYER_KNUCKLES:
    case PLAYER_ROUGE:
        return hunt_list;
    case PLAYER_TAILS_MECH:
    case PLAYER_EGGMAN_MECH:
        return mech_list;
    }
    return NULL;
}

/* the save_data.awards byte that opens base's other look, as the versus
 * select's looks do (versus_select_find_looks) */
static int alt_award(int base)
{
    switch (base) {
    case PLAYER_SONIC:
        return SAVE_AWARD_SONIC_TOP;
    case PLAYER_SHADOW:
        return SAVE_AWARD_SHADOW_TOP;
    case PLAYER_KNUCKLES:
        return SAVE_AWARD_KNUCKLES_TOP;
    case PLAYER_ROUGE:
        return SAVE_AWARD_ROUGE_TOP;
    case PLAYER_TAILS_MECH:
        return SAVE_AWARD_TAILS_TOP;
    default:
        return SAVE_AWARD_EGGMAN_TOP;
    }
}

Bool ultimate_play_as_stage(int stage, int owner)
{
    return type_list(owner) != NULL && stage >= 0 && stage < STAGE_STG_END &&
           stage != STAGE_GREEN_HILL && !STAGE_RELAY(stage);
}

int ultimate_play_as_first(int owner)
{
    const Sint8 *list = type_list(owner);

    return list != NULL && list[1] == owner ? 1 : 0;
}

int ultimate_play_as_character(int owner, int index)
{
    const Sint8 *list = type_list(owner);

    return list != NULL ? list[index & 1] : owner;
}

Bool ultimate_play_as_is_alt(int owner, int index)
{
    return type_list(owner) != NULL && index >= 2;
}

Bool ultimate_play_as_open(int owner, int index)
{
    if (type_list(owner) == NULL || index < 0 || index >= PLAY_AS_CHOICES) {
        return FALSE;
    }
    if (index < 2) {
        return TRUE;
    }
    if (game_state.theme == THEME_COSTUME_X ||
        game_state.theme == THEME_COSTUME_H) {
        return FALSE;
    }
    return save_data
               .awards[alt_award(ultimate_play_as_character(owner, index))] !=
           0;
}

int ultimate_play_as_next(int owner, int index)
{
    int i;
    int next;

    for (i = 1; i < PLAY_AS_CHOICES; ++i) {
        next = (index + i) % PLAY_AS_CHOICES;
        if (ultimate_play_as_open(owner, next)) {
            return next;
        }
    }
    return index;
}

/* the stage the map started, its cell's character, and slot 0's choice.
 * play_owner < 0 while nothing is set */
static int play_stage = -1;
static int play_owner = -1;
static int play_character;
static Bool play_alt;

void ultimate_play_as_set(int stage, int owner, int character, Bool alt)
{
    play_stage = stage;
    play_owner = owner;
    play_character = character;
    play_alt = alt;
}

void ultimate_play_as_clear(void)
{
    play_stage = -1;
    play_owner = -1;
    play_character = 0;
    play_alt = FALSE;
}

/* TRUE while slot 0 of a 1P stage the map set plays */
static Bool play_as_live(void)
{
    return play_owner >= 0 && game_state.two_players == 0 &&
           game_state.demo == 0 && stage_current_id() == play_stage;
}

Bool ultimate_play_as_alt(int slot)
{
    return slot == 0 && play_alt && play_as_live();
}

Bool ultimate_play_as_swapped(void)
{
    return play_as_live() && (play_character != play_owner || play_alt);
}

Uint32 ultimate_break_upgrades(const struct player *record)
{
    if (record->slot == 0 && record->character == PLAYER_SHADOW &&
        play_owner == PLAYER_SONIC && ultimate_play_as_swapped()) {
        return record->upgrades | UPGRADE_BIT(UPGRADE_SONIC_RUBBERUNIT);
    }
    return record->upgrades;
}

/* ---- light dash button ---- */

int ultimate_light_dash_pick(const struct player *record, int action)
{
    Uint32 press;
    int dash = -1;
    int other = -1;
    int i;

    if (!ultimate_toggle_on(TOGGLE_LIGHT_DASH_BUTTON)) {
        return action;
    }
    press = player_pad_records[record->slot].press;
    for (i = 0; i < record->action_count; ++i) {
        if (record->actions[i] == PLAYER_MODE_SONIC_LIGHT_DASH) {
            if (dash < 0) {
                dash = i;
            }
        } else if (other < 0) {
            other = i;
        }
    }
    if (press & PDD_DGT_TX) {
        /* X dashes where a dash is offered, else does the chosen action */
        return dash >= 0 ? PLAYER_MODE_SONIC_LIGHT_DASH : action;
    }
    if (action == PLAYER_MODE_SONIC_LIGHT_DASH) {
        /* B never dashes: it takes the other offer, or none (then the
         * step's own B moves, the somersault or the bounce, run) */
        return other >= 0 ? record->actions[other] : -1;
    }
    return action;
}

/* ---- faster mechs: SA1 E-102 Gamma's movement ---- */

static struct character_constants saved_mechs[2];
static Bool mechs_patched;

static void patch_mech(struct character_constants *row, int value)
{
    /* size fields (radius, height and the eye and centre heights) stay the
     * walker's always: collision and camera are built for its body */
    row->top_speed = 2.5F;
    row->trot_speed = 1.0F;
    row->running_speed = 2.0F;
    row->sprint_speed = 2.5F;
    row->crash_speed = 3.7F;
    row->full_speed = 5.09F;
    row->ground_drag = -0.06F;
    row->brake_drag = -0.25F;
    row->resist.x = -0.008F;
    row->resist.y = -0.01F;
    if (value == FAST_MECHS_FULL) {
        row->jump_hold_steps = 60;
        row->jump_speed = 2.0F;
        row->jump_lift = 0.09F;
        row->ground_accel = 0.06F;
        row->still_grip = -0.9F;
        row->gravity = 0.1F;
    }
}

void ultimate_fast_mechs_restore(void)
{
    if (mechs_patched) {
        memcpy(&character_constants[PLAYER_TAILS_MECH], saved_mechs,
               sizeof(saved_mechs));
        mechs_patched = FALSE;
    }
}

void ultimate_fast_mechs_apply(void)
{
    Sint32 value = ultimate_toggle_value(TOGGLE_FAST_MECHS);

    ultimate_fast_mechs_restore();
    if (value != FAST_MECHS_GROUND && value != FAST_MECHS_FULL) {
        return;
    }
    /* rows PLAYER_TAILS_MECH and PLAYER_EGGMAN_MECH lie side by side */
    memcpy(saved_mechs, &character_constants[PLAYER_TAILS_MECH],
           sizeof(saved_mechs));
    mechs_patched = TRUE;
    patch_mech(&character_constants[PLAYER_TAILS_MECH], value);
    patch_mech(&character_constants[PLAYER_EGGMAN_MECH], value);
}

/* ---- Full Story ---- */

#define HERO_STORY_BIT 28 /* save.c's */
#define DARK_STORY_BIT 131

/* the sequence the armed run is in, or SEQUENCE_NONE */
static int full_story = SEQUENCE_NONE;

void ultimate_full_story_arm(int sequence)
{
    if (ultimate_toggle_live(TOGGLE_FULL_STORY) &&
        (sequence == SEQUENCE_HERO || sequence == SEQUENCE_DARK)) {
        full_story = sequence;
    } else {
        full_story = SEQUENCE_NONE;
    }
}

void ultimate_full_story_disarm(void)
{
    full_story = SEQUENCE_NONE;
}

static Bool story_done(int sequence)
{
    if (sequence == SEQUENCE_HERO) {
        return save_data.awards[SAVE_AWARD_HERO_STORY] ||
               game_bits[HERO_STORY_BIT];
    }
    return save_data.awards[SAVE_AWARD_DARK_STORY] || game_bits[DARK_STORY_BIT];
}

int ultimate_full_story_next(void)
{
    int current = game_flags[FLAG_SEQUENCE];
    int other;
    int next = SEQUENCE_NONE;

    if (full_story == SEQUENCE_NONE || current != full_story ||
        (current != SEQUENCE_HERO && current != SEQUENCE_DARK)) {
        full_story = SEQUENCE_NONE;
        return SEQUENCE_NONE;
    }
    other = current == SEQUENCE_HERO ? SEQUENCE_DARK : SEQUENCE_HERO;
    if (!story_done(other)) {
        next = other;
    } else if (story_done(current)) {
        next = SEQUENCE_LAST;
    }
    /* the Last story ends the run: nothing chains past it */
    full_story = next == SEQUENCE_LAST ? SEQUENCE_NONE : next;
    return next;
}

void ultimate_player_menu_entered(void)
{
    ultimate_play_as_clear();
    ultimate_full_story_disarm();
    ultimate_fast_mechs_restore();
}
