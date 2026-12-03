/* The simple toggles' resident helpers (HANDOFF_toggles_simple.md). They
 * read effective values (latched at stage and menu entry). */
#include <string.h>
#include <ninja.h>
#include <shinobi.h>
#include "engine/dc/ultimate/toggles.h"
#include "engine/dc/ultimate/toggles_simple.h"
#include "engine/dc/online/online.h"
#include "player/player.h"
#include "save/save.h"
#include "stage/stage.h"
#include "system/flags.h"
#include "system/game_state.h"
#include "system/loader.h"
#include "system/pad.h"
#include "system/sequence.h"

#define STORY_TOTAL 0x90 /* Uint32 hundredths in the toggles block */
#define HUNDREDTHS_PER_FRAME 1.6659999F /* hud.c's */

Uint32 ultimate_character_upgrades(int character)
{
    switch (character) {
    case PLAYER_SONIC:
        return UPGRADE_BIT(UPGRADE_SONIC_SHOES) |
               UPGRADE_BIT(UPGRADE_SONIC_SPARKLE) |
               UPGRADE_BIT(UPGRADE_SONIC_MAGICWRIST) |
               UPGRADE_BIT(UPGRADE_SONIC_FLAMERING) |
               UPGRADE_BIT(UPGRADE_SONIC_RUBBERUNIT) |
               UPGRADE_BIT(UPGRADE_SONIC_MELODY);
    case PLAYER_SHADOW:
        return UPGRADE_BIT(UPGRADE_SHADOW_SHOES) |
               UPGRADE_BIT(UPGRADE_SHADOW_SPARKLE) |
               UPGRADE_BIT(UPGRADE_SHADOW_FLAMERING) |
               UPGRADE_BIT(UPGRADE_SHADOW_MELODY);
    case PLAYER_TAILS_MECH:
        return UPGRADE_BIT(UPGRADE_TWALKER_BOOSTER) |
               UPGRADE_BIT(UPGRADE_TWALKER_HYPERCANNON) |
               UPGRADE_BIT(UPGRADE_TWALKER_LAZERBALSTER) |
               UPGRADE_BIT(UPGRADE_TWALKER_MELODY);
    case PLAYER_EGGMAN_MECH:
        return UPGRADE_BIT(UPGRADE_EWALKER_JETENGINE) |
               UPGRADE_BIT(UPGRADE_EWALKER_BAZOOKA) |
               UPGRADE_BIT(UPGRADE_EWALKER_POWERGUN) |
               UPGRADE_BIT(UPGRADE_EWALKER_EXTRASHIELD) |
               UPGRADE_BIT(UPGRADE_EWALKER_MELODY);
    case PLAYER_KNUCKLES:
        return UPGRADE_BIT(UPGRADE_KNUCKLES_CLAWS) |
               UPGRADE_BIT(UPGRADE_KNUCKLES_SUNGLASS) |
               UPGRADE_BIT(UPGRADE_KNUCKLES_GROVES) |
               UPGRADE_BIT(UPGRADE_KNUCKLES_AIR) |
               UPGRADE_BIT(UPGRADE_KNUCKLES_MELODY);
    case PLAYER_ROUGE:
        return UPGRADE_BIT(UPGRADE_ROUGE_NAILS) |
               UPGRADE_BIT(UPGRADE_ROUGE_SCOPE) |
               UPGRADE_BIT(UPGRADE_ROUGE_BOOTS) |
               UPGRADE_BIT(UPGRADE_ROUGE_MELODY);
    }
    return 0;
}

Uint32 ultimate_upgrades_given(int character)
{
    if (ultimate_toggle_value(TOGGLE_ALL_UPGRADES) != 1 ||
        game_state.two_players != 0 || game_state.demo != 0) {
        return 0;
    }
    return ultimate_character_upgrades(character);
}

Sint16 ultimate_lives_change(Sint16 count)
{
    return count < 0 && ultimate_toggle_value(TOGGLE_LIVES) != 0 ? 0 : count;
}

Bool ultimate_lives_hidden(void)
{
    return ultimate_toggle_value(TOGGLE_LIVES) == 2;
}

