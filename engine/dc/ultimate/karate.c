/* Battle's Chao Karate (ULTIMATE.md, step 8): the Stadium's CHAO KARATE
 * opens the race entrance's area as Battle's Karate stage
 * (BT_KARATE_LAND.PRS, ChaoStgKarate's lbl_71_data_67D34, on its own
 * textures, under fn_71_30C's light and back color). this first part runs
 * Battle's 1P Tournament at Beginner: the player's Chao against Battle's
 * five rivals in turn (karate_fight.h), 90 seconds a match, a loss ending
 * it; then back to the Neutral Garden. still to come (ULTIMATE.md): the
 * mode and level menus and the Chao picker, Battle's HUD art, the results
 * and the prizes, 2P and online */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "advertise/menus.h"
#include "camera/camera.h"
#include "camera/stack.h"
#include "chao/garden.h"
#include "chao/life.h"
#include "chao/residents.h"
#include "chao/work.h"
#include "collision/world.h"
#include "draw/light.h"
#include "engine/dc/ultimate/battle_save.h"
#include "save/save.h"
#include "shared/emblem.h"
#include "engine/dc/ultimate/emblems.h"
#include "engine/dc/ultimate/karate.h"
#include "engine/dc/ultimate/karate_fight.h"
#include "engine/dc/ultimate/karate_menu.h"
#include "engine/dc/ultimate/land_blob.h"
#include "player/player.h"
#include "sound/adx.h"
#include "sound/sound.h"
#include "system/pad.h"
#include "system/task.h"

/* fn_71_5020's places: the player's Chao on the left facing right */
static const NJS_POINT3 corners[2] = {{-5.0F, 8.0F, 19.0F},
                                      {5.0F, 8.0F, 19.0F}};

/* STAGE_SPAWN: the round's fighters are made a frame after the last ones
 * are killed (task_kill ends them at the frame's end), so no more than two
 * Chao bodies are ever held: four at once failed to build */
enum karate_stage {
    STAGE_MENU,
    STAGE_SPAWN,
    STAGE_INTRO,
    STAGE_FIGHT,
    STAGE_RESULT,
    STAGE_EMBLEM,
    STAGE_LEAVE
};
/* the intro: the round's caption, then FIGHT; the result: TIME OUT or
 * MATCH OVER, then WIN, LOSE or DRAW */
#define ROUND_FRAMES 90
#define FIGHT_FRAMES 60
#define OVER_FRAMES 90

static Bool wanted;
static struct land_table *land;
static struct karate_match match;
static struct karate_hud hud;
static struct chao_save rival;
static struct chao_save *player_record, *second_record;
static struct chao_save *preview_record;
static int mode;
static struct task *fighters[2];
static int stage, round, timer, level;
static Bool new_emblem;
static Bool camera_pending;
static struct camera_slot *camera_slot;

void karate_request(void)
{
    wanted = TRUE;
}

Bool karate_wanted(void)
{
    Bool was = wanted;

    wanted = FALSE;
    return was;
}

static void karate_camera(struct camera_stack *stack, struct camera_slot *slot)
{
    struct camera_state *camera = &camera_state;

    (void)stack;
    (void)slot;
    if (camera_pending) {
        camera->type = CAMERA_POS_ANG_DIST;
        camera->unk_04 = 0;
        camera->trigger_push = 0;
        camera->pos.x = 0.0F;
        camera->pos.y = 13.0F;
        camera->pos.z = 40.0F;
        camera->ang.x = -0x500;
        camera->ang.y = 0;
        camera->ang.z = 0;
    }
    camera_pending = FALSE;
}

static void remove_fighters(void)
{
    int i;

    for (i = 0; i < 2; i++) {
        if (fighters[i] != NULL) {
            task_kill(fighters[i]);
            fighters[i] = NULL;
        }
    }
}

/* where a round's fighters fail to spawn: to the menus from the menus, else
 * out of Karate */
static Bool spawn_fail_leaves;

static void start_round(Bool fail_leaves)
{
    remove_fighters();
    spawn_fail_leaves = fail_leaves;
    stage = STAGE_SPAWN;
}

