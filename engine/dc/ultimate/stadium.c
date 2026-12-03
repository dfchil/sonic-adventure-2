/* Battle's Chao Stadium (ULTIMATE.md, step 7): ChaoStgStadium, the hub
 * between the lobby and the races and Karate. it fronts the Dreamcast's race
 * entrance: from the lobby the entrance opens as the Stadium, on Battle's
 * cave map (BT_STADIUM_LAND.PRS) under its fixed camera (fn_70_191C: at
 * (0, 5, 28), on (0, 5, 0)), with its music and its cave menu
 * (AL_CaveMenuMaster, fn_70_DB4 and fn_70_EF0: Race, Karate, Exit, drawn
 * from BT_STADIUM_MENU.PRS's sprites, lbl_70_data_80, on al_tex_cave_menu).
 * the Neutral Garden's cave leads here, as it leads to the Dreamcast's
 * entrance. Race goes on into the Dreamcast's own entrance, as Battle's
 * goes to its race entrance (area 5); Exit goes back to the Neutral Garden
 * (fn_59_4C884(1)) */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "advertise/menus.h"
#include "camera/camera.h"
#include "camera/stack.h"
#include "chao/area.h"
#include "chao/garden.h"
#include "collision/world.h"
#include "draw/light.h"
#include "engine/dc/pvm.h"
#include "engine/dc/ultimate/land_blob.h"
#include "engine/dc/ultimate/karate.h"
#include "engine/dc/ultimate/stadium.h"
#include "player/player.h"
#include "sound/adx.h"
#include "sound/sound.h"
#include "system/areas.h"
#include "system/game_state.h"
#include "system/loader.h"
#include "system/pad.h"
#include "system/task.h"
#include "system/text.h"

#define SPRITES 31
#define MENU_TEXTURES 3
#define CHOICE_RACE 0
#define CHOICE_KARATE 1
#define CHOICE_EXIT 2
/* the menu's places (lbl_70_rodata_68 to 78): its title, its two event
 * buttons and its exit, each centered on x 320 */
#define MENU_X 320.0F
#define TITLE_Y 56.0F
#define RACE_Y 128.0F
#define KARATE_Y 184.0F
#define EXIT_Y 400.0F
#define DEPTH 0.6F

struct sprite {
    Sint32 mode;
    Float width, height;
    Float u0, v0, u1, v1;
    Uint32 texlist;
    Sint32 texture;
};

static struct sprite sprites[SPRITES];
static NJS_TEXNAME menu_names[MENU_TEXTURES];
static NJS_TEXLIST menu_texlist = {menu_names, MENU_TEXTURES};
static struct land_table *land;
/* the Stadium's Omochao (CaveOmochaoExec, fn_70_1CC4): BT_STADIUM_OMOCHAO.PRS
 * holds a count, then its object and motion; it stands at (0, 0, 3) and
 * plays frames 0 to 8, 0.05 a frame, on AL_BT_STADIUM_OBJ_TEX.PRS */
#define OMOCHAO_TEXTURES 9
#define OMOCHAO_FRAMES 8.0F
#define OMOCHAO_SPEED 0.05F
struct omochao_blob {
    Uint32 count;
    NJS_CNK_OBJECT *object;
    NJS_MOTION *motion;
};
static struct omochao_blob *omochao;
static Float omochao_frame;
static NJS_TEXNAME omochao_names[OMOCHAO_TEXTURES];
static NJS_TEXLIST omochao_texlist = {omochao_names, OMOCHAO_TEXTURES};
static Bool omochao_textures;
static Bool passed; /* Race was chosen: the next opening is the entrance */
static Bool leaving; /* chosen: the buttons close, then the area changes */
static int leave_area;
static int selected;
static Bool camera_pending;
static struct camera_slot *camera_slot;

