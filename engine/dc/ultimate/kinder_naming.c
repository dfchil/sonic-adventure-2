/* Battle's name entry, where a player names their Chao themselves in the
 * Fortune-Telling House (ULTIMATE.md, step 4): Battle's ChaoStgKinder
 * fn_73_95E8 (its input) and fn_73_9B88 (its draw), on Battle's window art
 * (AL_BT_KINDER_AD_TEX) and layout (BT_KINDER_NAMING.PRS, from the disc),
 * its letters in the Dreamcast's own Chao font */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "advertise/menus.h"
#include "chao/garden.h"
#include "chaostgkinder/messages.h"
#include "engine/dc/ultimate/kinder_naming.h"
#include "sound/sound.h"
#include "system/game_state.h"
#include "system/loader.h"
#include "system/pad.h"
#include "system/task.h"
#include "system/text.h"
#include "system/texture.h"

/* the layout file: the Chao alphabet's 15 rows of 16, then the sprite
 * lists, each sprite x0, x1, y0, y1, u0, u1, v0, v1 (the uvs in 4096ths), at
 * these offsets (Battle's lbl_73_rodata_ less 0x14c8) */
#define ROWS 15
#define COLUMNS 16
#define FRAME 0x100 /* 48 sprites */
#define BAR 0x400 /* 4, tiled 20 across */
#define SIDE 0x440 /* 2, tiled 12 down */
#define FIELD 0x460 /* 1, tiled 16 by 15 */
#define TITLE 0x470 /* 3, in the language's letters */
#define BACK_KEY 0x4a0 /* 4, and lit at 0x4e0 */
#define FORWARD_KEY 0x520 /* 4, and lit at 0x560 */
#define OK_KEY 0x5a0 /* 4, and lit at 0x5e0 */
#define CANCEL_KEY 0x620 /* 3, and lit at 0x660 */
#define CANCEL_TEXT 0x650 /* 1, and lit at 0x690 */
#define LAYOUT_SIZE 0x6a0

/* the window's textures, as Battle's fn_8011BCF4 numbers them */
#define FRAME_TEXTURE 1
#define JAPANESE_LETTERS 4
#define ENGLISH_LETTERS 5
#define AD_TEXTURES 20

#define NAME_MOST 7
#define BLINK 0x28 /* the cursor's blink, of which it shows 0x14 steps */
#define CELL 22 /* a key's pitch on the screen */
/* the keys at the right of the grid: column 16 is back, 17 forward, and
 * key 1 OK and key 2 cancel there */
#define BACK_COLUMN 16
#define FORWARD_COLUMN 17
/* njDrawQuadTexture's depth: nearer the larger (the banner draws at 0.3) */
#define DEPTH 0.5F
#define WHITE 0xffffffff
#define YELLOW 0xffffff00
/* the name in its white field: the Dreamcast's Chao font is white, Battle's
 * dark */
#define INK 0xff302020

static NJS_TEXNAME ad_names[AD_TEXTURES];
static NJS_TEXLIST ad_texlist = {ad_names, AD_TEXTURES};
static Uint8 *layout;

static struct naming {
    Bool open;
    int result; /* KINDER_NAMING_ once it closes */
    Sint8 cursor; /* where the next letter goes */
    Sint8 length;
    Sint16 key; /* the side key (0 back/forward, 1 OK, 2 cancel) */
    Sint16 row, column;
    Sint16 blink, caret_blink;
    char name[NAME_MOST + 1];
} naming;

/* the name, shown in the field by the Kindergarten's own label (the Chao
 * font draws white, and Battle's field is white): its text, its task, and
 * whether the name changed since */
static char shown[NAME_MOST + 1];
static struct task *label;
static struct task *owner;
static Bool changed;

Bool kinder_naming_load(void)
{
    layout = loader_read_prs_alloc("BT_KINDER_NAMING.PRS");
    if (layout == NULL) {
        return FALSE;
    }
    texture_load_pvm("AL_BT_KINDER_AD_TEX", &ad_texlist);
    return TRUE;
}

void kinder_naming_release(void)
{
    /* the label is the room task's child, and goes with it */
    label = NULL;
    owner = NULL;
    if (layout != NULL) {
        njReleaseTexture(&ad_texlist);
        loader_free(layout);
        layout = NULL;
    }
    naming.open = FALSE;
}

