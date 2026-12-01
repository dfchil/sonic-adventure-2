/* the online lobby (lobby.h). its rows are the new menu's own top button
 * plates, which new_menu.c draws from lobby_rows, with their text in the
 * game's menu font */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "advertise/menus.h"
#include "main.h"
#include "engine/dc/online/lobby.h"
#include "engine/dc/online/online.h"
#include "player/player.h"
#include "save/save.h"
#include "shared/message_sprite.h"
#include "sound/sound.h"
#include "stage/stage.h"
#include "system/game_state.h"
#include "system/pad.h"
#include "system/sequence.h"

/* the rooms list asks the server again every LIST_STEPS steps */
#define LIST_STEPS 120
#define MOST_ROOMS 16
#define TEXT_PRIORITY (-12.0F)
/* a row's text sits this far above the row's middle */
#define TEXT_RISE 12.0F

struct lobby_rows lobby_rows;

/* what a row does */
enum row_kind {
    ROW_NOTHING,
    ROW_QUICK,
    ROW_CREATE,
    ROW_ROOM,
    ROW_RETRY,
    ROW_BACK,
    ROW_STORY,
    ROW_STAGES,
    ROW_GARDEN,
    ROW_LEAVE
};

struct row {
    enum row_kind kind;
    Sint32 room;
    char text[40];
    char host[16]; /* a room row's host */
};

static struct row rows[MOST_ROOMS + 4];
static Sint32 row_count;
static Sint32 cursor; /* in rows */
static Sint32 top;    /* the first row shown */
static Sint32 steps;
static Sint32 shown_state = -1;
static NJS_POINT3 help_pos = {0.0F, 400.0F, TEXT_PRIORITY};

static void row_add(enum row_kind kind, const char *text, Sint32 room)
{
    struct row *row;

    if (row_count >= (Sint32)(sizeof(rows) / sizeof(rows[0]))) {
        return;
    }
    row = &rows[row_count++];
    row->kind = kind;
    row->room = room;
    row->host[0] = 0;
    row->text[0] = '\t'; /* centered */
    strncpy(row->text + 1, text, sizeof(row->text) - 2);
    row->text[sizeof(row->text) - 1] = 0;
}

static char *put_number(char *at, int value)
{
    char digits[8];
    int count = 0;

    do {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value > 0 && count < (int)sizeof(digits));
    while (count > 0) {
        *at++ = digits[--count];
    }
    *at = 0;
    return at;
}

/* the rows for the session's state */
static void rows_make(int state)
{
    struct online_room rooms[MOST_ROOMS];
    char text[40];
    char *at;
    int count;
    int i;

    row_count = 0;
    switch (state) {
    case ONLINE_LOBBY_CONNECTING:
    case ONLINE_LOBBY_OFF:
        row_add(ROW_NOTHING, "CONNECTING...", 0);
        row_add(ROW_BACK, "BACK", 0);
        break;
    case ONLINE_LOBBY_FAILED:
        row_add(ROW_RETRY, "TRY AGAIN", 0);
        row_add(ROW_BACK, "BACK", 0);
        break;
    case ONLINE_LOBBY_LOBBY:
        row_add(ROW_QUICK, "QUICK MATCH", 0);
        row_add(ROW_CREATE, "CREATE ROOM", 0);
        count = online_rooms(rooms, MOST_ROOMS);
        for (i = 0; i < count; i++) {
            at = text;
            memcpy(at, "ROOM ", 5);
            at = put_number(at + 5, rooms[i].number);
            *at++ = ' ';
            *at++ = ' ';
            *at++ = ' ';
            at = put_number(at, rooms[i].players);
            *at++ = '/';
            put_number(at, rooms[i].most);
            row_add(ROW_ROOM, text, rooms[i].number);
            strncpy(rows[row_count - 1].host, rooms[i].host,
                    sizeof(rows[0].host) - 1);
            rows[row_count - 1].host[sizeof(rows[0].host) - 1] = 0;
        }
        row_add(ROW_BACK, "BACK", 0);
        break;
    case ONLINE_LOBBY_ROOM:
        if (online_hosting()) {
            row_add(ROW_STORY, "PLAY STORY", 0);
            row_add(ROW_STAGES, "PICK STAGE", 0);
            /* Chao World opens as the stage select's does: once a save in
             * the room has been there */
            if (SAVE_CHAO_ENTERED || online_stage_unlocked(STAGE_CHAO)) {
                row_add(ROW_GARDEN, "CHAO GARDEN", 0);
            }
        } else {
            row_add(ROW_NOTHING, "WAITING...", 0);
        }
        row_add(ROW_LEAVE, "LEAVE ROOM", 0);
        break;
    }
    if (cursor >= row_count) {
        cursor = row_count - 1;
    }
    if (cursor < 0) {
        cursor = 0;
    }
}