Bool stadium_wanted(void)
{
    if (chao_previous_area() == CHAO_AREA_ENTRANCE) {
        /* Karate's opening, or the race's */
        return FALSE;
    }
    if (passed) {
        passed = FALSE;
        return FALSE;
    }
    /* the Neutral Garden's cave leads here, as Battle's does */
    return chao_previous_area() >= CHAO_AREA_NEUTRAL &&
           chao_previous_area() <= CHAO_AREA_DARK;
}

/* Battle's fixed camera */
static void stadium_camera(struct camera_stack *stack, struct camera_slot *slot)
{
    struct camera_state *camera = &camera_state;

    (void)stack;
    (void)slot;
    if (camera_pending) {
        camera->type = CAMERA_POS_ANG_DIST;
        camera->unk_04 = 0;
        camera->trigger_push = 0;
        camera->pos.x = 0.0F;
        camera->pos.y = 5.0F;
        camera->pos.z = 28.0F;
        camera->ang.x = 0;
        camera->ang.y = 0;
        camera->ang.z = 0;
    }
    camera_pending = FALSE;
}

/* a sprite at x, y, anchored as Battle's fn_59_AFC: 0 its middle, 1 its
 * right, -1 its left; scale stretches its width, and squash its height about
 * its middle (fn_59_F14) */
static void sprite_squashed(int index, Float x, Float y, int across,
                            Float scale, Float squash, Uint32 color)
{
    const struct sprite *s = &sprites[index];
    NJS_QUAD_TEXTURE q;
    Float width = s->width * scale;
    Float height = s->height * squash;

    if (across == 0) {
        x -= 0.5F * width;
    } else if (across == 1) {
        x -= width;
    }
    y -= 0.5F * height;
    q.x1 = x;
    q.y1 = y;
    q.x2 = x + width;
    q.y2 = y + height;
    q.u1 = s->u0;
    q.v1 = s->v0;
    q.u2 = s->u1;
    q.v2 = s->v1;
    njQuadTextureStart(TRUE);
    njSetQuadTexture(s->texture, color);
    njDrawQuadTexture(&q, DEPTH);
    njQuadTextureEnd();
}

static void sprite(int index, Float x, Float y, int across, Float scale,
                   Uint32 color)
{
    sprite_squashed(index, x, y, across, scale, 1.0F, color);
}

/* each element of the menu runs Battle's steps (fn_70_0, fn_70_758,
 * fn_70_11D8): it waits OPEN_DELAY frames, grows its bar, then fades its
 * label in; chosen, it holds CLOSE_HOLD frames, fades its label out and
 * shrinks its bar, the same way back */
enum button_mode {
    BUTTON_WAIT,
    BUTTON_GROW,
    BUTTON_FADE_IN,
    BUTTON_SHOWN,
    BUTTON_HOLD = 6,
    BUTTON_FADE_OUT,
    BUTTON_SHRINK,
    BUTTON_GONE
};
#define OPEN_DELAY 20
#define CLOSE_HOLD 30
#define FADE_IN 0.05F
#define FADE_OUT 0.08F
#define GLOW_STEP 0.05F
#define PULSE 0.1F
#define PULSE_TURN 0x700
#define PIECES 13
#define BUTTONS 4 /* Race, Karate, Exit (the choices' order), the title */
#define TITLE 3

struct button {
    int mode;
    int timer;
    Float width; /* the bar's width, or an event button's pieces */
    Float grow; /* its step and full width; the shrink's step */
    Float full;
    Float shrink;
    Float alpha; /* the label's */
    Angle angle; /* the selected exit's pulse */
    Float glow;
};
static struct button buttons[BUTTONS];

static void button_start(struct button *b, Float grow, Float full, Float shrink)
{
    memset(b, 0, sizeof(*b));
    b->grow = grow;
    b->full = full;
    b->shrink = shrink;
}

