/* The simple toggles' resident helpers (engine/dc/ultimate/toggles_simple.c):
 * upgrade masks, lives, the story total, quick restart's test and the 1P
 * costume latch. */
#include <assert.h>
#include <math.h>
#include <string.h>
#include <ninja.h>
#include <shinobi.h>
#include "engine/dc/ultimate/toggles.h"
#include "engine/dc/ultimate/toggles_simple.h"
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
Uint32 pad_held[PAD_PORTS];
static int stage_id, character, in_room;
static Bool battle_disc;
int online_lobby_state(void) { return 0; }
int online_room_number(void) { return 0; }
Bool online_hosting(void) { return FALSE; }
Bool online_room_game(void) { return in_room; }
int stage_current_id(void) { return stage_id; }
int stage_character(int slot) { return slot == 0 ? character : PLAYER_SONIC; }
Sint32 loader_file_size(const char *name)
{
    return battle_disc && strncmp(name, "BT_", 3) == 0 ? 1234 : -1;
}
Float njRoundUp(Float n) { return ceilf(n); }

static void set(enum ultimate_toggle t, int value)
{
    ULT_BLOCK[ULT_EFFECTIVE + t] = value;
}

static void clock_set(int minute, int second, int frame)
{
    game_state.minute = minute;
    game_state.second = second;
    game_state.frame = frame;
}

static void upgrades(void)
{
    static const Uint32 masks[][2] = {
        {PLAYER_SONIC, 0x0000003f}, {PLAYER_SHADOW, 0x000f0000},
        {PLAYER_TAILS_MECH, 0x000003c0}, {PLAYER_EGGMAN_MECH, 0x01f00000},
        {PLAYER_KNUCKLES, 0x00007c00}, {PLAYER_ROUGE, 0x1e000000},
    };
    Uint32 all = 0;
    unsigned i;
    for (i = 0; i < sizeof(masks) / sizeof(masks[0]); ++i) {
        Uint32 m = ultimate_character_upgrades(masks[i][0]);
        assert(m == masks[i][1]);
        assert((all & m) == 0);
        all |= m;
    }
    /* every stand's upgrade, never UNK_15 or UNK_29 */
    assert(all == ((1u << 29) - 1 & ~UPGRADE_BIT(UPGRADE_UNK_15)));
    assert(ultimate_character_upgrades(PLAYER_TAILS) == 0);
    assert(ultimate_character_upgrades(PLAYER_EGGMAN) == 0);
    set(TOGGLE_ALL_UPGRADES, 0);
    assert(ultimate_upgrades_given(PLAYER_SONIC) == 0);
    set(TOGGLE_ALL_UPGRADES, 1);
    assert(ultimate_upgrades_given(PLAYER_SONIC) == 0x3f);
    game_state.two_players = 1;
    assert(ultimate_upgrades_given(PLAYER_SONIC) == 0);
    game_state.two_players = 0;
    game_state.demo = 1;
    assert(ultimate_upgrades_given(PLAYER_SONIC) == 0);
    game_state.demo = 0;
    set(TOGGLE_ALL_UPGRADES, 0);
}

static void lives(void)
{
    set(TOGGLE_LIVES, 0);
    assert(ultimate_lives_change(-1) == -1 && ultimate_lives_change(2) == 2);
    assert(!ultimate_lives_hidden());
    set(TOGGLE_LIVES, 1);
    assert(ultimate_lives_change(-1) == 0 && ultimate_lives_change(1) == 1);
    assert(!ultimate_lives_hidden());
    set(TOGGLE_LIVES, 2);
    assert(ultimate_lives_change(-3) == 0 && ultimate_lives_change(5) == 5);
    assert(ultimate_lives_hidden());
    set(TOGGLE_LIVES, 0);
}

