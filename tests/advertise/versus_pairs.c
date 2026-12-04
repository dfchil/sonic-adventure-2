/* SELECTED_GAME_PAIR for the random game and the stages game, which have no
 * pair: the image reads the work's bytes past pairs, and the looks open to
 * the characters those bytes name. without arena data the menu goes back to
 * the new menu as it opens */
#include <assert.h>
#include <string.h>

#include "modules/advertise/versus_select.c"

struct game_state game_state;
struct save_data save_data;
Uint8 game_flags[GAME_FLAGS];
struct menu_control menu_control;
struct menu_works menu_works;
Uint32 pad_press_repeat[PAD_PORTS];
Uint32 pad_choose_buttons = PDD_DGT_TA;
Uint32 pad_cancel_buttons = PDD_DGT_TB;
int menu_resume_target;

static int reopened;

Bool pad_player_is_connected(int player)
{
    (void)player;
    return TRUE;
}
Sint8 sound_play(int id, const void *key, Sint8 priority, Sint16 volume)
{
    (void)id;
    (void)key;
    (void)priority;
    (void)volume;
    return 0;
}
void voice_set_play(int set)
{
    (void)set;
}
void menu_textures_select(Int group)
{
    assert(group == MENU_TEXTURES_VERSUS_SELECT);
}
void music_play_name(const char *name)
{
    assert(name != NULL);
}
void new_menu_screen_start(void)
{
}
void new_menu_screen_reopen(int group)
{
    assert(group == NEW_MENU_REOPEN_VERSUS);
    reopened++;
}
/* the runs below choose no game */
void menu_snapshot_save(void)
{
    assert(0);
}
void title_screen_hide(void)
{
    assert(0);
}
void sequence_start(int sequence)
{
    (void)sequence;
    assert(0);
}
void stage_set_current(int stage)
{
    (void)stage;
    assert(0);
}
void stage_set_character(int slot, int character)
{
    (void)slot;
    (void)character;
    assert(0);
}

/* step the menu from its start, with no press, until it leaves for the new
 * menu or steps runs out. it returns the steps it took, or steps */
static int run_menu(int steps)
{
    int step;

    memset(&versus_select_work, 0, sizeof(versus_select_work));
    menu_works.work_04 = &versus_select_work;
    menu_control.mode = MENU_MODE_VERSUS_SELECT;
    reopened = 0;
    versus_select_start();
    for (step = 0; step < steps; step++) {
        assert(!versus_select_step());
        if (menu_control.mode != MENU_MODE_VERSUS_SELECT) {
            assert(menu_control.mode == MENU_MODE_NEW_MENU && reopened == 1);
            assert(!versus_select_work.shown);
            return step;
        }
    }
    return steps;
}

/* the stub's arenas, all stage 0, close the menu. a first arena of
 * another stage opens it to the teams */
static void arena_exit(void)
{
    assert(random_games[0].stage == STAGE_BASIC_TEST &&
           stage_games[0].stage == STAGE_BASIC_TEST);
    assert(run_menu(8) < 8);
    random_games[0].stage = stage_games[0].stage = STAGE_BASIC_TEST + 1;
    assert(run_menu(8) == 8 && !reopened);
    assert(menu_control.step != STEP_CLOSING && versus_select_work.shown);
    random_games[0].stage = stage_games[0].stage = STAGE_BASIC_TEST;
}

int main(void)
{
    struct versus_select_work *work = &versus_select_work;
    const Sint8 *pair;

    arena_exit();

    work->games_help_shown = TRUE;
    work->wins[0] = PLAYER_SONIC;
    work->wins[1] = 2;
    work->unk_56[0] = 3;
    for (work->game = 0; work->game < VERSUS_SELECT_PAIRS; work->game++) {
        assert(SELECTED_GAME_PAIR(work) == work->pairs[work->game]);
    }
    work->game = VERSUS_SELECT_RANDOM_GAME;
    pair = SELECTED_GAME_PAIR(work);
    assert(pair[0] == work->games_help_shown && pair[1] == work->wins[0]);
    work->game = VERSUS_SELECT_STAGES_GAME;
    pair = SELECTED_GAME_PAIR(work);
    assert(pair[0] == work->wins[1] && pair[1] == work->unk_56[0]);

    /* the random game's first team takes Shadow's looks, by
     * games_help_shown, and its second Sonic's, by wins[0] */
    save_data.awards[SAVE_AWARD_SHADOW_TOP] = 1;
    work->game = VERSUS_SELECT_RANDOM_GAME;
    versus_select_find_looks(SELECTED_GAME_PAIR(work));
    assert(work->looks_open[0] == VERSUS_SELECT_LOOK_OPEN_ALT);
    assert(work->looks_open[1] == 0);
    return 0;
}