void kinder_naming_open(struct task *parent, const char *start)
{
    owner = parent;
    changed = TRUE;
    memset(&naming, 0, sizeof(naming));
    strncpy(naming.name, start, NAME_MOST);
    naming.open = TRUE;
    naming.result = KINDER_NAMING_OPEN;
    naming.cursor = naming.length = (Sint8)strlen(naming.name);
    naming.key = 2;
    naming.row = 7;
    naming.column = BACK_COLUMN;
}

const char *kinder_naming_name(void)
{
    return naming.name;
}

static void cursor_sound(void)
{
    naming.blink = 0;
    sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
}

/* the voiced and half-voiced marks on the last kana, as fn_73_95E8 adds
 * them: TRUE where they took */
static Bool mark(Uint8 key)
{
    Sint8 *last;

    if (naming.cursor <= 0) {
        return FALSE;
    }
    last = (Sint8 *)&naming.name[naming.cursor - 1];
    if (key == 0xf0) {
        switch (*last) {
        case -0x32:
        case -0x2f:
        case -0x2c:
        case -0x29:
        case -0x26:
            *last += 2;
            return TRUE;
        }
        return FALSE;
    }
    switch (*last) {
    case -0x5b:
        *last = -2;
        return TRUE;
    case -0x3e:
        *last = -0x3c;
        return TRUE;
    case -0x56:
    case -0x54:
    case -0x52:
    case -0x50:
    case -0x4e:
    case -0x4c:
    case -0x4a:
    case -0x48:
    case -0x46:
    case -0x44:
    case -0x42:
    case -0x40:
    case -0x3b:
    case -0x39:
    case -0x32:
    case -0x2f:
    case -0x2c:
    case -0x29:
    case -0x26:
        *last += 1;
        return TRUE;
    }
    return FALSE;
}

static void press_key(void)
{
    Bool took = TRUE;
    Uint8 key;

    if (naming.column < COLUMNS) {
        key = layout[naming.row * COLUMNS + naming.column];
        if (key == 0xf0 || key == 0xef) {
            took = mark(key);
        } else if (naming.cursor < NAME_MOST) {
            naming.name[naming.cursor++] = (char)key;
            if (naming.length < naming.cursor) {
                naming.length = naming.cursor;
            }
        }
    } else if (naming.key == 1) {
        /* OK: the trailing blanks go, and an empty name is a cancel */
        while (naming.length > 0 && naming.name[naming.length - 1] == '_') {
            naming.length--;
        }
        naming.name[naming.length] = '\0';
        naming.result =
            naming.length == 0 ? KINDER_NAMING_CANCEL : KINDER_NAMING_OK;
        naming.open = FALSE;
    } else if (naming.key == 2) {
        naming.result = KINDER_NAMING_CANCEL;
        naming.open = FALSE;
    } else if (naming.column == BACK_COLUMN) {
        if (naming.cursor > 0) {
            naming.cursor--;
            naming.caret_blink = 0;
        }
    } else if (naming.cursor < NAME_MOST) {
        naming.cursor++;
        while (naming.length < naming.cursor) {
            naming.name[naming.length++] = '_';
        }
        naming.caret_blink = 0;
    }
    sound_play(took ? SOUND_CHOOSE_ID : MENU_SOUND_BACK, NULL, 0, 0);
}

/* the name's label, made again whenever the name changes */
static void show_name(void)
{
    static const struct kinder_message_label field = {
        -1,         KINDER_MESSAGE_LABEL_LITERAL | KINDER_MESSAGE_LABEL_CENTER,
        0,          0xff302020,
        0xff302020, 0,
        NULL,       {510.0F, 112.0F, 0.6F},
        1.0F,       150.0F,
        NULL};
    struct kinder_message_label text = field;
    int i;

    for (i = 0; i < naming.length && naming.name[i] != '\0'; i++) {
        shown[i] =
            naming.name[i] == '_' ? ' ' : (char)((Uint8)naming.name[i] + 0x20);
    }
    shown[i] = '\0';
    if (label != NULL) {
        task_kill(label);
        label = NULL;
    }
    if (owner != NULL && naming.open && i > 0) {
        text.text = shown;
        label = kinder_message_label_create(owner, &text);
    }
}

