/* the leaderboard's screen: the PC's lbscreen (lbscreen_step 0x40f520,
 * lbscreen_draw 0x40fab0) with two modes, Overall and My Score, on the 360's
 * art (tools/x360/assets.py: LB_UI.PRS, LB_TEXT_<J|E|F|S|G>.PRS,
 * LB_CELLS.BIN). Its archives load through the heap, never a stage's area,
 * and names draw in the leaderboard's own font, so the screen opens as well
 * over a paused stage */
#include <ninja.h>
#include <shinobi.h>
#include <sg_xpt.h>
#include <stdio.h>
#include <string.h>

#include "advertise/menus.h"
#include "engine/dc/online/online.h"
#include "engine/dc/ultimate/lboard/blob.h"
#include "save/save.h"
#include "sound/sound.h"
#include "system/game_state.h"
#include "system/loader.h"
#include "system/pad.h"
#include "system/text.h"
#include "system/texture.h"

enum state {
    CLOSED = -1,
    OPENING = 0, /* the session's welcome and the upload awaited */
    ASK = 3, /* a query to send */
    ASKED = 4, /* its page awaited */
    LIST = 7, /* a page shown */
    MESSAGE = 8, /* no players, or not ranked */
    BUSY = 9 /* no server */
};
enum mode { OVERALL, MY_SCORE };

#define OPEN_FRAMES 1800 /* the welcome and the uploads, at most */
#define PAGE_FRAMES 600 /* a page's answer, at most */

/* LB_CELLS.BIN's cells, in order (tools/x360/assets.py) */
enum cell {
    ARROW_LEFT,
    ARROW_RIGHT,
    TITLE_BAR,
    CURSOR_BAR,
    TITLE,
    TAB_OVERALL,
    TAB_FRIENDS,
    TAB_MY_SCORE,
    ENTRIES,
    HEAD_RANK,
    HEAD_NAME,
    HEAD_TIME,
    HEAD_SCORE,
    FIRST_BOARD,
    LOADING = FIRST_BOARD + LB_BOARDS,
    NO_PLAYERS,
    NOT_RANKED,
    NO_FRIENDS,
    SERVER_BUSY,
    PROMPT_BACK,
    PROMPT_FILTER,
    CELLS
};
#define UI_TEXTURES 3
/* the text archive: its 512 x 512 pages (the text, then the messages), and
 * last the 256 x 64 prompts; LB_CELLS.BIN's highest text texture sets the
 * count (tools/x360/assets.py Pages: no 1024 x 1024 texture, which the
 * menus' fragmented VRAM refused) */
#define TEXT_TEXTURES 8
static const Sint16 ui_sizes[UI_TEXTURES][2] = {
    {512, 512}, {512, 128}, {256, 64}};
static const Sint16 page_size[2] = {512, 512};
static const Sint16 prompt_size[2] = {256, 64};
static const char *const text_files[TEXT_LANGUAGES] = {
    "LB_TEXT_J.PRS", "LB_TEXT_E.PRS", "LB_TEXT_F.PRS", "LB_TEXT_S.PRS",
    "LB_TEXT_G.PRS"};
/* the prompts' x by language: B Back, X Change Filter (the PC's 0xc77790) */
static const Sint16 prompt_x[TEXT_LANGUAGES][2] = {
    {484, 284}, {484, 280}, {466, 270}, {478, 270}, {463, 265}};
/* the loading line's width by language, the PC sheet's texels before its
 * dots */
static const Sint16 loading_base[TEXT_LANGUAGES] = {142, 142, 200, 164, 107};

/* the font (lb_font, the PC's 0x8aea30 halved): 0-9, ':', A-Z; u0, v0, u1,
 * v1 in the 512 x 128 sheet's texels, and the pen's advance */
