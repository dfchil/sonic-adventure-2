/* Battle's Chao Karate menus (ULTIMATE.md, step 8): KarateMainExec's
 * states 3 to 6 (fn_71_40D8 the mode, fn_71_4454 the level, fn_71_4840 and
 * fn_71_4AC0 the Chao) in Battle's own art: the cells of lbl_71_data_1980
 * (BT_KARATE_MENU.PRS) on al_karate_adv_tex, the Chao's names in Battle's
 * ASCII font (AL_TEX_COMMON's ad_22ascii) and the help lines of
 * msgChaoKarate. Battle's chooser lists a garden's Chao (L and R change the
 * garden); the Chao chosen stands on the stage. Battle's panels slide and
 * grow as they open; these stand still */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "advertise/menus.h"
#include "chao/garden.h"
#include "chao/life.h"
#include "chao/residents.h"
#include "draw/lines.h"
#include "engine/dc/pvm.h"
#include "engine/dc/ultimate/battle_save.h"
#include "engine/dc/ultimate/karate_menu.h"
#include "sound/sound.h"
#include "system/areas.h"
#include "system/game_state.h"
#include "system/loader.h"
#include "system/pad.h"
#include "system/text.h"

#define CELLS 35
#define ADV_TEXTURES 9
#define FONT_TEXTURES 7
#define FONT_TEXTURE 1 /* ad_22ascii */
#define FONT_CELL 22
#define FONT_COLUMNS 23

/* the cells (lbl_71_data_1980) */
enum {
    CELL_TITLE = 2,
    CELL_SCROLL_LEFT = 1,
    CELL_SCROLL_RIGHT = 4,
    CELL_SELECT = 5,
    CELL_MODE = 6,
    CELL_CHAO = 7,
    CELL_LEVEL = 8,
    CELL_A = 9,
    CELL_B = 10,
    CELL_OK = 11,
    CELL_CANCEL = 12,
    CELL_TOURNAMENT = 13,
    CELL_INTERLEAGUE = 14,
    CELL_QUIT = 20,
    CELL_PLAIN = 21,
    CELL_LIT = 24,
    CELL_BEGINNER = 27,
    CELL_GO_BACK = 34
};
/* msgChaoKarate's lines */
#define LINE_SELECT_MODE 7
#define LINE_TOURNAMENT_HELP 9
#define LINE_INTERLEAGUE_HELP 10
#define LINE_QUIT_HELP 11
#define LINE_SELECT_CHAO 13
#define LINE_SELECT_LEVEL 23

#define PRIORITY (-1.3F)
#define ROW_PITCH 52.0F
#define ROWS_TOP 172.0F

static NJS_TEXANIM cells[CELLS];
#define HUD_CELLS 41
static NJS_TEXANIM hud[HUD_CELLS];
static NJS_TEXNAME adv_names[ADV_TEXTURES];
static NJS_TEXLIST adv = {adv_names, ADV_TEXTURES};
static NJS_TEXNAME font_names[FONT_TEXTURES];
static NJS_TEXLIST font = {font_names, FONT_TEXTURES};
static Sint32 *lines;
static Bool loaded;

static struct menu {
    int screen; /* an enum karate_screen */
    int cursor;
    int mode; /* KARATE_MODE_ */
    int level;
    int best_rank; /* the chosen Chao's: Super opens at 15 */
    int garden; /* the chooser's garden, CHAO_AREA_NEUTRAL to DARK */
    int picker; /* whose turn in 2P: 0, then 1 */
    struct chao_save *list[CHAO_SAVE_SLOTS];
    int count;
    struct chao_save *chosen[2];
} menu;

static Bool load_pvm(const char *file, NJS_TEXLIST *list)
{
    Sint32 size =
        loader_read_prs_buffer(file, WORK_AREA, WORK_AREA_END - WORK_AREA);

    return size >= 0 && texture_load_pvm_memory(WORK_AREA, (Uint32)size, list);
}