int kinder_naming_step(void)
{
    Uint32 press = pad_press_repeat[0];
    int i;
    char before[NAME_MOST + 1];

    if (!naming.open) {
        if (label != NULL) {
            task_kill(label);
            label = NULL;
        }
        return naming.result;
    }
    memcpy(before, naming.name, sizeof(before));
    if (++naming.blink == BLINK) {
        naming.blink = 0;
    }
    if (++naming.caret_blink == BLINK) {
        naming.caret_blink = 0;
    }
    if (press & PDD_DGT_KU) {
        if (naming.column < COLUMNS) {
            naming.row = naming.row == 0 ? ROWS - 1 : naming.row - 1;
        } else {
            naming.key = naming.key == 0 ? 2 : naming.key - 1;
        }
        cursor_sound();
    }
    if (press & PDD_DGT_KD) {
        if (naming.column < COLUMNS) {
            naming.row = naming.row == ROWS - 1 ? 0 : naming.row + 1;
        } else {
            naming.key = naming.key == 2 ? 0 : naming.key + 1;
        }
        cursor_sound();
    }
    if (press & PDD_DGT_KL) {
        naming.column = naming.column == 0 ? FORWARD_COLUMN : naming.column - 1;
        if (naming.column == BACK_COLUMN && naming.key != 0) {
            naming.column = COLUMNS - 1;
        }
        cursor_sound();
    }
    if (press & PDD_DGT_KR) {
        naming.column = naming.column == FORWARD_COLUMN ? 0 : naming.column + 1;
        if (naming.column == FORWARD_COLUMN && naming.key != 0) {
            naming.column = 0;
        }
        cursor_sound();
    }
    if (press & pad_choose_buttons) {
        press_key();
    } else if (press & pad_cancel_buttons) {
        /* B deletes the letter before the cursor */
        if (naming.cursor > 0) {
            naming.cursor--;
        }
        if (naming.length < 1) {
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
        } else {
            naming.length--;
            for (i = naming.cursor; i < naming.length; i++) {
                naming.name[i] = naming.name[i + 1];
            }
            naming.name[naming.length] = '\0';
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
        }
    }
    if (changed || memcmp(before, naming.name, sizeof(before)) != 0 ||
        !naming.open) {
        changed = FALSE;
        show_name();
    }
    return naming.result;
}

/* a Battle sprite: x0, x1, y0, y1, u0, u1, v0, v1 */
static void sprite(const Sint16 *s, Float dx, Float dy)
{
    NJS_QUAD_TEXTURE q;

    q.x1 = s[0] + dx;
    q.x2 = s[1] + dx;
    q.y1 = s[2] + dy;
    q.y2 = s[3] + dy;
    q.u1 = s[4] / 4096.0F;
    q.u2 = s[5] / 4096.0F;
    q.v1 = s[6] / 4096.0F;
    q.v2 = s[7] / 4096.0F;
    njDrawQuadTexture(&q, DEPTH);
}

/* count sprites of the list at offset, each tiled across by down, as
 * fn_73_F81C and fn_73_F9C4 draw them */
static void sprites(int offset, int count, int across, int down)
{
    const Sint16 *s = (const Sint16 *)(layout + offset);
    int i, x, y;

    for (i = 0; i < count; i++, s += 8) {
        for (y = 0; y < down; y++) {
            for (x = 0; x < across; x++) {
                sprite(s, (Float)(x * (s[1] - s[0])),
                       (Float)(y * (s[3] - s[2])));
            }
        }
    }
}

static void rect(int x0, int x1, int y0, int y1, Uint32 color)
{
    Sint16 s[8];

    s[0] = (Sint16)x0;
    s[1] = (Sint16)x1;
    s[2] = (Sint16)y0;
    s[3] = (Sint16)y1;
    s[4] = s[5] = 0x488;
    s[6] = s[7] = 0x588;
    njSetQuadTexture(FRAME_TEXTURE, color);
    sprite(s, 0.0F, 0.0F);
}

/* a letter in the Dreamcast's Chao font (16 by 16 glyphs, by byte) */
static void glyph(Uint8 code, int x, int y, Uint32 color)
{
    NJS_QUAD_TEXTURE q;

    if (code == 0 || code == '_' || code == 0xff) {
        return;
    }
    q.x1 = (Float)x;
    q.x2 = (Float)(x + CELL);
    q.y1 = (Float)y;
    q.y2 = (Float)(y + CELL);
    q.u1 = (code % 16) / 16.0F;
    q.u2 = q.u1 + 1.0F / 16.0F;
    q.v1 = (code >> 4) / 16.0F;
    q.v2 = q.v1 + 1.0F / 16.0F;
    /* the color takes with the texture, as the banner sets it */
    njSetQuadTexture(0, color);
    njDrawQuadTexture(&q, DEPTH + 0.01F);
}

