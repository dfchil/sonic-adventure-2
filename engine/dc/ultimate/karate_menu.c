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
#define FONT_TEXTURE 1  /* ad_22ascii */
#define FONT_CELL 22
#define FONT_COLUMNS 23

/* the cells (lbl_71_data_1980) */
enum {
    CELL_TITLE = 2, CELL_SCROLL_LEFT = 1, CELL_SCROLL_RIGHT = 4,
    CELL_SELECT = 5, CELL_MODE = 6, CELL_CHAO = 7, CELL_LEVEL = 8,
    CELL_A = 9, CELL_B = 10, CELL_OK = 11, CELL_CANCEL = 12,
    CELL_TOURNAMENT = 13, CELL_INTERLEAGUE = 14, CELL_QUIT = 20,
    CELL_PLAIN = 21, CELL_LIT = 24, CELL_BEGINNER = 27, CELL_GO_BACK = 34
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
#define ROWS_TOP 176.0F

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
    int screen;      /* an enum karate_screen */
    int cursor;
    int mode;        /* KARATE_MODE_ */
    int level;
    int best_rank;   /* the chosen Chao's: Super opens at 15 */
    int garden;      /* the chooser's garden, CHAO_AREA_NEUTRAL to DARK */
    int picker;      /* whose turn in 2P: 0, then 1 */
    struct chao_save *list[CHAO_SAVE_SLOTS];
    int count;
    struct chao_save *chosen[2];
} menu;