Bool karate_menu_load(void)
{
    NJS_TEXANIM *data;
    char path[32];

    if (loaded) {
        return TRUE;
    }
    data = loader_read_prs_alloc("BT_KARATE_MENU.PRS");
    if (data == NULL) {
        return FALSE;
    }
    memcpy(cells, data, sizeof(cells));
    loader_free(data);
    data = loader_read_prs_alloc("BT_KARATE_HUD.PRS");
    if (data == NULL) {
        return FALSE;
    }
    memcpy(hud, data, sizeof(hud));
    loader_free(data);
    if (!load_pvm(game_state.text_language == TEXT_JAPANESE
                      ? "AL_BT_KARATE_ADV_J.PRS"
                      : "AL_BT_KARATE_ADV_E.PRS",
                  &adv)) {
        return FALSE;
    }
    if (!load_pvm("AL_BT_TEX_COMMON.PRS", &font)) {
        njReleaseTexture(&adv);
        return FALSE;
    }
    strcpy(path, "MSGCHAOKARATE");
    strcat(path, game_state.text_language == TEXT_JAPANESE  ? "_J"
                 : game_state.text_language == TEXT_FRENCH  ? "_F"
                 : game_state.text_language == TEXT_GERMAN  ? "_G"
                 : game_state.text_language == TEXT_SPANISH ? "_S"
                                                            : "_E");
    strcat(path, ".PRS");
    lines = loader_read_prs_alloc(path);
    loaded = TRUE;
    return TRUE;
}

void karate_menu_release(void)
{
    if (!loaded) {
        return;
    }
    njReleaseTexture(&adv);
    njReleaseTexture(&font);
    if (lines != NULL) {
        loader_free(lines);
        lines = NULL;
    }
    loaded = FALSE;
}

static const char *line(int index)
{
    if (lines == NULL) {
        return "";
    }
    return (const char *)lines + ((Uint32 *)lines)[index];
}

/* two of msgChaoKarate's lines as one */
static const char *joined(int first, int second)
{
    static char both[96];

    strncpy(both, line(first), sizeof(both) - 1);
    both[sizeof(both) - 1] = '\0';
    strncat(both, line(second), sizeof(both) - 1 - strlen(both));
    return both;
}

/* a cell with its top left at x, y, stretched across by scale */
static void cell(int index, Float x, Float y, Float scale)
{
    NJS_SPRITE sprite;

    sprite.p.x = x + cells[index].cx * scale;
    sprite.p.y = y + cells[index].cy;
    sprite.p.z = 0.0F;
    sprite.sx = scale;
    sprite.sy = 1.0F;
    sprite.ang = 0;
    sprite.tlist = &adv;
    sprite.tanim = cells;
    njDrawSprite2D(&sprite, index, PRIORITY, NJD_SPRITE_ALPHA);
}

static void centered(int index, Float x, Float y)
{
    cell(index, x - cells[index].sx * 0.5F, y - cells[index].sy * 0.5F, 1.0F);
}

/* a frame of three cells (left, stretched middle, right) about x, y */
static void frame(int first, Float x, Float y, Float width)
{
    Float left = cells[first].sx, right = cells[first + 2].sx;
    Float middle = width - left - right;
    Float top = y - cells[first + 1].sy * 0.5F;

    cell(first, x - width * 0.5F, top, 1.0F);
    cell(first + 1, x - width * 0.5F + left, top, middle / cells[first + 1].sx);
    cell(first + 2, x + width * 0.5F - right, top, 1.0F);
}

/* text in Battle's font, a glyph of FONT_CELL pixels each, scaled */
static void text(const char *s, Float x, Float y, Float scale, Uint32 color)
{
    NJS_QUAD_TEXTURE q;
    int code, index;

    njSetTexture(&font);
    for (; *s != '\0'; s++, x += FONT_CELL * scale * 0.72F) {
        code = (Uint8)*s;
        if (code <= 0x20 || code >= 0x7f) {
            continue;
        }
        index = code - 0x21;
        q.x1 = x;
        q.y1 = y;
        q.x2 = x + FONT_CELL * scale;
        q.y2 = y + FONT_CELL * scale;
        q.u1 = (index % FONT_COLUMNS) * FONT_CELL / 512.0F;
        q.v1 = (index / FONT_COLUMNS) * FONT_CELL / 256.0F;
        q.u2 = q.u1 + FONT_CELL / 512.0F;
        q.v2 = q.v1 + FONT_CELL / 256.0F;
        njQuadTextureStart(TRUE);
        njSetQuadTexture(FONT_TEXTURE, color);
        njDrawQuadTexture(&q, 4.0F);
        njQuadTextureEnd();
    }
}