static void big_glyph(Uint8 code, int x, int y)
{
    NJS_QUAD_TEXTURE q;

    if (code == 0 || code == '_' || code == 0xff) {
        return;
    }
    q.x1 = (Float)x;
    q.x2 = (Float)(x + CELL + 8);
    q.y1 = (Float)y;
    q.y2 = (Float)(y + CELL + 8);
    q.u1 = (code % 16) / 16.0F;
    q.u2 = q.u1 + 1.0F / 16.0F;
    q.v1 = (code >> 4) / 16.0F;
    q.v2 = q.v1 + 1.0F / 16.0F;
    njDrawQuadTexture(&q, DEPTH + 0.02F);
}

void kinder_naming_draw(void)
{
    Bool blink = naming.blink < BLINK / 2;
    Bool side = naming.column >= COLUMNS;
    int letters = game_state.text_language == TEXT_JAPANESE ? JAPANESE_LETTERS
                                                            : ENGLISH_LETTERS;
    int row, column, i;

    if (!naming.open || layout == NULL) {
        return;
    }
    njSetTexture(&ad_texlist);
    njQuadTextureStart(TRUE);
    njSetQuadTexture(FRAME_TEXTURE, WHITE);
    sprites(FRAME, 48, 1, 1);
    sprites(BAR, 4, 20, 1);
    sprites(SIDE, 2, 1, 12);
    sprites(FIELD, 1, 16, 15);
    njSetQuadTexture(letters, WHITE);
    sprites(TITLE, 3, 1, 1);
    njSetQuadTexture(FRAME_TEXTURE, WHITE);
    if (blink && !side) {
        rect(naming.column * CELL + 0x39, naming.column * CELL + 0x4e,
             naming.row * CELL + 0x4c, naming.row * CELL + 0x61, WHITE);
        njSetQuadTexture(FRAME_TEXTURE, WHITE);
    }
    sprites(blink && naming.column == BACK_COLUMN && naming.key == 0
                ? BACK_KEY + 0x40
                : BACK_KEY,
            4, 1, 1);
    sprites(blink && naming.column == FORWARD_COLUMN && naming.key == 0
                ? FORWARD_KEY + 0x40
                : FORWARD_KEY,
            4, 1, 1);
    sprites(blink && side && naming.key == 1 ? OK_KEY + 0x40 : OK_KEY, 4, 1, 1);
    sprites(blink && side && naming.key == 2 ? CANCEL_KEY + 0x40 : CANCEL_KEY,
            3, 1, 1);
    njSetQuadTexture(letters, WHITE);
    sprites(blink && side && naming.key == 2 ? CANCEL_TEXT + 0x40 : CANCEL_TEXT,
            1, 1, 1);
    njQuadTextureEnd();
    /* the alphabet and the name, in the Chao font */
    njSetTexture(&chao_common_texlist);
    njQuadTextureStart(TRUE);
    njSetQuadTexture(0, WHITE);
    for (row = 0; row < ROWS; row++) {
        for (column = 0; column < COLUMNS; column++) {
            if (row == naming.row && column == naming.column && blink) {
                continue; /* drawn larger below */
            }
            glyph(layout[row * COLUMNS + column], 0x39 + column * CELL,
                  0x4c + row * CELL, WHITE);
        }
    }
    if (!side && blink) {
        /* the key the cursor is on, a size larger, as Battle lights it */
        big_glyph(layout[naming.row * COLUMNS + naming.column],
                  0x39 + naming.column * CELL - 4,
                  0x4c + naming.row * CELL - 4);
    }
    (void)i;
    njQuadTextureEnd();
    if (naming.caret_blink < BLINK / 2) {
        njSetTexture(&ad_texlist);
        njQuadTextureStart(TRUE);
        njSetQuadTexture(FRAME_TEXTURE, WHITE);
        rect(0x1af + naming.cursor * CELL, 0x1b3 + naming.cursor * CELL, 0x82,
             0x9c, WHITE);
        njQuadTextureEnd();
    }
}