struct glyph {
    Uint8 c;
    Sint16 u0, v0, u1, v1, advance;
};
static const struct glyph glyphs[] = {
    {'0', 416, 0, 440, 24, 23},  {'1', 442, 0, 466, 24, 12},
    {'2', 468, 0, 492, 24, 23},  {'3', 0, 26, 24, 50, 23},
    {'4', 26, 26, 50, 50, 22},   {'5', 52, 26, 76, 50, 23},
    {'6', 78, 26, 102, 50, 23},  {'7', 104, 26, 128, 50, 22},
    {'8', 130, 26, 154, 50, 23}, {'9', 156, 26, 180, 50, 23},
    {':', 182, 26, 206, 50, 12}, {'A', 364, 26, 389, 50, 24},
    {'B', 390, 26, 414, 50, 23}, {'C', 416, 26, 440, 50, 23},
    {'D', 442, 26, 466, 50, 23}, {'E', 468, 26, 492, 50, 23},
    {'F', 0, 52, 24, 76, 23},    {'G', 26, 52, 50, 76, 23},
    {'H', 52, 52, 76, 76, 23},   {'I', 78, 52, 102, 76, 13},
    {'J', 104, 52, 128, 76, 23}, {'K', 130, 52, 154, 76, 24},
    {'L', 156, 52, 180, 76, 18}, {'M', 182, 52, 206, 76, 24},
    {'N', 208, 52, 232, 76, 22}, {'O', 234, 52, 258, 76, 24},
    {'P', 260, 52, 284, 76, 23}, {'Q', 286, 52, 310, 76, 24},
    {'R', 312, 52, 336, 76, 23}, {'S', 338, 52, 362, 76, 23},
    {'T', 364, 52, 388, 76, 22}, {'U', 390, 52, 414, 76, 24},
    {'V', 416, 52, 440, 76, 24}, {'W', 442, 52, 466, 76, 24},
    {'X', 468, 52, 492, 76, 23}, {'Y', 0, 78, 24, 102, 23},
    {'Z', 26, 78, 50, 102, 21},
};
#define GLYPHS (sizeof(glyphs) / sizeof(glyphs[0]))
#define GLYPH_SIZE 12.8F
#define GLYPH_ADVANCE 0.5336F
#define SPACE_ADVANCE 12
#define FONT_TEXTURE 2

#define PRIORITY (-100.0F)

struct row {
    Uint16 rank;
    Uint32 score, time;
    char name[LB_NAME + 1];
};

static NJS_TEXNAME ui_names[UI_TEXTURES];
static NJS_TEXLIST ui = {ui_names, UI_TEXTURES};
static NJS_TEXNAME text_names[TEXT_TEXTURES];
static NJS_TEXLIST text = {text_names, TEXT_TEXTURES};
static NJS_TEXANIM cells[CELLS];
static Uint8 cell_pvm[CELLS]; /* 0 ui, 1 text */
static NJS_TEXANIM panel_cell;
static NJS_TEXANIM glyph_cells[GLYPHS];
static NJS_TEXANIM scratch_cell;
static Bool loaded;

static int state = CLOSED;
static int board, mode, start, cursor, language;
static int rows, total, own_rank, counter, timer;
static Bool started_session, from_pause_menu, page_in;
static struct row page[LB_PAGE_ROWS];

static Uint16 get16(const Uint8 *p)
{
    return (Uint16)(p[0] | p[1] << 8);
}

static Uint32 get32(const Uint8 *p)
{
    return (Uint32)p[0] | (Uint32)p[1] << 8 | (Uint32)p[2] << 16 |
           (Uint32)p[3] << 24;
}

/* a cell of texels (u0, v0)-(u1, v1) on a texture of w x h, drawn its own
 * size from its top left */
static void make_cell(NJS_TEXANIM *c, int texture, int w, int h, int u0, int v0,
                      int u1, int v1)
{
    c->sx = (Sint16)(u1 - u0);
    c->sy = (Sint16)(v1 - v0);
    c->cx = 0;
    c->cy = 0;
    c->u1 = (Sint16)(u0 * 256 / w);
    c->v1 = (Sint16)(v0 * 256 / h);
    c->u2 = (Sint16)(u1 * 256 / w);
    c->v2 = (Sint16)(v1 * 256 / h);
    c->texid = (Sint16)texture;
    c->attr = 0;
}

/* an archive read and decoded in a heap buffer, uploaded, the buffer freed:
 * no scratch area of the game's is touched (a stage may be paused) */
#define ARCHIVE_ROOM 0x70000
/* the heap as load_pvm last found it, for a debugger: free bytes, biggest
 * block */
Uint32 lb_screen_heap[2];
int lb_screen_failure;

static Bool load_pvm(const char *name, NJS_TEXLIST *list)
{
    Uint8 *room;
    Bool ok;

    syMallocStat(&lb_screen_heap[0], &lb_screen_heap[1]);
    if (loader_file_size(name) <= 0) {
        lb_screen_failure += 100;
        return FALSE;
    }
    if ((room = syMalloc(ARCHIVE_ROOM)) == NULL) {
        lb_screen_failure += 200;
        return FALSE;
    }
    ok = texture_load_pvm_in(name, list, room, ARCHIVE_ROOM);
    syFree(room);
    if (!ok) {
        lb_screen_failure += 300;
    }
    return ok;
}