static Float text_width(const char *s, Float scale)
{
    return (Float)strlen(s) * FONT_CELL * scale * 0.72F;
}

/* a Chao's name, from the Chao names' code (ASCII less 0x20) */
static void chao_name(const struct chao_save *save, char *out)
{
    const char *name = save->record.saved.parameters.name;
    int i;

    for (i = 0; i < 7 && name[i] != 0; i++) {
        out[i] = (char)((Uint8)name[i] + 0x20);
    }
    if (i == 0) {
        out[i++] = '?';
    }
    out[i] = '\0';
}

static void build_list(void)
{
    int i;

    menu.count = 0;
    for (i = 0; i < CHAO_SAVE_SLOTS; i++) {
        struct chao_save *save = &garden_saved_chao[i];
        const struct chao_parameters *p = &save->record.saved.parameters;

        if (p->type >= CHAO_CHILD && p->garden == menu.garden &&
            save != menu.chosen[0]) {
            menu.list[menu.count++] = save;
        }
    }
    if (menu.cursor >= menu.count) {
        menu.cursor = menu.count > 0 ? menu.count - 1 : 0;
    }
}

void karate_menu_start(void)
{
    memset(&menu, 0, sizeof(menu));
    menu.screen = KARATE_SCREEN_MODE;
    menu.garden = CHAO_AREA_NEUTRAL;
}

int karate_menu_screen(void)
{
    return menu.screen;
}

struct chao_save *karate_menu_highlighted(void)
{
    if (menu.screen != KARATE_SCREEN_CHAO || menu.count == 0) {
        return NULL;
    }
    return menu.list[menu.cursor];
}

int karate_menu_picker(void)
{
    return menu.picker;
}

void karate_menu_result(int *mode, int *level, struct chao_save **first,
                        struct chao_save **second)
{
    *mode = menu.mode;
    *level = menu.level;
    *first = menu.chosen[0];
    *second = menu.chosen[1];
}

static void move(int *value, int count, int pad)
{
    if ((pad_press_repeat[pad] & PDD_DGT_KU) && *value > 0) {
        (*value)--;
        sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
    } else if ((pad_press_repeat[pad] & PDD_DGT_KD) && *value < count - 1) {
        (*value)++;
        sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
    }
}

static int levels_open(void)
{
    return menu.best_rank >= 15 ? 4 : 3;
}

static void open_chao(int picker)
{
    menu.screen = KARATE_SCREEN_CHAO;
    menu.picker = picker;
    menu.cursor = 0;
    menu.garden = CHAO_AREA_NEUTRAL;
    build_list();
}