/* a story, or a boss course */
Bool ultimate_story_run(void)
{
    switch (game_flags[FLAG_SEQUENCE]) {
    case SEQUENCE_HERO:
    case SEQUENCE_DARK:
    case SEQUENCE_LAST:
    case SEQUENCE_HERO_BOSSES:
    case SEQUENCE_DARK_BOSSES:
    case SEQUENCE_ALL_BOSSES:
        return TRUE;
    }
    return FALSE;
}

static Uint32 total_get(void)
{
    Uint32 total;
    memcpy(&total, ULT_BLOCK + STORY_TOTAL, sizeof(total));
    return total;
}

static void total_set(Uint32 total)
{
    memcpy(ULT_BLOCK + STORY_TOTAL, &total, sizeof(total));
}

static Uint32 hundredths(int minute, int second, int frame)
{
    return (Uint32)((minute * 60 + second) * 100) +
           (Uint32)njRoundUp(frame * HUNDREDTHS_PER_FRAME);
}

/* this stage's play: the clock less what a relay's earlier stages kept */
static Uint32 stage_play(void)
{
    Uint32 now =
        hundredths(game_state.minute, game_state.second, game_state.frame);
    Uint32 kept = hundredths(game_state.kept_minute, game_state.kept_second,
                             game_state.kept_frame);
    return now > kept ? now - kept : 0;
}

void ultimate_story_total_reset(void)
{
    total_set(0);
}

/* counted whether or not the toggle shows it, so turning it on mid-story
 * shows the story's real total */
void ultimate_story_clock_add(void)
{
    Uint32 total;
    if (game_state.two_players != 0 || game_state.demo != 0 ||
        !ultimate_story_run()) {
        return;
    }
    total = total_get() + stage_play();
    total_set(total < total_get() ? 0xffffffff : total);
}

Bool ultimate_story_total(Uint32 *out)
{
    Uint32 total;
    if (ultimate_toggle_value(TOGGLE_STORY_TIMER) != 1 ||
        game_state.two_players != 0 || game_state.demo != 0 ||
        !ultimate_story_run()) {
        return FALSE;
    }
    total = total_get() + stage_play();
    *out = total < total_get() ? 0xffffffff : total;
    return TRUE;
}

Bool ultimate_quick_restart(int player)
{
    const Uint32 both = PDD_DGT_TL | PDD_DGT_TR;
    if (ultimate_toggle_value(TOGGLE_QUICK_RESTART) != 1 ||
        game_state.two_players != 0 || game_state.demo != 0 || player < 0 ||
        player >= PAD_PORTS || stage_current_id() == STAGE_CHAO ||
        online_room_game()) {
        return FALSE;
    }
    /* the pause's own test for its PAUSE_RESTART row (stage.c) */
    if (game_state.lives[0] <= 0) {
        return FALSE;
    }
    return (pad_held[player] & both) == both;
}

static Bool battle_files(int character)
{
    switch (character) {
    case PLAYER_SONIC:
        return loader_file_size("BT_SONIC1MDL.PRS") > 0;
    case PLAYER_SHADOW:
        return loader_file_size("BT_SHADOW1MDL.PRS") > 0;
    case PLAYER_EGGMAN_MECH:
        return loader_file_size("BT_EWALK2MDL.PRS") > 0;
    }
    return FALSE;
}

static int ranked_group(int character)
{
    switch (character) {
    case PLAYER_SONIC:
        return GROUP_SONIC;
    case PLAYER_SHADOW:
        return GROUP_SHADOW;
    case PLAYER_TAILS_MECH:
        return GROUP_TAILS;
    case PLAYER_EGGMAN_MECH:
        return GROUP_EGGMAN;
    case PLAYER_KNUCKLES:
        return GROUP_KNUCKLES;
    case PLAYER_ROUGE:
        return GROUP_ROUGE;
    }
    return 0;
}

/* in 2P the versus select owns costume[] */
void ultimate_costume_latch(void)
{
    int value, character, group;
    if (game_state.two_players != 0) {
        return;
    }
    game_state.costume[0] = COSTUME_NONE;
    game_state.costume[1] = COSTUME_NONE;
    value = ultimate_toggle_value(TOGGLE_COSTUME);
    if (value == 0 || game_state.demo != 0) {
        return;
    }
    character = stage_character(0);
    group = ranked_group(character);
    if (group == 0 || !game_flags[FLAG_RANKED(group)]) {
        return;
    }
    game_state.costume[0] =
        value == 2 && battle_files(character) ? COSTUME_BATTLE : COSTUME_PSO;
}