static void button_step(struct button *b, Bool chosen)
{
    switch (b->mode) {
    case BUTTON_WAIT:
        if (b->timer++ > OPEN_DELAY) {
            b->mode = BUTTON_GROW;
        }
        break;
    case BUTTON_GROW:
        b->width += b->grow;
        if (b->width >= b->full) {
            b->width = b->full;
            b->mode = BUTTON_FADE_IN;
        }
        break;
    case BUTTON_FADE_IN:
        b->alpha += FADE_IN;
        if (b->alpha > 1.0F) {
            b->alpha = 1.0F;
            b->mode = BUTTON_SHOWN;
        }
        break;
    case BUTTON_HOLD:
        if (b->timer++ > CLOSE_HOLD) {
            b->mode = BUTTON_FADE_OUT;
        }
        break;
    case BUTTON_FADE_OUT:
        b->alpha -= FADE_OUT;
        if (b->alpha < 0.0F) {
            b->alpha = 0.0F;
            b->mode = BUTTON_SHRINK;
        }
        break;
    case BUTTON_SHRINK:
        b->width -= b->shrink;
        if (b->width < 0.0F) {
            b->width = 0.0F;
            b->mode = BUTTON_GONE;
        }
        break;
    }
    b->angle += PULSE_TURN;
    if (chosen && b->mode == BUTTON_SHOWN) {
        b->glow = b->glow + GLOW_STEP > 1.0F ? 1.0F : b->glow + GLOW_STEP;
    } else {
        b->glow = b->glow - GLOW_STEP < 0.0F ? 0.0F : b->glow - GLOW_STEP;
    }
    if (leaving && b->mode < BUTTON_HOLD) {
        b->mode = BUTTON_HOLD;
        b->timer = 0;
    }
}

#define LABEL_COLOR(b) (((Uint32)((b)->alpha * 255.0F) << 24) | 0x00ffffff)
#define DRAWN(b) ((b)->mode != BUTTON_WAIT && (b)->mode != BUTTON_GONE)
#define LIT(b, id) ((b)->mode == BUTTON_SHOWN && selected == (id))

/* an event button, fn_70_2B4: its bar of 13 pieces grows from the side its
 * label leans to, lit while selected; its label fades in */
static void event_button(int id, Float y, int label)
{
    const struct button *b = &buttons[id];
    Bool right = id != 0;
    int base = (right ? 3 : 0) + (LIT(b, id) ? 0 : 13);
    int pieces = (int)b->width;
    Float x = MENU_X + (right ? 100.0F : -100.0F);
    int i;

    if (!DRAWN(b)) {
        return;
    }
    if (right) {
        sprite(base, x - 16.0F * pieces, y, 1, 1.0F, 0xffffffff);
        for (i = 0; i < pieces; i++) {
            sprite(base + 1, x - 16.0F * i, y, 1, 1.0F, 0xffffffff);
        }
        sprite(base + 2, x, y, -1, 1.0F, 0xffffffff);
    } else {
        sprite(base, x, y, 1, 1.0F, 0xffffffff);
        for (i = 0; i < pieces; i++) {
            sprite(base + 1, x + 16.0F * i, y, -1, 1.0F, 0xffffffff);
        }
        sprite(base + 2, x + 16.0F * pieces, y, -1, 1.0F, 0xffffffff);
    }
    sprite(label, MENU_X, y, 0, 1.0F, LABEL_COLOR(b));
}

/* a capped bar, fn_70_AE8 and fn_70_1464: caps at half either side of a
 * stretched middle */
static void bar(int base, Float y, Float half)
{
    sprite(base, MENU_X - half, y, 1, 1.0F, 0xffffffff);
    sprite(base + 1, MENU_X, y, 0, 2.0F * half, 0xffffffff);
    sprite(base + 2, MENU_X + half, y, -1, 1.0F, 0xffffffff);
}

/* the pulse of a label (fn_70_AE8, fn_70_1464): wider by up to PULSE as
 * glow rises, flatter as much */
static Float pulse(const struct button *b)
{
    return 1.0F + b->glow * PULSE * njSin(b->angle);
}