int karate_menu_step(void)
{
    int pad = menu.screen == KARATE_SCREEN_CHAO ? menu.picker : 0;
    struct chao_save *save;
    struct chao_karate *record;

    switch (menu.screen) {
    case KARATE_SCREEN_MODE:
        move(&menu.cursor, 3, 0);
        if (pad_press_repeat[0] & pad_choose_buttons) {
            sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
            if (menu.cursor == 2) {
                return KARATE_MENU_QUIT;
            }
            menu.mode = menu.cursor == 0 ? KARATE_MODE_TOURNAMENT
                                         : KARATE_MODE_INTERLEAGUE;
            open_chao(0);
        } else if (pad_press_repeat[0] & pad_cancel_buttons) {
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
            if (menu.cursor == 2) {
                return KARATE_MENU_QUIT;
            }
            menu.cursor = 2;
        }
        break;
    case KARATE_SCREEN_CHAO:
        if (pad_press_repeat[pad] & (PDD_DGT_TL | PDD_DGT_TR)) {
            menu.garden += (pad_press_repeat[pad] & PDD_DGT_TR) ? 1 : -1;
            if (menu.garden > CHAO_AREA_DARK) {
                menu.garden = CHAO_AREA_NEUTRAL;
            } else if (menu.garden < CHAO_AREA_NEUTRAL) {
                menu.garden = CHAO_AREA_DARK;
            }
            menu.cursor = 0;
            build_list();
            sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
            break;
        }
        move(&menu.cursor, menu.count, pad);
        if ((pad_press_repeat[pad] & pad_choose_buttons) && menu.count > 0 &&
            menu.picker == 1 && menu.list[menu.cursor] == menu.chosen[0]) {
            /* one Chao can't fight itself: both fighters would be live on
             * the one record */
            sound_play(MENU_SOUND_REFUSED, NULL, 0, 0);
        } else if ((pad_press_repeat[pad] & pad_choose_buttons) &&
                   menu.count > 0) {
            sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
            save = menu.list[menu.cursor];
            menu.chosen[menu.picker] = save;
            if (menu.mode == KARATE_MODE_INTERLEAGUE) {
                if (menu.picker == 0) {
                    open_chao(1);
                } else {
                    return KARATE_MENU_START;
                }
            } else {
                record = garden_karate_record(save);
                menu.best_rank = record != NULL ? record->rank : 0;
                menu.screen = KARATE_SCREEN_LEVEL;
                menu.cursor = record != NULL && record->level < levels_open()
                                  ? record->level
                                  : 0;
            }
        } else if (pad_press_repeat[pad] & pad_cancel_buttons) {
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
            if (menu.picker == 1) {
                menu.chosen[0] = NULL;
                open_chao(0);
            } else {
                menu.screen = KARATE_SCREEN_MODE;
                menu.cursor = menu.mode == KARATE_MODE_TOURNAMENT ? 0 : 1;
            }
        }
        break;
    case KARATE_SCREEN_LEVEL:
        /* Battle's GO BACK follows the levels */
        move(&menu.cursor, levels_open() + 1, 0);
        if ((pad_press_repeat[0] & pad_choose_buttons) &&
            menu.cursor == levels_open()) {
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
            menu.chosen[0] = NULL;
            open_chao(0);
        } else if (pad_press_repeat[0] & pad_choose_buttons) {
            sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
            menu.level = menu.cursor;
            return KARATE_MENU_START;
        } else if (pad_press_repeat[0] & pad_cancel_buttons) {
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
            menu.chosen[0] = NULL;
            open_chao(0);
        }
        break;
    }
    return KARATE_MENU_OPEN;
}

/* Battle's menus at Battle's places (ChaoStgKarate): the title band
 * (fn_71_65C4, resting at x 68), the header band (fn_71_6DE4, at 384), the
 * buttons (fn_71_854C, their records lbl_71_data_1C3C on: frame cell,
 * label cell, frame width and height, label x and y, frame center x and
 * y), the A and B legend (fn_71_7634) and the help strip (fn_71_9604). a
 * button not chosen is dimmed to 0.7. Battle's bands slide in; these rest */
struct button {
    Sint8 frame, label;
    Sint16 width, height;
    Float label_x, label_y, x, y;
};
static const struct button mode_buttons[3] = {
    {15, 13, 288, 52, 194.0F, 158.0F, 320.0F, 178.0F},
    {15, 14, 288, 52, 194.0F, 234.0F, 320.0F, 254.0F},
    {21, 20, 120, 36, 278.0F, 366.0F, 320.0F, 378.0F},
};
static const struct button level_buttons[5] = {
    {24, 27, 168, 44, 256.0F, 144.0F, 316.0F, 158.0F},
    {24, 28, 168, 44, 256.0F, 196.0F, 316.0F, 210.0F},
    {24, 29, 168, 44, 256.0F, 248.0F, 316.0F, 262.0F},
    {24, 30, 168, 44, 256.0F, 300.0F, 316.0F, 314.0F},
    {31, 34, 100, 32, 283.0F, 359.0F, 320.0F, 368.0F},
};
/* the Chao screen's GO BACK (lbl_71_data_1CFC) */
static const struct button chao_back = {31,     34,     100,    32,
                                        132.0F, 382.0F, 168.0F, 392.0F};

#define DIM 0.7F

/* a cell with its point at x, y, dimmed to bright where the cell takes
 * color (attr 0x22), as Battle's njSetConstantMaterial before it */
static void cell_at(int index, Float x, Float y, Float bright)
{
    NJS_SPRITE sprite;
    Bool tint = bright < 1.0F && (cells[index].attr & NJD_SPRITE_COLOR);

    sprite.p.x = x;
    sprite.p.y = y;
    sprite.p.z = 0.0F;
    sprite.sx = 1.0F;
    sprite.sy = 1.0F;
    sprite.ang = 0;
    sprite.tlist = &adv;
    sprite.tanim = cells;
    if (tint) {
        constant_material_set(1.0F, bright, bright, bright);
    }
    njDrawSprite2D(&sprite, index, PRIORITY,
                   NJD_SPRITE_ALPHA | (tint ? NJD_SPRITE_COLOR : 0));
    if (tint) {
        constant_material_set(0.0F, 0.0F, 0.0F, 0.0F);
    }
}

