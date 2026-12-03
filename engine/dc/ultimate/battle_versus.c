/* Battle's 2P stage select (battle_versus.h). Battle's own (advertiseD
 * mode 0x10, fn_90_1DF30) chooses a type, then the characters, then a tier
 * and a stage of its table; here the versus select's teams stand for the
 * characters, and this screen is its list of stages: the three types as
 * tabs (batadvPlayer's icons, BT_2P_ICONS.PRS), the type's tiers as rows
 * of its stages' pictures (battleB, BT_BATTLEB.PRS, on advertiseD's cells,
 * BT_2P_CELLS.PRS), the lit stage's name below. The table
 * (BT_2P_STAGES.PRS) is Battle's: tools/battle/assets.py */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "advertise/menu_util.h"
#include "advertise/menus.h"
#include "engine/dc/pvm.h"
#include "engine/dc/ultimate/battle_stage.h"
#include "engine/dc/ultimate/battle_versus.h"
#include "save/save.h"
#include "sound/sound.h"
#include "system/areas.h"
#include "system/game_state.h"
#include "system/loader.h"
#include "system/pad.h"
#include "system/text.h"

#define TYPES 3
#define TIERS 4
#define SLOTS 3
#define NO_STAGE (-1)
/* a table entry's fields */
enum { STAGE, PICTURE, NAME_JAPANESE, NAME_ENGLISH, FIELDS };

#define CELLS 117
#define TIER_JAPANESE_CELL 0 /* tier n's label, Japanese at 0 + n */
#define TIER_ENGLISH_CELL 4
#define CURSOR_CELL 114
#define SECRET_CELL 116
#define ART_TEXTURES 58
#define ICONS 4 /* race, hunt, shoot, and the tab's ring */
#define ICON_RING 3

/* where the screen lays its parts, in pixels; a cell draws from its top
 * left */
#define PICTURE_SCALE 0.6F
#define GRID_X 236.0F
#define GRID_Y 110.0F
#define SLOT_STEP 90.0F
#define TIER_STEP 80.0F
#define TIER_X 128.0F
#define TAB_X 240.0F
#define TAB_Y 26.0F
#define TAB_STEP 80.0F
#define NAME_Y 424.0F
#define PRIORITY (-300.0F)

/* the hero story's last stage and the dark story's open tier 3's first
 * and second stages, as Battle's own story bytes do (fn_90_1FCFC) */
#define LOCKED_TIER 3

/* the stage Battle's table holds that the port can't play: Cosmic Wall 2P,
 * whose land isn't found (ULTIMATE.md) */
#define UNPORTED_STAGE 53

static NJS_TEXANIM cells[CELLS];
static NJS_TEXANIM icon_cells[ICONS] = {
    {63, 63, 0, 0, 0, 0, 255, 255, 0, 0},
    {63, 63, 0, 0, 0, 0, 255, 255, 1, 0},
    {63, 63, 0, 0, 0, 0, 255, 255, 2, 0},
    {63, 63, 0, 0, 0, 0, 255, 255, 3, 0},
};
/* Battle's options page's NUMBER OF BATTLES row (battleB's 2P_option_en
 * and _jp, the row at v 207: its label, then its 1 and its 3), drawn alone
 * in the select's corner, X choosing */
#define OPTION_ENGLISH_TEXTURE 2
#define OPTION_JAPANESE_TEXTURE 3
enum { OPTION_LABEL, OPTION_ONE, OPTION_THREE, OPTION_CELLS };
static NJS_TEXANIM option_cells[2][OPTION_CELLS] = {
    {{180, 21, 0, 0, 0, 202, 180, 223, OPTION_JAPANESE_TEXTURE, 0},
     {20, 21, 0, 0, 186, 202, 206, 223, OPTION_JAPANESE_TEXTURE, 0},
     {24, 21, 0, 0, 218, 202, 242, 223, OPTION_JAPANESE_TEXTURE, 0}},
    {{180, 21, 0, 0, 0, 202, 180, 223, OPTION_ENGLISH_TEXTURE, 0},
     {20, 21, 0, 0, 186, 202, 206, 223, OPTION_ENGLISH_TEXTURE, 0},
     {24, 21, 0, 0, 218, 202, 242, 223, OPTION_ENGLISH_TEXTURE, 0}},
};
#define OPTION_X 14.0F
#define OPTION_Y 50.0F
#define OPTION_SCALE 0.8F
static Sint32 table[TYPES][TIERS][SLOTS][FIELDS];
static NJS_TEXNAME art_names[ART_TEXTURES];
static NJS_TEXLIST art = {art_names, ART_TEXTURES};
static NJS_TEXNAME icon_names[ICONS];
static NJS_TEXLIST icons = {icon_names, ICONS};
static Bool loaded;
static Bool shown;
/* the cursor, kept from one opening to the next, and across games in
 * battle_stage_select_cursor */