static void story_timer(void)
{
    Uint32 total;
    int s;
    for (s = 0; s < 16; ++s) {
        game_flags[FLAG_SEQUENCE] = s;
        assert(ultimate_story_run() ==
               (s == SEQUENCE_HERO || s == SEQUENCE_DARK || s == SEQUENCE_LAST ||
                s == SEQUENCE_HERO_BOSSES || s == SEQUENCE_DARK_BOSSES ||
                s == SEQUENCE_ALL_BOSSES));
    }
    game_flags[FLAG_SEQUENCE] = SEQUENCE_HERO;
    ultimate_story_total_reset();
    set(TOGGLE_STORY_TIMER, 0);
    clock_set(1, 2, 30); /* 1:02 and 30 frames: 6200 + 50 */
    assert(!ultimate_story_total(&total));
    ultimate_story_clock_add(); /* counted while hidden too */
    set(TOGGLE_STORY_TIMER, 1);
    clock_set(0, 0, 0);
    assert(ultimate_story_total(&total) && total == 6250);
    clock_set(2, 0, 0); /* a relay's next stage: from the kept clock on */
    game_state.kept_minute = 1;
    assert(ultimate_story_total(&total) && total == 6250 + 6000);
    ultimate_story_clock_add();
    game_state.kept_minute = 0;
    clock_set(0, 10, 1);
    assert(ultimate_story_total(&total) && total == 12250 + 1000 + 2);
    game_state.two_players = 1; /* 2P: neither shown nor added */
    assert(!ultimate_story_total(&total));
    ultimate_story_clock_add();
    game_state.two_players = 0;
    game_flags[FLAG_SEQUENCE] = SEQUENCE_CITY_ESCAPE; /* outside a run */
    assert(!ultimate_story_total(&total));
    ultimate_story_clock_add();
    game_flags[FLAG_SEQUENCE] = SEQUENCE_ALL_BOSSES;
    clock_set(0, 0, 0);
    assert(ultimate_story_total(&total) && total == 12250);
    memcpy(&total, ULT_BLOCK + 0x90, 4); /* saved with the main save */
    assert(total == 12250);
    ultimate_story_total_reset();
    assert(ultimate_story_total(&total) && total == 0);
    set(TOGGLE_STORY_TIMER, 0);
    game_flags[FLAG_SEQUENCE] = 0;
}

static void quick_restart(void)
{
    stage_id = 13;
    game_state.lives[0] = 3;
    pad_held[0] = PDD_DGT_TL | PDD_DGT_TR;
    assert(!ultimate_quick_restart(0));
    set(TOGGLE_QUICK_RESTART, 1);
    assert(ultimate_quick_restart(0));
    pad_held[0] = PDD_DGT_TL;
    assert(!ultimate_quick_restart(0));
    pad_held[0] = PDD_DGT_TL | PDD_DGT_TR | PDD_DGT_ST;
    assert(ultimate_quick_restart(0));
    game_state.lives[0] = 0; /* the pause would offer no restart */
    assert(!ultimate_quick_restart(0));
    game_state.lives[0] = 3;
    stage_id = STAGE_CHAO;
    assert(!ultimate_quick_restart(0));
    stage_id = 13;
    in_room = 1;
    assert(!ultimate_quick_restart(0));
    in_room = 0;
    game_state.two_players = 1;
    assert(!ultimate_quick_restart(0));
    game_state.two_players = 0;
    assert(!ultimate_quick_restart(-1) && !ultimate_quick_restart(PAD_PORTS));
    set(TOGGLE_QUICK_RESTART, 0);
}

static void costume(void)
{
    game_state.costume[0] = game_state.costume[1] = COSTUME_H;
    game_state.two_players = 1; /* the versus select's */
    set(TOGGLE_COSTUME, 1);
    ultimate_costume_latch();
    assert(game_state.costume[0] == COSTUME_H && game_state.costume[1] == COSTUME_H);
    game_state.two_players = 0;
    set(TOGGLE_COSTUME, 0);
    ultimate_costume_latch();
    assert(game_state.costume[0] == 0 && game_state.costume[1] == 0);
    character = PLAYER_SONIC;
    set(TOGGLE_COSTUME, 1);
    ultimate_costume_latch(); /* not ranked */
    assert(game_state.costume[0] == 0);
    game_flags[FLAG_RANKED(GROUP_SONIC)] = 1;
    ultimate_costume_latch();
    assert(game_state.costume[0] == COSTUME_PSO && game_state.costume[1] == 0);
    set(TOGGLE_COSTUME, 2);
    ultimate_costume_latch(); /* no Battle files: PSO */
    assert(game_state.costume[0] == COSTUME_PSO);
    battle_disc = TRUE;
    ultimate_costume_latch();
    assert(game_state.costume[0] == COSTUME_BATTLE);
    character = PLAYER_KNUCKLES; /* no Battle costume: PSO, by its group */
    ultimate_costume_latch();
    assert(game_state.costume[0] == 0);
    game_flags[FLAG_RANKED(GROUP_KNUCKLES)] = 1;
    ultimate_costume_latch();
    assert(game_state.costume[0] == COSTUME_PSO);
    character = PLAYER_EGGMAN_MECH;
    game_flags[FLAG_RANKED(GROUP_EGGMAN)] = 1;
    ultimate_costume_latch();
    assert(game_state.costume[0] == COSTUME_BATTLE);
    character = PLAYER_TAILS; /* a walking Tails has no costume */
    ultimate_costume_latch();
    assert(game_state.costume[0] == 0);
    game_state.demo = 1;
    character = PLAYER_SONIC;
    ultimate_costume_latch();
    assert(game_state.costume[0] == 0);
    game_state.demo = 0;
    set(TOGGLE_COSTUME, 0);
}

int main(void)
{
    upgrades();
    lives();
    story_timer();
    quick_restart();
    costume();
    return 0;
}