/* a button as fn_71_854C: its frame's cells side by side from the left
 * (frame 15 has 13 middles of 16, 17, 18 and its end 19), its label */
static void button(const struct button *b, Bool chosen)
{
    Float bright = chosen ? 1.0F : DIM;
    Float x = b->x - b->width * 0.5F;
    Float y = b->y - 0.96F * b->height * 0.5F;
    int i, n = b->frame;

    cell_at(n, x, y, bright);
    x += cells[n].sx;
    if (b->frame == 15) {
        for (i = 0; i < 13; i++) {
            n = 16 + i % 3;
            cell_at(n, x, y, bright);
            x += cells[n].sx;
        }
        cell_at(19, x, y, bright);
    } else {
        cell_at(n + 1, x, y, bright);
        x += cells[n + 1].sx;
        cell_at(n + 2, x, y, bright);
    }
    cell_at(b->label, b->label_x, b->label_y, 1.0F);
}

void karate_menu_draw(void)
{
    static const char *gardens[] = {"", "CHAO GARDEN", "HERO GARDEN",
                                    "DARK GARDEN"};
    NJS_POLYGON_VTX v[4];
    char name[8];
    const char *help = "";
    Float x;
    int i, kind = 0;

    if (!loaded) {
        return;
    }
    /* the title: its band from x 68, its scroll, CHAO KARATE */
    for (x = 68.0F; x < 640.0F; x += 36.0F) {
        cell_at(0, x, 40.0F, 1.0F);
    }
    cell_at(1, 48.0F, 28.0F, 1.0F);
    cell_at(CELL_TITLE, 88.0F, 48.0F, 1.0F);
    switch (menu.screen) {
    case KARATE_SCREEN_MODE:
        kind = 0;
        for (i = 0; i < 3; i++) {
            button(&mode_buttons[i], menu.cursor == i);
        }
        /* Battle's help runs on through its next line (lbl_71_data_1D48):
         * "Tournament of 5." and "Compete against 5 rivals.", "Quit Chao
         * Karate and return" and " to the garden." */
        help = menu.cursor == 0
                   ? joined(LINE_TOURNAMENT_HELP - 1, LINE_TOURNAMENT_HELP)
               : menu.cursor == 1 ? line(LINE_INTERLEAGUE_HELP)
                                  : joined(LINE_QUIT_HELP, LINE_QUIT_HELP + 1);
        break;
    case KARATE_SCREEN_LEVEL:
        kind = 2;
        for (i = 0; i < levels_open(); i++) {
            button(&level_buttons[i], menu.cursor == i);
        }
        button(&level_buttons[4], menu.cursor == levels_open());
        help = line(LINE_SELECT_LEVEL);
        break;
    case KARATE_SCREEN_CHAO:
        kind = 1;
        text(gardens[menu.garden],
             320.0F - text_width(gardens[menu.garden], 0.9F) * 0.5F, 128.0F,
             0.9F, 0xffffff80);
        if (menu.mode == KARATE_MODE_INTERLEAGUE) {
            text(menu.picker == 0 ? "1P" : "2P", 120.0F, 128.0F, 0.9F,
                 0xffff6060);
        }
        for (i = 0; i < menu.count && i < 5; i++) {
            int at = menu.cursor < 5 ? i : menu.cursor - 4 + i;

            chao_name(menu.list[at], name);
            frame(at == menu.cursor ? CELL_LIT : CELL_PLAIN, 320.0F,
                  ROWS_TOP + i * 40.0F, 220.0F);
            /* 2P's list greys 1P's Chao, which it can't take */
            text(name, 320.0F - text_width(name, 0.8F) * 0.5F,
                 ROWS_TOP + i * 40.0F - 9.0F, 0.8F,
                 menu.picker == 1 && menu.list[at] == menu.chosen[0]
                     ? 0x80303030
                     : 0xff303030);
        }
        button(&chao_back, FALSE);
        help = line(LINE_SELECT_CHAO);
        break;
    }
    /* the header: its band from x 384, its scroll, then MODE, CHAO or
     * LEVEL and SELECT after it */
    for (x = 384.0F; x < 640.0F; x += 8.0F) {
        cell_at(3, x, 76.0F, 1.0F);
    }
    cell_at(4, 368.0F, 60.0F, 1.0F);
    cell_at(CELL_MODE + kind, 402.0F, 81.0F, 1.0F);
    cell_at(CELL_SELECT, 402.0F + (kind == 2 ? 90.0F : 81.0F), 82.0F, 1.0F);
    /* A Ok, B Cancel */
    cell_at(CELL_A, 426.0F, 392.0F, 1.0F);
    cell_at(CELL_B, 496.0F, 392.0F, 1.0F);
    cell_at(CELL_OK, 446.0F, 394.0F, 1.0F);
    cell_at(CELL_CANCEL, 519.0F, 394.0F, 1.0F);
    /* the help strip across the bottom, its line on it (Battle scrolls
     * the line through from the right) */
    v[0].x = v[1].x = 0.0F;
    v[2].x = v[3].x = 640.0F;
    v[0].y = v[2].y = 415.0F;
    v[1].y = v[3].y = 447.0F;
    v[0].z = v[1].z = v[2].z = v[3].z = 2.0F;
    v[0].col = v[1].col = v[2].col = v[3].col = 0xff000000;
    njDrawPolygon(v, 4, 0);
    text(help, 320.0F - text_width(help, 0.8F) * 0.5F, 421.0F, 0.8F,
         0xffffffff);
}