static int type, tier, slot;
static int battles = 1;

static Bool load_pvm(const char *file, NJS_TEXLIST *list)
{
    Sint32 size =
        loader_read_prs_buffer(file, WORK_AREA, WORK_AREA_END - WORK_AREA);

    return size >= 0 && texture_load_pvm_memory(WORK_AREA, (Uint32)size, list);
}

static Bool load_copy(const char *file, void *into, Uint32 size)
{
    void *data = loader_read_prs_alloc(file);

    if (data == NULL) {
        return FALSE;
    }
    memcpy(into, data, size);
    loader_free(data);
    return TRUE;
}

Bool battle_versus_load(void)
{
    if (loaded) {
        return TRUE;
    }
    if (!load_copy("BT_2P_CELLS.PRS", cells, sizeof(cells)) ||
        !load_copy("BT_2P_STAGES.PRS", table, sizeof(table))) {
        return FALSE;
    }
    if (!load_pvm("BT_BATTLEB.PRS", &art)) {
        return FALSE;
    }
    if (!load_pvm("BT_2P_ICONS.PRS", &icons)) {
        njReleaseTexture(&art);
        return FALSE;
    }
    loaded = TRUE;
    type = battle_stage_select_cursor()[0];
    tier = battle_stage_select_cursor()[1];
    slot = battle_stage_select_cursor()[2];
    battles = battle_stage_select_cursor()[3] + 1;
    return TRUE;
}

void battle_versus_show(Bool on)
{
    shown = on;
}

void battle_versus_release(void)
{
    shown = FALSE;
    if (loaded) {
        njReleaseTexture(&art);
        njReleaseTexture(&icons);
    }
    loaded = FALSE;
}

static int stage_at(int t, int r, int s)
{
    return table[t][r][s][STAGE];
}

/* whether the stage at (t, r, s) may be played */
static Bool open_at(int t, int r, int s)
{
    int stage = stage_at(t, r, s);

    if (stage == NO_STAGE || stage == UNPORTED_STAGE) {
        return FALSE;
    }
    if (r == LOCKED_TIER && s == 0) {
        return save_data.awards[SAVE_AWARD_HERO_STORY] != 0;
    }
    if (r == LOCKED_TIER && s == 1) {
        return save_data.awards[SAVE_AWARD_DARK_STORY] != 0;
    }
    return TRUE;
}

/* the nearest filled slot of the row to s, s first */
static int settle(int t, int r, int s)
{
    int i;

    for (i = 0; i < SLOTS; i++) {
        if (s - i >= 0 && stage_at(t, r, s - i) != NO_STAGE) {
            return s - i;
        }
        if (s + i < SLOTS && stage_at(t, r, s + i) != NO_STAGE) {
            return s + i;
        }
    }
    return 0;
}

int battle_versus_step(void)
{
    Uint32 press = pad_press_repeat[0] | pad_press_repeat[1];
    int s;

    if (press & PDD_DGT_TX) {
        battles = battles == 1 ? 3 : 1;
        battle_stage_select_cursor()[3] = (Sint8)(battles - 1);
        sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
    } else if (press & (PDD_DGT_TL | PDD_DGT_TR)) {
        type = (type + ((press & PDD_DGT_TR) ? 1 : TYPES - 1)) % TYPES;
        slot = settle(type, tier, slot);
        sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
    } else if ((press & PDD_DGT_KU) && tier > 0) {
        tier--;
        slot = settle(type, tier, slot);
        sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
    } else if ((press & PDD_DGT_KD) && tier < TIERS - 1) {
        tier++;
        slot = settle(type, tier, slot);
        sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
    } else if (press & (PDD_DGT_KL | PDD_DGT_KR)) {
        for (s = slot + ((press & PDD_DGT_KR) ? 1 : -1); s >= 0 && s < SLOTS;
             s += (press & PDD_DGT_KR) ? 1 : -1) {
            if (stage_at(type, tier, s) != NO_STAGE) {
                slot = s;
                sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
                break;
            }
        }
    } else if (press & pad_choose_buttons) {
        if (open_at(type, tier, slot)) {
            sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
            return BATTLE_VERSUS_CHOSEN;
        }
        sound_play(MENU_SOUND_REFUSED, NULL, 0, 0);
    } else if (press & pad_cancel_buttons) {
        sound_play(MENU_SOUND_BACK, NULL, 0, 0);
        return BATTLE_VERSUS_BACK;
    }
    return BATTLE_VERSUS_OPEN;
}

int battle_versus_battles(void)
{
    return battles;
}

int battle_versus_type(void)
{
    return type;
}

Bool battle_versus_showing(void)
{
    return loaded && shown;
}