static void stadium_draw(struct task *task)
{
    const struct button *title = &buttons[TITLE];
    const struct button *exit = &buttons[CHOICE_EXIT];
    Float sx;

    (void)task;
    if (omochao != NULL && omochao_textures) {
        njSetTexture(&omochao_texlist);
        njPushMatrixEx();
        njTranslate(NULL, 0.0F, 0.0F, 3.0F);
        njCnkEasyDrawMotion(omochao->object, omochao->motion, omochao_frame);
        njPopMatrixEx();
    }
    njSetTexture(&menu_texlist);
    /* the title: Battle's two captions over a bar that grows to 432, its
     * marks beside, fading in (fn_70_1464) */
    if (DRAWN(title)) {
        bar(9, TITLE_Y, 0.5F * title->width);
        sx = pulse(title);
        sprite_squashed(28, MENU_X - 196.0F, TITLE_Y, -1, sx, 2.0F - sx,
                        LABEL_COLOR(title));
        sprite_squashed(29, MENU_X + 196.0F, TITLE_Y, 1, sx, 2.0F - sx,
                        LABEL_COLOR(title));
        sprite_squashed(12, MENU_X - 207.0F, TITLE_Y, 0, sx, 2.0F - sx,
                        LABEL_COLOR(title));
        sprite_squashed(12, MENU_X + 207.0F, TITLE_Y, 0, sx, 2.0F - sx,
                        LABEL_COLOR(title));
    }
    event_button(CHOICE_RACE, RACE_Y, 26);
    event_button(CHOICE_KARATE, KARATE_Y, 27);
    /* the exit (fn_70_AE8): its bar grows to 112, its label pulses while
     * selected */
    if (DRAWN(exit)) {
        bar(LIT(exit, CHOICE_EXIT) ? 6 : 19, EXIT_Y, 0.5F * exit->width);
        sx = pulse(exit);
        sprite_squashed(30, MENU_X, EXIT_Y, 0, sx, 2.0F - sx,
                        LABEL_COLOR(exit));
    }
}

static void leave(int area)
{
    leaving = TRUE;
    leave_area = area;
}

static void stadium_step(struct task *task)
{
    int i;
    Bool closed = TRUE;

    (void)task;
    omochao_frame += OMOCHAO_SPEED;
    if (omochao_frame >= OMOCHAO_FRAMES) {
        omochao_frame -= OMOCHAO_FRAMES;
    }
    for (i = 0; i < BUTTONS; i++) {
        button_step(&buttons[i], selected == i);
        closed = closed && buttons[i].mode == BUTTON_GONE;
    }
    if (leaving) {
        /* the area changes once every button has closed */
        if (closed && leave_area >= 0) {
            chao_change_area(leave_area);
            leave_area = -1;
        }
        return;
    }
    if (buttons[CHOICE_RACE].mode < BUTTON_SHOWN) {
        return;
    }
    if ((pad_press_repeat[0] & PDD_DGT_KU) && selected > 0) {
        selected--;
        sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
    } else if ((pad_press_repeat[0] & PDD_DGT_KD) && selected < CHOICE_EXIT) {
        selected++;
        sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
    } else if (pad_press_repeat[0] & pad_choose_buttons) {
        switch (selected) {
        case CHOICE_RACE:
            sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
            passed = TRUE;
            leave(CHAO_AREA_ENTRANCE);
            break;
        case CHOICE_KARATE:
            /* Battle's Karate (fn_59_4C884(10)): the area opens again as
             * its stage */
            sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
            karate_request();
            leave(CHAO_AREA_ENTRANCE);
            break;
        default:
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
            leave(CHAO_AREA_NEUTRAL);
            break;
        }
    } else if (pad_press_repeat[0] & pad_cancel_buttons) {
        sound_play(MENU_SOUND_BACK, NULL, 0, 0);
        if (selected == CHOICE_EXIT) {
            leave(CHAO_AREA_NEUTRAL);
        } else {
            selected = CHOICE_EXIT;
        }
    }
}