static Bool load_cells(void)
{
    Uint8 *table = loader_read_alloc("LB_CELLS.BIN");
    const Sint16 *size;
    int i;

    if (table == NULL) {
        return FALSE;
    }
    if (get16(table) != CELLS) {
        loader_free(table);
        return FALSE;
    }
    text.nbTexture = 0;
    for (i = 0; i < CELLS; i++) {
        const Uint8 *c = table + 2 + i * 10;

        if (c[0] != 0 && c[1] >= text.nbTexture) {
            text.nbTexture = c[1] + 1;
        }
    }
    for (i = 0; i < CELLS; i++) {
        const Uint8 *c = table + 2 + i * 10;
        int texture = c[1];

        cell_pvm[i] = c[0];
        if (c[0] == 0 ? texture >= UI_TEXTURES
                      : text.nbTexture > TEXT_TEXTURES) {
            loader_free(table);
            return FALSE;
        }
        size = c[0] == 0                            ? ui_sizes[texture]
               : texture == (int)text.nbTexture - 1 ? prompt_size
                                                    : page_size;
        make_cell(&cells[i], texture, size[0], size[1], get16(c + 2),
                  get16(c + 4), get16(c + 6), get16(c + 8));
    }
    loader_free(table);
    return TRUE;
}

static void release(void)
{
    if (loaded) {
        njReleaseTexture(&ui);
        njReleaseTexture(&text);
    }
    loaded = FALSE;
}

/* why the screen last failed to open or closed, for a debugger: 1 the cells,
 * 2 LB_UI, 3 the text archive, plus 100 its size, 200 its room, 300 its
 * load; 10 + the state a cancel closed it from */

static Bool load(void)
{
    int i;

    language = game_state.text_language;
    if (language < 0 || language >= TEXT_LANGUAGES) {
        language = TEXT_ENGLISH;
    }
    lb_screen_failure = 1;
    if (!load_cells()) {
        return FALSE;
    }
    lb_screen_failure = 2;
    if (!load_pvm("LB_UI.PRS", &ui)) {
        return FALSE;
    }
    lb_screen_failure = 3;
    if (!load_pvm(text_files[language], &text)) {
        njReleaseTexture(&ui);
        return FALSE;
    }
    make_cell(&panel_cell, 0, 512, 512, 0, 0, 512, 512);
    panel_cell.sx = 546;
    panel_cell.sy = 280;
    for (i = 0; i < (int)GLYPHS; i++) {
        make_cell(&glyph_cells[i], FONT_TEXTURE, 512, 128, glyphs[i].u0,
                  glyphs[i].v0, glyphs[i].u1, glyphs[i].v1);
    }
    loaded = TRUE;
    lb_screen_failure = 0;
    return TRUE;
}

Bool lb_screen_available(void)
{
    return loader_file_size("LB_UI.PRS") > 0 &&
           loader_file_size("LB_CELLS.BIN") > 0 &&
           loader_file_size("LB_TEXT_E.PRS") > 0;
}

void lb_screen_reset(void)
{
    state = CLOSED;
    loaded = FALSE;
}

/* ---- the server's pages ------------------------------------------------- */

static void ask(void)
{
    Uint8 query[10];

    query[0] = (Uint8)board;
    query[1] = (Uint8)mode;
    query[2] = (Uint8)(mode == OVERALL ? start : 0);
    query[3] = (Uint8)((mode == OVERALL ? start : 0) >> 8);
    memcpy(query + 4, save_data.console_id, 6);
    page_in = FALSE;
    online_send(LB_QUERY, query, sizeof(query));
    state = ASKED;
    timer = 0;
}

void lb_screen_page(const Uint8 *bytes, int size)
{
    int i, count;

    if (state != ASKED || size < 9 || bytes[0] != board || bytes[1] != mode) {
        return;
    }
    total = get16(bytes + 2);
    own_rank = get16(bytes + 4);
    count = bytes[8];
    if (count > LB_PAGE_ROWS || size < 9 + count * 26) {
        return;
    }
    if (mode == MY_SCORE && own_rank != 0) {
        start = get16(bytes + 6);
        cursor = own_rank - start;
    }
    rows = count;
    for (i = 0; i < count; i++) {
        const Uint8 *r = bytes + 9 + i * 26;

        page[i].rank = get16(r);
        page[i].score = get32(r + 2);
        page[i].time = get32(r + 6);
        memcpy(page[i].name, r + 10, LB_NAME);
        page[i].name[LB_NAME] = 0;
    }
    if (cursor >= rows) {
        cursor = rows > 0 ? rows - 1 : 0;
    }
    page_in = TRUE;
    state = (mode == OVERALL ? total == 0 : own_rank == 0) ? MESSAGE : LIST;
}