/* the help line under the rows */
static void help_draw(int state)
{
    char text[48];
    char *at;

    switch (state) {
    case ONLINE_LOBBY_FAILED:
        at = text;
        *at++ = '\t';
        strncpy(at, online_status() ? online_status() : "OFFLINE", 40);
        text[sizeof(text) - 1] = 0;
        message_sprite_draw_text(text, &help_pos, 1.0F);
        break;
    case ONLINE_LOBBY_LOBBY:
        if (cursor < row_count && rows[cursor].kind == ROW_ROOM) {
            at = text;
            memcpy(at, "\tHOST ", 6);
            strncpy(at + 6, rows[cursor].host, sizeof(rows[0].host));
            text[sizeof(text) - 1] = 0;
            message_sprite_draw_text(text, &help_pos, 1.0F);
            break;
        }
        message_sprite_draw_text("\tJoin a room, or make one.", &help_pos,
                                 1.0F);
        break;
    case ONLINE_LOBBY_ROOM:
        at = text;
        memcpy(at, "\tROOM ", 6);
        at = put_number(at + 6, online_room_number());
        memcpy(at, "   PLAYERS ", 11);
        at = put_number(at + 11, online_room_players());
        strcpy(at, online_hosting() ? "   HOST" : "   HOST PICKS");
        message_sprite_draw_text(text, &help_pos, 1.0F);
        break;
    default:
        message_sprite_draw_text("\tConnecting to the server.", &help_pos,
                                 1.0F);
        break;
    }
}

/* start stage as character, as the stage select does */
static void stage_go(Sint32 stage, Sint32 character)
{
    sequence_start(SEQUENCE_NONE);
    stage_set_current(stage);
    stage_set_character(0, character);
    game_state.mission = MISSION_FIRST;
    game_state.split_screen = 0;
    game_state.two_players = 0;
    game_state.demo = 0;
    game_state.next_mode = GAME_MODE_STAGE;
}

void lobby_begin(void)
{
    online_connect();
    cursor = 0;
    top = 0;
    steps = 0;
    shown_state = -1;
    lobby_rows.shown = TRUE;
    if (online_lobby_state() == ONLINE_LOBBY_LOBBY) {
        online_list();
    }
}

static int choose(void)
{
    const struct row *row = &rows[cursor];

    switch (row->kind) {
    case ROW_QUICK:
        online_quick();
        break;
    case ROW_CREATE:
        online_host_room();
        break;
    case ROW_ROOM:
        online_join(row->room);
        break;
    case ROW_RETRY:
        online_disconnect();
        online_connect();
        break;
    case ROW_BACK:
        lobby_rows.shown = FALSE;
        sound_play(MENU_SOUND_BACK, NULL, 0, 0);
        return LOBBY_BACK;
    case ROW_STORY:
        online_mark_room_game(TRUE);
        lobby_rows.shown = FALSE;
        sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
        return LOBBY_STORY;
    case ROW_STAGES:
        online_mark_room_game(TRUE);
        lobby_rows.shown = FALSE;
        sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
        return LOBBY_STAGES;
    case ROW_GARDEN:
        online_mark_room_game(TRUE);
        online_start_all(STAGE_CHAO, PLAYER_SONIC);
        stage_go(STAGE_CHAO, PLAYER_SONIC);
        lobby_rows.shown = FALSE;
        sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
        return LOBBY_PLAY;
    case ROW_LEAVE:
        online_mark_room_game(FALSE);
        online_leave();
        online_list();
        cursor = 0;
        sound_play(MENU_SOUND_BACK, NULL, 0, 0);
        return LOBBY_STAY;
    default:
        sound_play(MENU_SOUND_REFUSED, NULL, 0, 0);
        return LOBBY_STAY;
    }
    sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
    return LOBBY_STAY;
}

int lobby_step(void)
{
    int state = online_lobby_state();
    Sint32 stage, character;
    NJS_POINT3 pos;
    int i;

    /* a guest follows the host's start */
    if (state == ONLINE_LOBBY_ROOM && !online_hosting() &&
        online_take_start(&stage, &character)) {
        stage_go(stage, character);
        lobby_rows.shown = FALSE;
        online_mark_room_game(TRUE);
        return LOBBY_PLAY;
    }
    if (state == ONLINE_LOBBY_LOBBY &&
        (state != shown_state || ++steps % LIST_STEPS == 0)) {
        online_list();
    }
    if (state != shown_state) {
        cursor = 0;
        top = 0;
        shown_state = state;
    }
    rows_make(state);
    if (pad_press_repeat[0] & PDD_DGT_KU) {
        if (cursor > 0) {
            cursor--;
            sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
        }
    } else if (pad_press_repeat[0] & PDD_DGT_KD) {
        if (cursor < row_count - 1) {
            cursor++;
            sound_play(SOUND_CURSOR_ID, NULL, 0, 0);
        }
    } else if (pad_press_repeat[0] & pad_cancel_buttons) {
        if (state == ONLINE_LOBBY_ROOM) {
            online_mark_room_game(FALSE);
            online_leave();
            online_list();
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
        } else {
            lobby_rows.shown = FALSE;
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
            return LOBBY_BACK;
        }
    } else if (pad_press_repeat[0] & pad_choose_buttons) {
        i = choose();
        if (i != LOBBY_STAY) {
            return i;
        }
    }
    if (cursor < top) {
        top = cursor;
    } else if (cursor >= top + LOBBY_ROWS) {
        top = cursor - LOBBY_ROWS + 1;
    }
    lobby_rows.count =
        row_count - top < LOBBY_ROWS ? row_count - top : LOBBY_ROWS;
    lobby_rows.cursor = cursor - top;
    pos.x = 320.0F;
    pos.z = TEXT_PRIORITY;
    for (i = 0; i < lobby_rows.count; i++) {
        pos.y = LOBBY_FIRST_Y + i * LOBBY_ROW_STEP - TEXT_RISE;
        message_sprite_draw_text(rows[top + i].text, &pos, 1.0F);
    }
    help_draw(state);
    return LOBBY_STAY;
}