static Bool spawn_round(void)
{
    NJS_POINT3 at;

    at = corners[0];
    fighters[0] = garden_spawn_chao(player_record, &at, 0);
    at = corners[1];
    if (mode == KARATE_MODE_INTERLEAGUE) {
        fighters[1] = garden_spawn_chao(second_record, &at, 0x8000);
    } else {
        karate_rival_record(level, round, &rival, player_record, NULL);
        fighters[1] = garden_spawn_chao(&rival, &at, 0x8000);
    }
    if (fighters[0] == NULL || fighters[1] == NULL) {
        return FALSE;
    }
    karate_match_start(&match);
    karate_fighter_start(&match.fighter[0], fighters[0], 0, &corners[0]);
    karate_fighter_start(&match.fighter[1], fighters[1], 1, &corners[1]);
    match.fighter[0].cheered_by_pad = TRUE;
    match.fighter[0].pad = 0;
    /* Interleague: the second player cheers theirs */
    if (mode == KARATE_MODE_INTERLEAGUE) {
        match.fighter[1].cheered_by_pad = TRUE;
        match.fighter[1].pad = 1;
    }
    karate_name_text(player_record, hud.names[0]);
    karate_name_text(mode == KARATE_MODE_INTERLEAGUE ? second_record : &rival,
                     hud.names[1]);
    /* Interleague shows no rounds */
    hud.round = mode == KARATE_MODE_TOURNAMENT ? round : -1;
    stage = STAGE_INTRO;
    timer = 0;
    return TRUE;
}

/* the HUD in Battle's art, over the match */
static void karate_draw(struct task *task)
{
    int i;

    (void)task;
    if (stage == STAGE_MENU) {
        karate_menu_draw();
        return;
    }
    if (stage == STAGE_SPAWN || stage == STAGE_EMBLEM || stage == STAGE_LEAVE) {
        return;
    }
    for (i = 0; i < 2; i++) {
        hud.hp[i] = match.fighter[i].hp / match.fighter[i].hp_most;
        hud.zeal[i] = match.fighter[i].zeal / 1000.0F;
    }
    hud.seconds = match.seconds;
    hud.caption = KARATE_CAPTION_NONE;
    if (stage == STAGE_INTRO) {
        hud.caption = mode == KARATE_MODE_TOURNAMENT && timer < ROUND_FRAMES
                          ? KARATE_CAPTION_ROUND
                          : KARATE_CAPTION_FIGHT;
    } else if (stage == STAGE_RESULT) {
        if (timer < OVER_FRAMES) {
            hud.caption = match.seconds == 0 ? KARATE_CAPTION_TIME_OUT
                                             : KARATE_CAPTION_MATCH_OVER;
        } else if (match.winner == 2) {
            hud.caption = KARATE_CAPTION_DRAW;
        } else if (match.winner == 0 && mode == KARATE_MODE_TOURNAMENT &&
                   round + 1 == KARATE_ROUNDS) {
            hud.caption = KARATE_CAPTION_CHAMPION;
        } else {
            hud.caption =
                match.winner == 0 ? KARATE_CAPTION_WIN : KARATE_CAPTION_LOSE;
        }
    }
    karate_hud_draw(&hud);
}

/* a match's end on the Chao's Karate record, as fn_71_5728: its matches,
 * wins, losses and draws; at its own level, five wins raise its level (to
 * 4); its best rank is the tournament's level * 5 + round */
static void record_match(void)
{
    struct chao_karate *k = garden_karate_record(player_record);
    int rank = round + level * KARATE_ROUNDS;

    if (k == NULL) {
        return;
    }
    if (k->battles < 9999) {
        k->battles++;
    }
    if (match.winner == 2) {
        if (k->draws < 9999) {
            k->draws++;
        }
        return;
    }
    if (match.winner != 0) {
        if (k->losses < 9999) {
            k->losses++;
        }
        return;
    }
    if (k->wins < 9999) {
        k->wins++;
    }
    if (level == k->level && ++k->tournament == KARATE_ROUNDS) {
        if (k->level == 3) {
            k->level = 4;
            k->tournament = KARATE_ROUNDS;
        } else {
            k->level++;
            k->tournament = 0;
        }
    }
    if (k->rank < rank) {
        k->rank = (Uint8)rank;
    }
}

static void leave(void)
{
    stage = STAGE_LEAVE;
    remove_fighters();
    chao_change_area(CHAO_AREA_NEUTRAL);
}

static void open_menu(void)
{
    remove_fighters();
    preview_record = NULL;
    karate_menu_start();
    stage = STAGE_MENU;
    music_stop();
    music_play_name("C_BTL_SL.ADX");
}