/* the match art (lbl_71_data_C58 on al_karate_adv_tex's ad_battle03). the
 * asset BT_KARATE_HUD.PRS starts at Battle's cell 4 (lbl_71_data_CA8); its
 * first four cells, the TIME dial and the left plates, are these */
static const NJS_TEXANIM hud_head[4] = {
    {88, 88, 0, 0, 168, 0, 256, 88, 4, 0x20},
    {12, 104, 0, 0, 60, 80, 72, 184, 4, 0x24},
    {244, 104, 0, 0, 52, 80, 60, 184, 4, 0x24},
    {52, 104, 0, 0, 0, 80, 52, 184, 4, 0x24},
};
/* the dial's digits, lbl_71_rodata_100 (fn_71_1A6C) */
static const NJS_TEXANIM hud_digits[10] = {
    {28, 40, 0, 0, 104, 176, 132, 216, 4, 0x20},
    {28, 40, 0, 0, 134, 176, 162, 216, 4, 0x20},
    {28, 40, 0, 0, 162, 176, 190, 216, 4, 0x20},
    {28, 40, 0, 0, 191, 176, 219, 216, 4, 0x20},
    {28, 40, 0, 0, 219, 176, 247, 216, 4, 0x20},
    {28, 40, 0, 0, 104, 216, 132, 256, 4, 0x20},
    {28, 40, 0, 0, 134, 216, 162, 256, 4, 0x20},
    {28, 40, 0, 0, 163, 216, 191, 256, 4, 0x20},
    {28, 40, 0, 0, 191, 216, 219, 256, 4, 0x20},
    {28, 40, 0, 0, 221, 216, 249, 256, 4, 0x20},
};
#define HUD_FIRST 4 /* Battle's index of hud[0] */

/* Battle's match cell n (C58's numbering) with its point at x, y, as
 * Battle's njDrawSprite2D calls place them, with the cell's own attr */
static void bt_cell(const NJS_TEXANIM *table, int n, Float x, Float y,
                    Float pri, Float scale)
{
    NJS_SPRITE sprite;

    sprite.p.x = x;
    sprite.p.y = y;
    sprite.p.z = 0.0F;
    sprite.sx = scale;
    sprite.sy = scale;
    sprite.ang = 0;
    sprite.tlist = &adv;
    sprite.tanim = (NJS_TEXANIM *)table;
    njDrawSprite2D(
        &sprite, n, pri,
        (Uint32)(table[n].attr & (NJD_SPRITE_HFLIP | NJD_SPRITE_ALPHA)));
}