static void stadium_stop(struct task *task)
{
    (void)task;
    if (camera_slot != NULL) {
        camera_remove_mode(0, camera_top(0));
        camera_slot = NULL;
    }
    njReleaseTexture(&menu_texlist);
    if (omochao_textures) {
        njReleaseTexture(&omochao_texlist);
        omochao_textures = FALSE;
    }
    if (omochao != NULL) {
        ultimate_land_free((struct land_table *)omochao);
        omochao = NULL;
    }
    world_land_stop();
    ultimate_land_free(land);
    land = NULL;
    player_resume(0);
}

Bool stadium_open(struct task *task, Uint32 land_buffer)
{
    struct sprite *data;
    Sint32 size;
    const char *menu_file = game_state.text_language == TEXT_JAPANESE
                                ? "AL_BT_CAVE_MENU_J.PRS"
                                : "AL_BT_CAVE_MENU_E.PRS";

    data = loader_read_prs_alloc("BT_STADIUM_MENU.PRS");
    if (data == NULL) {
        return FALSE;
    }
    memcpy(sprites, data, sizeof(sprites));
    loader_free(data);
    land = ultimate_land_load("BT_STADIUM_LAND.PRS");
    if (land == NULL) {
        return FALSE;
    }
    size =
        loader_read_prs_buffer(menu_file, WORK_AREA, WORK_AREA_END - WORK_AREA);
    if (size < 0 ||
        !texture_load_pvm_memory(WORK_AREA, (Uint32)size, &menu_texlist)) {
        ultimate_land_free(land);
        land = NULL;
        return FALSE;
    }
    /* the Omochao is optional: the Stadium opens without it */
    omochao = (struct omochao_blob *)ultimate_blob_load(
        "BT_STADIUM_OMOCHAO.PRS", sizeof(struct omochao_blob));
    if (omochao != NULL && omochao->count < 1) {
        ultimate_land_free((struct land_table *)omochao);
        omochao = NULL;
    }
    size = loader_read_prs_buffer("AL_BT_STADIUM_OBJ_TEX.PRS", WORK_AREA,
                                  WORK_AREA_END - WORK_AREA);
    omochao_textures =
        size >= 0 &&
        texture_load_pvm_memory(WORK_AREA, (Uint32)size, &omochao_texlist);
    omochao_frame = 0.0F;
    music_stop();
    world_land_start(land);
    world_build_land(land, land_buffer);
    njSetBackColor(0xff000000, 0xff000000, 0xff000000);
    /* Battle's light (fn_70_191C): from (0, 1, 0), intensity 1 and 0.2,
     * white */
    easy_light_set_direction(0.0F, 1.0F, 0.0F);
    njCnkSetEasyLightIntensity(1.0F, 0.2F);
    njCnkSetEasyLightColor(1.0F, 1.0F, 1.0F);
    light_select_after_draw(LIGHT_LAND);
    camera_set_view_angle(0, FULL_TURN / 6, 0);
    camera_pending = TRUE;
    camera_slot = camera_push_user_mode(0, stadium_camera);
    /* Battle shows no player in its Stadium */
    player_pause(0);
    music_fade_in(0);
    music_play_name("CHAO_L_M.ADX");
    selected = CHOICE_RACE;
    leaving = FALSE;
    leave_area = -1;
    /* fn_70_DB4's four: the event buttons' 13 pieces a frame at a time, the
     * exit's bar 16 a frame to 112, the title's 32 to 432; each shrinks 20
     * a frame, the pieces one */
    button_start(&buttons[CHOICE_RACE], 1.0F, PIECES, 1.0F);
    button_start(&buttons[CHOICE_KARATE], 1.0F, PIECES, 1.0F);
    button_start(&buttons[CHOICE_EXIT], 16.0F, 112.0F, 20.0F);
    button_start(&buttons[TITLE], 32.0F, 432.0F, 20.0F);
    task->step = stadium_step;
    task->draw = stadium_draw;
    task->destructor = stadium_stop;
    return TRUE;
}