/* ---- the screen ---------------------------------------------------------- */

void lb_screen_enter(int from_pause)
{
    from_pause_menu = from_pause != 0;
    board = 0;
    mode = OVERALL;
    start = 1;
    cursor = 0;
    rows = total = own_rank = 0;
    counter = timer = 0;
    if (!load()) {
        sound_play(MENU_SOUND_BACK, NULL, 0, 0);
        state = CLOSED;
        return;
    }
    started_session = !online_running();
    if (started_session) {
        online_connect();
    }
    state = OPENING;
}

static void leave(void)
{
    lb_screen_failure = 10 + state;
    sound_play(MENU_SOUND_BACK, NULL, 0, 0);
    release();
    if (started_session && online_room_number() == 0) {
        online_disconnect();
    }
    state = CLOSED;
}

static void again(void)
{
    sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
    state = ASK;
}

static void controls(void)
{
    Uint32 press = pad_press_repeat[0];

    if (press & pad_cancel_buttons) {
        leave();
    } else if (press & (PDD_DGT_KL | PDD_DGT_KR)) {
        board =
            (board + ((press & PDD_DGT_KR) ? 1 : LB_BOARDS - 1)) % LB_BOARDS;
        start = 1;
        cursor = 0;
        again();
    } else if (press & PDD_DGT_TX) {
        mode = mode == OVERALL ? MY_SCORE : OVERALL;
        start = 1;
        cursor = 0;
        again();
    } else if (state == LIST && (press & PDD_DGT_KU)) {
        if (cursor > 0) {
            cursor--;
            sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
        } else if (start > 1) {
            start = start > LB_PAGE_ROWS ? start - LB_PAGE_ROWS : 1;
            cursor = LB_PAGE_ROWS - 1;
            mode = OVERALL;
            again();
        }
    } else if (state == LIST && (press & PDD_DGT_KD)) {
        if (cursor < rows - 1) {
            cursor++;
            sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
        } else if (total > start - 1 + rows) {
            start += LB_PAGE_ROWS;
            cursor = 0;
            mode = OVERALL;
            again();
        }
    }
}

static void step(void)
{
    counter = (counter + 1) % 60;
    switch (state) {
    case OPENING:
        if (online_leaderboards_ready() && !lb_upload_busy()) {
            state = ASK;
        } else if (++timer > OPEN_FRAMES ||
                   online_lobby_state() == ONLINE_LOBBY_FAILED) {
            state = BUSY;
        }
        break;
    case ASK:
        if (online_leaderboards_ready()) {
            ask();
        } else {
            state = BUSY;
        }
        break;
    case ASKED:
        if (++timer > PAGE_FRAMES) {
            state = BUSY;
        }
        break;
    }
    if (state == LIST || state == MESSAGE || state == BUSY) {
        controls();
    } else if (pad_press_repeat[0] & pad_cancel_buttons) {
        leave();
    }
}

/* ---- the draw ------------------------------------------------------------ */

static void draw_with(NJS_TEXLIST *list, NJS_TEXANIM *anim, int n, Float x,
                      Float y, Float sx, Float sy)
{
    NJS_SPRITE sprite;

    sprite.p.x = x;
    sprite.p.y = y;
    sprite.p.z = 0.0F;
    sprite.sx = sx;
    sprite.sy = sy;
    sprite.ang = 0;
    sprite.tlist = list;
    sprite.tanim = anim;
    njDrawSprite2D(&sprite, n, PRIORITY, NJD_SPRITE_ALPHA | NJD_SPRITE_SCALE);
}

static void cell(int n, Float x, Float y)
{
    draw_with(cell_pvm[n] ? &text : &ui, cells, n, x, y, 1.0F, 1.0F);
}

static void cell_scaled(int n, Float x, Float y, Float s)
{
    draw_with(cell_pvm[n] ? &text : &ui, cells, n, x, y, s, s);
}