/* the menus, and the chooser's Chao standing on the stage */
static void menu_step(void)
{
    struct chao_save *shown = karate_menu_highlighted();
    int side = karate_menu_picker();
    NJS_POINT3 at;
    struct chao_save *first;

    if (shown != preview_record) {
        if (fighters[side] != NULL) {
            task_kill(fighters[side]);
            fighters[side] = NULL;
        }
        preview_record = shown;
        if (shown != NULL) {
            at = corners[side];
            fighters[side] =
                garden_spawn_chao(shown, &at, side == 0 ? 0 : 0x8000);
            if (fighters[side] != NULL) {
                karate_fighter_start(&match.fighter[side], fighters[side], side,
                                     &corners[side]);
            }
        }
    }
    if (fighters[side] != NULL) {
        karate_fighter_hold(&match.fighter[side]);
    }
    switch (karate_menu_step()) {
    case KARATE_MENU_START:
        karate_menu_result(&mode, &level, &first, &second_record);
        player_record = first;
        round = 0;
        music_stop();
        music_play_name("C_BTL_GM.ADX");
        if (player_record == NULL) {
            open_menu();
        } else {
            start_round(FALSE);
        }
        break;
    case KARATE_MENU_QUIT:
        leave();
        break;
    }
}

static void karate_step(struct task *task)
{
    (void)task;
    switch (stage) {
    case STAGE_MENU:
        menu_step();
        break;
    case STAGE_SPAWN:
        if (!spawn_round()) {
            if (spawn_fail_leaves) {
                leave();
            } else {
                open_menu();
            }
        }
        break;
    case STAGE_INTRO:
        /* the fighters stand ready while the captions show */
        karate_fighter_hold(&match.fighter[0]);
        karate_fighter_hold(&match.fighter[1]);
        if (++timer >= (mode == KARATE_MODE_TOURNAMENT ? ROUND_FRAMES : 0) +
                           FIGHT_FRAMES) {
            stage = STAGE_FIGHT;
            timer = 0;
        }
        break;
    case STAGE_FIGHT:
        karate_match_step(&match);
        if (match.over) {
            stage = STAGE_RESULT;
            timer = 0;
            if (mode == KARATE_MODE_TOURNAMENT) {
                record_match();
            }
            music_stop();
            if (match.winner == 0 && round + 1 == KARATE_ROUNDS) {
                /* the tournament won (fn_71_5D48): its level cleared */
                garden_battle_world.karate_cleared[level] = 1;
                /* and its emblem, as fn_71_5D48 sets Battle's */
                new_emblem = ultimate_karate_emblem_set(level);
                music_play_name("C_BTL_CH.ADX");
            } else {
                music_play_name(match.winner == 0 ? "C_BTL_WN.ADX"
                                                  : "C_BTL_LS.ADX");
            }
        }
        break;
    case STAGE_RESULT:
        if (++timer < 240) {
            break;
        }
        if (mode == KARATE_MODE_TOURNAMENT && match.winner == 0 &&
            round + 1 < KARATE_ROUNDS) {
            round++;
            music_play_name("C_BTL_GM.ADX");
            start_round(TRUE);
        } else if (new_emblem) {
            /* a new emblem: saved, then the Dreamcast's emblem screen, as
             * a race's (Battle's getEmblemExec) */
            new_emblem = FALSE;
            remove_fighters();
            save_write();
            emblem_start();
            stage = STAGE_EMBLEM;
        } else {
            /* back to the menus, as Battle's goes back to its mode */
            open_menu();
        }
        break;
    case STAGE_EMBLEM:
        if (!emblem_screen_is_open()) {
            open_menu();
        }
        break;
    case STAGE_LEAVE:
        break;
    }
}

static void karate_stop(struct task *task)
{
    (void)task;
    remove_fighters();
    if (camera_slot != NULL) {
        camera_remove_mode(0, camera_top(0));
        camera_slot = NULL;
    }
    karate_menu_release();
    world_land_stop();
    ultimate_land_free(land);
    land = NULL;
    player_resume(0);
}

Bool karate_open(struct task *task, Uint32 land_buffer)
{
    if (!karate_rivals_load() || !karate_menu_load()) {
        return FALSE;
    }
    land = ultimate_land_load("BT_KARATE_LAND.PRS");
    if (land == NULL) {
        return FALSE;
    }
    music_stop();
    world_land_start(land);
    world_build_land(land, land_buffer);
    /* fn_71_30C's light and back color */
    njSetBackColor(0xff3333ff, 0x003333ff, 0x00bbbbff);
    easy_light_set_direction(0.0F, 1.0F, 0.0F);
    njCnkSetEasyLightIntensity(1.0F, 0.2F);
    njCnkSetEasyLightColor(1.0F, 1.0F, 1.0F);
    light_select_after_draw(LIGHT_LAND);
    camera_set_view_angle(0, 0x2aaa, 0);
    camera_pending = TRUE;
    camera_slot = camera_push_user_mode(0, karate_camera);
    player_pause(0);
    music_fade_in(0);
    round = 0;
    task->step = karate_step;
    task->draw = karate_draw;
    task->destructor = karate_stop;
    open_menu();
    return TRUE;
}