static Bool load_pvm(const char *file, NJS_TEXLIST *list)
{
    Sint32 size = loader_read_prs_buffer(file, WORK_AREA, WORK_AREA_END - WORK_AREA);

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
                      ? "AL_BT_KARATE_ADV_J.PRS" : "AL_BT_KARATE_ADV_E.PRS", &adv)) {
        return FALSE;
    }
    if (!load_pvm("AL_BT_TEX_COMMON.PRS", &font)) {
        njReleaseTexture(&adv);
        return FALSE;
    }
    strcpy(path, "MSGCHAOKARATE");
    strcat(path, game_state.text_language == TEXT_JAPANESE ? "_J"
                 : game_state.text_language == TEXT_FRENCH ? "_F"
                 : game_state.text_language == TEXT_GERMAN ? "_G"
                 : game_state.text_language == TEXT_SPANISH ? "_S" : "_E");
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
            menu.mode = menu.cursor == 0 ? KARATE_MODE_TOURNAMENT : KARATE_MODE_INTERLEAGUE;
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
        } else if ((pad_press_repeat[pad] & pad_choose_buttons) && menu.count > 0) {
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
                                  ? record->level : 0;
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
        move(&menu.cursor, levels_open(), 0);
        if (pad_press_repeat[0] & pad_choose_buttons) {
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

static void row(int index, int label, Float y)
{
    frame(menu.cursor == index ? CELL_LIT : CELL_PLAIN, 320.0F, y, 300.0F);
    centered(label, 320.0F, y);
}

void karate_menu_draw(void)
{
    static const char *gardens[] = {"", "CHAO GARDEN", "HERO GARDEN", "DARK GARDEN"};
    char name[8];
    const char *help = "";
    int i, header = CELL_MODE;

    if (!loaded) {
        return;
    }
    /* the title between its scrolls, and SELECT and the screen's word */
    centered(CELL_TITLE, 320.0F, 56.0F);
    centered(CELL_SCROLL_LEFT, 176.0F, 56.0F);
    centered(CELL_SCROLL_RIGHT, 464.0F, 56.0F);
    switch (menu.screen) {
    case KARATE_SCREEN_MODE:
        header = CELL_MODE;
        row(0, CELL_TOURNAMENT, ROWS_TOP);
        row(1, CELL_INTERLEAGUE, ROWS_TOP + ROW_PITCH);
        row(2, CELL_QUIT, ROWS_TOP + 2 * ROW_PITCH);
        help = line(menu.cursor == 0 ? LINE_TOURNAMENT_HELP
                    : menu.cursor == 1 ? LINE_INTERLEAGUE_HELP : LINE_QUIT_HELP);
        break;
    case KARATE_SCREEN_LEVEL:
        header = CELL_LEVEL;
        for (i = 0; i < levels_open(); i++) {
            row(i, CELL_BEGINNER + i, ROWS_TOP + i * ROW_PITCH);
        }
        help = line(LINE_SELECT_LEVEL);
        break;
    case KARATE_SCREEN_CHAO:
        header = CELL_CHAO;
        text(gardens[menu.garden], 320.0F - text_width(gardens[menu.garden], 0.9F) * 0.5F,
             140.0F, 0.9F, 0xffffff80);
        if (menu.mode == KARATE_MODE_INTERLEAGUE) {
            text(menu.picker == 0 ? "1P" : "2P", 120.0F, 140.0F, 0.9F, 0xffff6060);
        }
        for (i = 0; i < menu.count && i < 6; i++) {
            int at = menu.cursor < 6 ? i : menu.cursor - 5 + i;

            chao_name(menu.list[at], name);
            frame(at == menu.cursor ? CELL_LIT : CELL_PLAIN, 320.0F,
                  ROWS_TOP + 10.0F + i * 40.0F, 220.0F);
            /* 2P's list greys 1P's Chao, which it can't take */
            text(name, 320.0F - text_width(name, 0.8F) * 0.5F,
                 ROWS_TOP + 10.0F + i * 40.0F - 9.0F, 0.8F,
                 menu.picker == 1 && menu.list[at] == menu.chosen[0] ? 0x80303030
                                                                     : 0xff303030);
        }
        help = line(LINE_SELECT_CHAO);
        break;
    }
    cell(CELL_SELECT, 200.0F, 100.0F, 1.0F);
    cell(header, 330.0F, 100.0F, 1.0F);
    text(help, 320.0F - text_width(help, 0.6F) * 0.5F, 372.0F, 0.6F, 0xffffffff);
    /* A Ok, B Cancel */
    cell(CELL_A, 200.0F, 420.0F, 1.0F);
    cell(CELL_OK, 228.0F, 422.0F, 1.0F);
    cell(CELL_B, 340.0F, 420.0F, 1.0F);
    cell(CELL_CANCEL, 368.0F, 422.0F, 1.0F);
}

/* a match art cell (lbl_71_data_CA8) with its top left at x, y */
static void hud_cell(int index, Float x, Float y, Float scale)
{
    NJS_SPRITE sprite;

    /* njDrawSprite2D puts the cell's own point (cx, cy) at p */
    sprite.p.x = x + hud[index].cx * scale;
    sprite.p.y = y + hud[index].cy;
    sprite.p.z = 0.0F;
    sprite.sx = scale;
    sprite.sy = 1.0F;
    sprite.ang = 0;
    sprite.tlist = &adv;
    sprite.tanim = hud;
    njDrawSprite2D(&sprite, index, PRIORITY, NJD_SPRITE_ALPHA);
}

static Float hud_width(int index)
{
    return hud[index].sx;
}

/* a caption of one or two cells side by side (second -1 for none),
 * centered at y */
static void caption(int first, int second, Float y)
{
    Float width = hud_width(first) + (second >= 0 ? hud_width(second) : 0.0F);
    Float x = 320.0F - width * 0.5F;

    hud_cell(first, x, y - hud[first].sy * 0.5F, 1.0F);
    if (second >= 0) {
        hud_cell(second, x + hud_width(first), y - hud[second].sy * 0.5F, 1.0F);
    }
}

/* a gauge: its frame of three cells and its fill in color, share full */
static void gauge(int first, Float x, Float y, Float width, Float share,
                  Uint32 color)
{
    NJS_POLYGON_VTX v[4];
    Float left = hud_width(first), right = hud_width(first + 2);
    Float height = hud[first + 1].sy;

    if (share < 0.0F) {
        share = 0.0F;
    } else if (share > 1.0F) {
        share = 1.0F;
    }
    v[0].x = v[1].x = x + left;
    v[2].x = v[3].x = x + left + (width - left - right) * share;
    v[0].y = v[2].y = y + height * 0.25F;
    v[1].y = v[3].y = y + height * 0.75F;
    v[0].z = v[1].z = v[2].z = v[3].z = 2.0F;
    v[0].col = v[1].col = v[2].col = v[3].col = color;
    njDrawPolygon(v, 4, 0);
    hud_cell(first, x, y, 1.0F);
    hud_cell(first + 1, x + left, y, (width - left - right) / hud_width(first + 1));
    hud_cell(first + 2, x + width - right, y, 1.0F);
}

void karate_hud_draw(const struct karate_hud *h)
{
    char digits[4];
    int side;
    Float x;

    if (!loaded) {
        return;
    }
    for (side = 0; side < 2; side++) {
        x = side == 0 ? 24.0F : 336.0F;
        text(h->names[side], x + 8.0F, 22.0F, 0.8F, 0xffffffff);
        /* HP over Zeal */
        gauge(3, x, 44.0F, 280.0F, h->hp[side], 0xff30e050);
        hud_cell(14, x, 66.0F, 1.0F);
        gauge(6, x + hud_width(14) + 4.0F, 64.0F, 200.0F, h->zeal[side], 0xffffb000);
    }
    /* the seconds, between them */
    digits[0] = (char)('0' + (h->seconds / 10) % 10);
    digits[1] = (char)('0' + h->seconds % 10);
    digits[2] = '\0';
    text(digits, 320.0F - text_width(digits, 1.2F) * 0.5F, 30.0F, 1.2F, 0xffffffff);
    switch (h->caption) {
    case KARATE_CAPTION_ROUND:
        if (h->round < 3) {
            caption(18 + h->round, 32, 200.0F);   /* '1' to '3' BATTLE */
        } else if (h->round == 3) {
            caption(22, 23, 200.0F);              /* SEMI FINAL */
        } else {
            caption(23, -1, 200.0F);              /* FINAL */
        }
        break;
    case KARATE_CAPTION_FIGHT:
        caption(24, -1, 200.0F);
        break;
    case KARATE_CAPTION_TIME_OUT:
        caption(27, 28, 200.0F);
        break;
    case KARATE_CAPTION_MATCH_OVER:
        caption(25, 26, 200.0F);
        break;
    case KARATE_CAPTION_WIN:
        caption(37, -1, 200.0F);
        break;
    case KARATE_CAPTION_LOSE:
        caption(38, -1, 200.0F);
        break;
    case KARATE_CAPTION_DRAW:
        caption(39, -1, 200.0F);
        break;
    case KARATE_CAPTION_CHAMPION:
        caption(40, -1, 200.0F);
        break;
    }
}

void karate_name_text(const struct chao_save *save, char *out)
{
    chao_name(save, out);
}