void battle_versus_chosen(int *stage, int *chosen_type)
{
    battle_stage_select_cursor()[0] = (Sint8)type;
    battle_stage_select_cursor()[1] = (Sint8)tier;
    battle_stage_select_cursor()[2] = (Sint8)slot;
    battle_stage_select_cursor()[3] = (Sint8)(battles - 1);
    *stage = stage_at(type, tier, slot);
    *chosen_type = type;
}

static void draw_cell(NJS_TEXLIST *tlist, NJS_TEXANIM *tanim, int index,
                      Float x, Float y, Float scale, Float bright)
{
    NJS_SPRITE sprite;

    sprite.p.x = x;
    sprite.p.y = y;
    sprite.p.z = 0.0F;
    sprite.sx = scale;
    sprite.sy = scale;
    sprite.ang = 0;
    sprite.tlist = tlist;
    sprite.tanim = tanim;
    menu_tint_begin(1.0F, bright, bright, bright);
    njDrawSprite2D(&sprite, index, PRIORITY,
                   NJD_SPRITE_ALPHA | NJD_SPRITE_SCALE | NJD_SPRITE_COLOR);
    menu_tint_end();
}

/* the cursor's frame and the tab's ring are opaque, black inside: added to
 * what is under them, as Battle draws them */
static void draw_added(NJS_TEXLIST *tlist, NJS_TEXANIM *tanim, int index,
                       Float x, Float y, Float scale)
{
    njColorBlendingMode(NJD_SOURCE_COLOR, NJD_COLOR_BLENDING_SRCALPHA);
    njColorBlendingMode(NJD_DESTINATION_COLOR, NJD_COLOR_BLENDING_ONE);
    draw_cell(tlist, tanim, index, x, y, scale, 1.0F);
    njColorBlendingMode(NJD_SOURCE_COLOR, NJD_COLOR_BLENDING_SRCALPHA);
    njColorBlendingMode(NJD_DESTINATION_COLOR, NJD_COLOR_BLENDING_INVSRCALPHA);
}

void battle_versus_draw(void)
{
    Bool english = game_state.text_language != TEXT_JAPANESE;
    Float size = (cells[CURSOR_CELL].sx + 1) * PICTURE_SCALE;
    int t, r, s, stage;
    Float x, y;

    if (!loaded || !shown) {
        return;
    }
    /* the types' tabs, the chosen one ringed */
    for (t = 0; t < TYPES; t++) {
        x = TAB_X + t * TAB_STEP;
        draw_cell(&icons, icon_cells, t, x, TAB_Y, 1.0F,
                  t == type ? 1.0F : 0.45F);
        if (t == type) {
            draw_added(&icons, icon_cells, ICON_RING, x, TAB_Y, 1.0F);
        }
    }
    /* the type's tiers: a label, then its stages' pictures */
    for (r = 0; r < TIERS; r++) {
        y = GRID_Y + r * TIER_STEP;
        draw_cell(
            &art, cells, (english ? TIER_ENGLISH_CELL : TIER_JAPANESE_CELL) + r,
            TIER_X - size * 0.5F, y, PICTURE_SCALE, r == tier ? 1.0F : 0.6F);
        for (s = 0; s < SLOTS; s++) {
            stage = stage_at(type, r, s);
            if (stage == NO_STAGE) {
                continue;
            }
            x = GRID_X + s * SLOT_STEP;
            draw_cell(
                &art, cells,
                open_at(type, r, s) ? table[type][r][s][PICTURE] : SECRET_CELL,
                x, y, PICTURE_SCALE, r == tier && s == slot ? 1.0F : 0.6F);
            if (r == tier && s == slot) {
                draw_added(&art, cells, CURSOR_CELL, x, y, PICTURE_SCALE);
            }
        }
    }
    /* the number of battles, the chosen count lit */
    draw_cell(&art, option_cells[english], OPTION_LABEL, OPTION_X, OPTION_Y,
              OPTION_SCALE, 1.0F);
    draw_cell(&art, option_cells[english], OPTION_ONE,
              OPTION_X + 186.0F * OPTION_SCALE, OPTION_Y, OPTION_SCALE,
              battles == 1 ? 1.0F : 0.2F);
    draw_cell(&art, option_cells[english], OPTION_THREE,
              OPTION_X + 218.0F * OPTION_SCALE, OPTION_Y, OPTION_SCALE,
              battles == 3 ? 1.0F : 0.2F);
    /* the lit stage's name, where it is open */
    if (open_at(type, tier, slot)) {
        r = table[type][tier][slot][english ? NAME_ENGLISH : NAME_JAPANESE];
        draw_cell(&art, cells, r, (640.0F - (cells[r].sx + 1)) * 0.5F, NAME_Y,
                  1.0F, 1.0F);
    }
}