static void hud_cell_at(int n, Float x, Float y, Float pri)
{
    if (n < HUD_FIRST) {
        bt_cell(hud_head, n, x, y, pri, 1.0F);
    } else {
        bt_cell(hud, n - HUD_FIRST, x, y, pri, 1.0F);
    }
}

/* a caption cell (Battle's numbering) its top left at x, y */
static void caption_cell(int n, Float x, Float y)
{
    const NJS_TEXANIM *c = &hud[n - HUD_FIRST];

    bt_cell(hud, n - HUD_FIRST, x + c->cx, y + c->cy, -3.0F, 1.0F);
}

/* a caption of one or two cells side by side (second -1 for none),
 * centered on x 320 and y */
static void caption(int first, int second, Float y)
{
    Float w1 = hud[first - HUD_FIRST].sx;
    Float w2 = second >= 0 ? hud[second - HUD_FIRST].sx : 0.0F;
    Float x = 320.0F - (w1 + w2) * 0.5F;

    caption_cell(first, x, y - hud[first - HUD_FIRST].sy * 0.5F);
    if (second >= 0) {
        caption_cell(second, x + w1, y - hud[second - HUD_FIRST].sy * 0.5F);
    }
}

/* a flat bar: Battle draws its gauges from one-color patches of
 * ad_battle03 (fn_71_CF8, fn_71_1418), which these colors are */
static void bar(Float x0, Float y0, Float x1, Float y1, Uint32 color)
{
    NJS_POLYGON_VTX v[4];

    if (x1 <= x0) {
        return;
    }
    v[0].x = v[1].x = x0;
    v[2].x = v[3].x = x1;
    v[0].y = v[2].y = y0;
    v[1].y = v[3].y = y1;
    v[0].z = v[1].z = v[2].z = v[3].z = 2.0F;
    v[0].col = v[1].col = v[2].col = v[3].col = color;
    njDrawPolygon(v, 4, (color >> 24) != 0xff);
}

static Float share_of(Float share)
{
    return share < 0.0F ? 0.0F : share > 1.0F ? 1.0F : share;
}

#define HP_BACK 0x99000000 /* ad_battle03 (216..224, 40..56) */
#define HP_FILL 0xffffaa00 /* (90..94, 208..224) */
#define ZEAL_FILL 0xffff22cc /* (74..78, 208..224) */

/* Battle's match HUD at its own places: the plates and the TIME dial
 * (fn_71_764, fn_71_1A6C), the names (fn_71_345C), HP (fn_71_CF8), the
 * rounds won (fn_71_A3C), Zeal along the bottom (fn_71_1418) and the
 * captions (fn_71_2D84 FIGHT, fn_71_3178 MATCH OVER and TIME OUT at y 240;
 * fn_71_38F4 DRAW at 200; fn_71_3C4C GRAND CHAMPION at 180) */