/* text in the leaderboard's font, its letters as capitals */
static void type(const char *s, Float x, Float y)
{
    unsigned i;
    int c;

    for (; *s != 0; s++) {
        c = (unsigned char)*s;
        if (c >= 'a' && c <= 'z') {
            c -= 'a' - 'A';
        }
        for (i = 0; i < GLYPHS; i++) {
            if (glyphs[i].c == c) {
                break;
            }
        }
        if (i == GLYPHS) {
            if (c == '-') {
                /* a dash: the colon's top dot, stretched */
                scratch_cell = glyph_cells[10];
                draw_with(&ui, &scratch_cell, 0, x + 1.0F, y + 1.0F,
                          GLYPH_SIZE / 14.0F, GLYPH_SIZE / 30.0F);
                x += 8.0F;
            } else {
                x += SPACE_ADVANCE * GLYPH_ADVANCE * 1.6F;
            }
            continue;
        }
        draw_with(&ui, glyph_cells, (int)i, x, y,
                  GLYPH_SIZE / glyph_cells[i].sx,
                  GLYPH_SIZE / glyph_cells[i].sy);
        x += glyphs[i].advance * GLYPH_ADVANCE;
    }
}

static void time_text(char *out, Uint32 v)
{
    sprintf(out, "%02d:%02d:%02d", (int)(v / 6000), (int)(v / 100 % 60),
            (int)(v % 100));
}

static void draw(void)
{
    char line[16];
    int i, message = -1;
    Float y;

    if (!loaded) {
        return;
    }
    cell(TITLE, 48.0F, 32.0F);
    if (counter < 31) {
        cell(ARROW_LEFT, 97.0F, 75.0F);
        cell(ARROW_RIGHT, 522.0F, 75.0F);
    }
    cell(TITLE_BAR, 122.0F, 70.0F);
    cell(FIRST_BOARD + board, 150.0F, 73.0F);
    draw_with(&ui, &panel_cell, 0, 47.0F, 110.0F, 1.0F, 1.0F);
    cell(mode == OVERALL ? TAB_OVERALL : TAB_MY_SCORE, 458.0F, 35.0F);
    cell(HEAD_RANK, 81.0F, 113.0F);
    cell(HEAD_NAME, 164.0F, 113.0F);
    cell(HEAD_TIME, 367.0F, 113.0F);
    cell(HEAD_SCORE, 468.0F, 113.0F);
    if (state == LIST || state == MESSAGE) {
        cell(ENTRIES, 531.0F, 57.0F);
        sprintf(line, "%06d", state == LIST ? total : 0);
        type(line, 458.0F, 57.0F);
    }
    switch (state) {
    case OPENING:
    case ASK:
    case ASKED:
        /* the loading line, its dots one a quarter second */
        scratch_cell = cells[LOADING];
        scratch_cell.u2 = (Sint16)(scratch_cell.u1 + (loading_base[language] +
                                                      20 * (counter / 15)) /
                                                         2 * 256 / 512);
        scratch_cell.sx =
            (Sint16)((loading_base[language] + 20 * (counter / 15)) / 2);
        draw_with(&text, &scratch_cell, 0, 81.0F, 149.0F, 4.0F / 3.0F,
                  4.0F / 3.0F);
        break;
    case LIST:
        for (i = 0; i < rows; i++) {
            y = 142.0F + 24.0F * i;
            if (i == cursor) {
                cell(CURSOR_BAR, 67.0F, y);
            }
            sprintf(line, "%d", page[i].rank);
            type(line, 81.0F, y + 7.0F);
            type(page[i].name, 164.0F, y + 7.0F);
            time_text(line, page[i].time);
            type(line, 367.0F, y + 7.0F);
            if (!lb_time_board(board)) {
                sprintf(line, "%06d", (int)(page[i].score % 1000000));
                type(line, 468.0F, y + 7.0F);
            }
        }
        break;
    case MESSAGE:
        message = mode == OVERALL ? NO_PLAYERS : NOT_RANKED;
        break;
    case BUSY:
        message = SERVER_BUSY;
        break;
    }
    if (message >= 0) {
        cell_scaled(message, 81.0F, 149.0F, 4.0F / 3.0F);
    }
    cell(PROMPT_BACK, prompt_x[language][0], 418.0F);
    cell(PROMPT_FILTER, prompt_x[language][1], 418.0F);
}

Bool lb_screen_frame(void)
{
    if (state == CLOSED) {
        return FALSE;
    }
    step();
    if (state == CLOSED) {
        return FALSE;
    }
    draw();
    return TRUE;
}