void karate_hud_draw(const struct karate_hud *h)
{
    static const Float plates[6] = {14.0F,  24.0F,  268.0F,
                                    320.0F, 372.0F, 616.0F};
    static const Float zeal[7] = {20.0F,  29.0F,  267.0F, 288.0F,
                                  352.0F, 373.0F, 611.0F};
    static int blink;
    NJS_SPRITE sprite;
    Float x, y, share;
    int side, i, n;

    if (!loaded) {
        return;
    }
    blink++;
    for (i = 0; i < 6; i++) {
        hud_cell_at(1 + i, plates[i], 24.0F, -4.5F);
    }
    for (side = 0; side < 2; side++) {
        /* HP: the bar runs out from the middle */
        share = share_of(h->hp[side]);
        if (side == 0) {
            bar(36.0F, 46.0F, 261.0F, 62.0F, HP_BACK);
            bar(261.0F - 225.0F * share, 46.0F, 261.0F, 62.0F, HP_FILL);
            x = 25.0F;
        } else {
            bar(379.0F, 46.0F, 604.0F, 62.0F, HP_BACK);
            bar(379.0F, 46.0F, 379.0F + 225.0F * share, 62.0F, HP_FILL);
            x = 368.0F;
        }
        hud_cell_at(7, x, 41.0F, -3.0F);
        hud_cell_at(8, x + 16.0F, 41.0F, -3.0F);
        hud_cell_at(9, x + 16.0F + 215.0F, 41.0F, -3.0F);
        /* the name under it, Battle's 19.2 pixels; 2P's right-aligned */
        if (side == 0) {
            text(h->names[0], 33.0F, 67.0F, 19.2F / FONT_CELL, 0xffffffff);
        } else {
            text(h->names[1],
                 608.0F - text_width(h->names[1], 19.2F / FONT_CELL), 67.0F,
                 19.2F / FONT_CELL, 0xffffffff);
        }
        /* Zeal */
        share = share_of(h->zeal[side]);
        hud_cell_at(17, side == 0 ? 31.0F : 374.0F, 414.0F, -2.7F);
        if (side == 0) {
            bar(266.0F - 238.0F * share, 414.0F, 267.0F, 430.0F, ZEAL_FILL);
        } else {
            bar(373.0F, 414.0F, 375.0F + 238.0F * share, 430.0F, ZEAL_FILL);
        }
    }
    for (i = 0; i < 7; i++) {
        if (i == 1 || i == 5) {
            for (n = 0; n < 17; n++) {
                hud_cell_at(10 + i, zeal[i] + n * 14.0F, 410.0F, -2.4F);
            }
        } else {
            hud_cell_at(10 + i, zeal[i], 410.0F, -2.4F);
        }
    }
    hud_cell_at(18, 284.0F, 409.0F, -2.0F);
    /* the rounds of a tournament: those won, then the rest */
    if (h->round >= 0) {
        for (i = 0; i < 5; i++) {
            hud_cell_at(i < h->round ? 20 : 19, 31.0F + i * 28.0F, 83.0F,
                        -4.5F);
        }
    }
    /* the TIME dial; its last five seconds blink while the match runs */
    hud_cell_at(0, 276.0F, 29.0F, -4.4F);
    if (!(h->caption == KARATE_CAPTION_NONE && h->seconds < 6 &&
          blink % 20 < 10)) {
        n = h->seconds < 0 ? 0 : h->seconds > 99 ? 99 : h->seconds;
        sprite.p.y = 65.0F;
        sprite.p.z = 0.0F;
        sprite.sx = sprite.sy = 1.0F;
        sprite.ang = 0;
        sprite.tlist = &adv;
        sprite.tanim = (NJS_TEXANIM *)hud_digits;
        sprite.p.x = 296.0F;
        njDrawSprite2D(&sprite, n / 10, -3.4F, NJD_SPRITE_ALPHA);
        sprite.p.x = 317.0F;
        njDrawSprite2D(&sprite, n % 10, -3.4F, NJD_SPRITE_ALPHA);
    }
    switch (h->caption) {
    case KARATE_CAPTION_ROUND:
        /* the English captions (fn_71_2110): '1' to '3' BATTLE, SEMI
         * FINAL, FINAL */
        if (h->round < 3) {
            caption(22 + h->round, 25, 240.0F);
        } else if (h->round == 3) {
            caption(26, 27, 240.0F);
        } else {
            caption(27, -1, 240.0F);
        }
        break;
    case KARATE_CAPTION_FIGHT:
        caption(28, -1, 240.0F);
        break;
    case KARATE_CAPTION_TIME_OUT:
        caption(31, 32, 240.0F);
        break;
    case KARATE_CAPTION_MATCH_OVER:
        caption(29, 30, 240.0F);
        break;
    case KARATE_CAPTION_WIN:
    case KARATE_CAPTION_LOSE:
        /* fn_71_5974: WIN over one fighter, LOSE over the other (cells
         * centered on their points); a tournament's at y 150, the rival's
         * at 0.9, Interleague's at 180 */
        y = h->round >= 0 ? 150.0F : 180.0F;
        n = h->caption == KARATE_CAPTION_WIN;
        bt_cell(hud, (n ? 41 : 42) - HUD_FIRST, 160.0F, y, -10.0F, 1.0F);
        bt_cell(hud, (n ? 42 : 41) - HUD_FIRST, 480.0F, y, -10.0F,
                h->round >= 0 ? 0.9F : 1.0F);
        break;
    case KARATE_CAPTION_DRAW:
        caption(43, -1, 200.0F);
        break;
    case KARATE_CAPTION_CHAMPION:
        caption(44, -1, 180.0F);
        break;
    }
}

void karate_name_text(const struct chao_save *save, char *out)
{
    chao_name(save, out);
}
