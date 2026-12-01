/* Battle's Black Market room (ULTIMATE.md, step 6): fn_73_B50's shop, in
 * the Dreamcast Kindergarten's own panels and buttons (the advice room's
 * layout) with Battle's words (MsgAlKinderBl, and MsgAlItem's names).
 * Shopping lists the stock (engine/dc/ultimate/market.h) at its prices in
 * rings from the ring bank; what's bought waits in the inventory until the
 * player next walks into a garden. Sell takes what the player carries in,
 * and the Dreamcast carries only Chao and eggs, which Battle doesn't buy */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "advertise/menus.h"
#include "chaostgkinder/message_data.h"
#include "chaostgkinder/messages.h"
#include "chaostgkinder/rooms.h"
#include "chaostgkinder/service_menu.h"
#include "engine/dc/ultimate/battle_save.h"
#include "engine/dc/ultimate/kinder_ultimate.h"
#include "engine/dc/ultimate/market.h"
#include "engine/dc/ultimate/ring_bank.h"
#include "save/save.h"
#include "sound/sound.h"
#include "system/flags.h"
#include "system/game_state.h"
#include "system/loader.h"
#include "system/pad.h"
#include "system/task.h"

/* MsgAlKinderBl's lines */
enum market_line {
    BL_WELCOME = 1,
    BL_RINGS = 2,
    BL_WHAT = 3,
    BL_SHOPPING = 6,
    BL_SELL = 8,
    BL_BACK = 11,
    BL_MORE_EMBLEMS = 12,
    BL_LOT_OF_EMBLEMS = 13,
    BL_COME_AGAIN = 14,
    BL_GOOD_ITEMS = 15,
    BL_COST = 16,      /* It will cost %d rings. */
    BL_BUY = 17,       /* Do you want to buy %s? */
    BL_THANKS = 18,
    BL_MORE_RINGS = 19,
    BL_FULL = 20,      /* You can carry up to %d items. */
    BL_CANT_BUY = 23,
    BL_BUY_FOR = 24,   /* I will buy it with %d rings. */
    BL_SOLD = 25,
    BL_NO_TRADE = 27,
    BL_NOTHING = 28,
    BL_BRING = 29,
    BL_LINES = 30
};

enum market_step {
    MARKET_TALK,    /* a page shows: A goes on to after */
    MARKET_MENU,
    MARKET_LIST,
    MARKET_ASK,     /* the price, then do you want to buy it */
    MARKET_ASK_SELL, /* the price offered for what the player carries */
    MARKET_LEAVE
};

/* where a page goes on to */
enum market_after {
    AFTER_WHAT,     /* What can I do for you? and the menu */
    AFTER_RINGS,
    AFTER_LIST,
    AFTER_BRING,
    AFTER_EMBLEMS,
    AFTER_COME_AGAIN,
    AFTER_LEAVE,
    AFTER_ASK,
    AFTER_ASK_SELL
};

#define CHOICES 3
#define ROWS 6
#define PANEL_X 328.0F
#define PANEL_Y 112.0F
#define PANEL_WIDTH 288.0F
#define BUTTON_X 344.0F
#define BUTTON_HEIGHT 32.0F
#define BUTTON_WIDTH 256.0F
#define ROW_GAP 10.0F
#define PANEL_COLOR 0xff61dd33
#define FRAME_COLOR 0xff00922d
#define BUTTON_COLOR 0xff4bab27
#define LABEL_COLOR 0xff595959

struct market_room {
    int step, after;
    Sint8 selected;          /* the menu's or the list's selected button */
    int top;                 /* the list's first row shown */
    int row;                 /* the row asked about */
    struct task *task;
    struct task *menu;       /* the panel and buttons, rebuilt as they change */
    Sint32 *item_names;      /* MsgAlItem */
    char choice_text[CHOICES][32];
    char row_text[ROWS][48];
    char rings_text[24];
    char line[160];
    struct kinder_message_entry script[BL_LINES];
};

static struct market_room *room;

static void number(char *out, Sint32 value)
{
    char digits[12];
    int n = 0;

    if (value <= 0) {
        digits[n++] = '0';
    }
    while (value > 0 && n < (int)sizeof(digits)) {
        digits[n++] = (char)('0' + value % 10);
        value /= 10;
    }
    while (n > 0) {
        *out++ = digits[--n];
    }
    *out = '\0';
}

/* text with %d as value and %s as name */
static void format(char *out, size_t size, const char *text, Sint32 value,
                   const char *name)
{
    char digits[12];
    size_t used = 0;
    const char *put;

    number(digits, value);
    for (; text != NULL && *text != '\0' && used + 1 < size; text++) {
        if (text[0] == '%' && (text[1] == 'd' || text[1] == 's')) {
            put = text[1] == 'd' ? digits : (name != NULL ? name : "");
            for (; *put != '\0' && used + 1 < size; put++) {
                out[used++] = *put;
            }
            text++;
            continue;
        }
        out[used++] = *text;
    }
    out[used] = '\0';
}

static const char *item_name(int category, int kind)
{
    const struct market_item *item = market_item(category, kind);
    Uint32 offset;

    if (item == NULL || room->item_names == NULL) {
        return "";
    }
    offset = ((Uint32 *)room->item_names)[item->name];
    return (const char *)room->item_names + offset;
}

static void say(int line, Sint32 value, const char *name)
{
    format(room->line, sizeof(room->line),
           kinder_message_text(line, KINDER_SERVICE_BANK), value, name);
    kinder_bt_show(room->line);
}

static void talk(int line, Sint32 value, const char *name, int after)
{
    say(line, value, name);
    kinder_dialog_show_arrow();
    room->step = MARKET_TALK;
    room->after = after;
}

static void close_menu(void)
{
    if (room->menu != NULL) {
        task_destroy(room->menu);
        room->menu = NULL;
    }
}

static void panel(Float height)
{
    struct service_box box;
    struct service_decoration frame;

    memset(&box, 0, sizeof(box));
    memset(&frame, 0, sizeof(frame));
    frame.cell = 5;
    frame.color = FRAME_COLOR;
    frame.scale = 1.0F;
    box.pos.x = PANEL_X;
    box.pos.y = PANEL_Y - 32.0F;
    box.pos.z = -13.0F;
    box.color = PANEL_COLOR;
    box.width = PANEL_WIDTH;
    box.height = height;
    box.flags = SERVICE_DECORATED | SERVICE_DECORATE_CORNERS;
    service_panel_create(room->menu, &box, &frame);
}

static void buttons(int count, char (*texts)[48], int stride)
{
    struct service_box box;
    struct service_choice choice;
    struct kinder_message_label rings;
    int i;

    memset(&box, 0, sizeof(box));
    box.pos.x = BUTTON_X;
    box.pos.y = PANEL_Y;
    box.pos.z = -12.0F;
    box.color = BUTTON_COLOR;
    box.width = BUTTON_WIDTH;
    box.height = BUTTON_HEIGHT;
    box.flags = SERVICE_TRACK_SELECTION;
    choice.selected_color = FRAME_COLOR;
    choice.selection = &room->selected;
    for (i = 0; i < count; i++) {
        service_text_button(room->menu, i, &box, &choice,
                            (const char *)texts + i * stride);
        box.pos.y += BUTTON_HEIGHT + ROW_GAP;
    }
    /* the ring bank, over the panel */
    room->rings_text[0] = '\0';
    strcpy(room->rings_text, "RINGS ");
    number(room->rings_text + 6, ring_bank());
    memset(&rings, 0, sizeof(rings));
    rings.flags = KINDER_MESSAGE_LABEL_LITERAL | KINDER_MESSAGE_LABEL_CENTER;
    rings.color = 0xffffff00;
    rings.selected_color = 0xffffff00;
    rings.pos.x = PANEL_X + PANEL_WIDTH * 0.5F;
    rings.pos.y = PANEL_Y - 16.0F;
    rings.pos.z = -11.0F;
    rings.scale = 1.0F;
    rings.width = PANEL_WIDTH;
    rings.text = room->rings_text;
    kinder_message_label_create(room->menu, &rings);
}

static void open_menu(void)
{
    close_menu();
    room->menu = task_create_child(0, NULL, room->task);
    if (room->menu == NULL) {
        return;
    }
    panel(CHOICES * (BUTTON_HEIGHT + ROW_GAP) + 54.0F);
    buttons(CHOICES, (char (*)[48])room->choice_text, sizeof(room->choice_text[0]));
    room->selected = 0;
    room->step = MARKET_MENU;
}

static void open_list(void)
{
    int count = market_stock_count();
    int i, row, shown;
    const struct market_item *item;
    char price[12];

    close_menu();
    if (room->top > count - 1) {
        room->top = count > 0 ? count - 1 : 0;
    }
    room->menu = task_create_child(0, NULL, room->task);
    if (room->menu == NULL) {
        return;
    }
    shown = count - room->top < ROWS ? count - room->top : ROWS;
    for (i = 0; i < shown; i++) {
        row = room->top + i;
        item = market_item(market_stock_category(row), market_stock_kind(row));
        format(room->row_text[i], sizeof(room->row_text[i]), "%s  ", 0,
               item_name(market_stock_category(row), market_stock_kind(row)));
        number(price, item != NULL ? item->buy : 0);
        strncat(room->row_text[i], price,
                sizeof(room->row_text[i]) - strlen(room->row_text[i]) - 1);
    }
    panel(shown * (BUTTON_HEIGHT + ROW_GAP) + 54.0F);
    buttons(shown, room->row_text, sizeof(room->row_text[0]));
    room->step = MARKET_LIST;
}

static void goodbye(void)
{
    close_menu();
    if (save_data.emblems < 180) {
        talk(BL_MORE_EMBLEMS, 0, NULL, AFTER_EMBLEMS);
    } else {
        talk(BL_COME_AGAIN, 0, NULL, AFTER_LEAVE);
    }
}

static void go_on(void)
{
    switch (room->after) {
    case AFTER_RINGS:
        talk(BL_RINGS, 0, NULL, AFTER_WHAT);
        break;
    case AFTER_WHAT:
        say(BL_WHAT, 0, NULL);
        open_menu();
        break;
    case AFTER_LIST:
        say(BL_GOOD_ITEMS, 0, NULL);
        open_list();
        break;
    case AFTER_BRING:
        talk(BL_BRING, 0, NULL, AFTER_WHAT);
        break;
    case AFTER_EMBLEMS:
        talk(BL_LOT_OF_EMBLEMS, 0, NULL, AFTER_COME_AGAIN);
        break;
    case AFTER_COME_AGAIN:
        talk(BL_COME_AGAIN, 0, NULL, AFTER_LEAVE);
        break;
    case AFTER_ASK:
        say(BL_BUY, 0, item_name(market_stock_category(room->row),
                                 market_stock_kind(room->row)));
        kinder_dialog_show_arrow();
        room->step = MARKET_ASK;
        break;
    case AFTER_ASK_SELL:
        kinder_dialog_show_arrow();
        room->step = MARKET_ASK_SELL;
        break;
    case AFTER_LEAVE:
        room->step = MARKET_LEAVE;
        break;
    }
}

static void buy(void)
{
    const struct market_item *item = market_item(
        market_stock_category(room->row), market_stock_kind(room->row));

    if (item == NULL) {
        open_list();
        return;
    }
    if (ring_bank() < item->buy) {
        talk(BL_MORE_RINGS, 0, NULL, AFTER_LIST);
    } else if (market_stock_category(room->row) == MARKET_THEME) {
        /* a theme goes to no garden: its flag opens it in the options
         * (fn_73_1AD0's category 16 branch) */
        ring_bank_spend(item->buy);
        flag_set(market_theme_flag(market_stock_kind(room->row)));
        market_stock_take(room->row);
        sound_play(SERVICE_RESULT_SOUND, NULL, 0, 0);
        talk(BL_THANKS, 0, NULL, market_stock_count() > 0 ? AFTER_LIST : AFTER_WHAT);
    } else if (market_inventory_count() >= MARKET_INVENTORY) {
        talk(BL_FULL, MARKET_INVENTORY, NULL, AFTER_LIST);
    } else {
        ring_bank_spend(item->buy);
        market_inventory_add(market_stock_category(room->row),
                             market_stock_kind(room->row));
        market_stock_take(room->row);
        sound_play(SERVICE_RESULT_SOUND, NULL, 0, 0);
        talk(BL_THANKS, 0, NULL, market_stock_count() > 0 ? AFTER_LIST : AFTER_WHAT);
    }
}

/* Sell (fn_73_B50's state 10): the item the player carried in from a
 * garden, at the catalogue's sell price */
static void sell(void)
{
    int category, kind;
    const struct market_item *item;

    if (!market_carried(&category, &kind)) {
        talk(BL_NOTHING, 0, NULL, AFTER_BRING);
        return;
    }
    item = market_item(category, kind);
    if (item == NULL || item->sell <= 0) {
        talk(BL_CANT_BUY, 0, NULL, AFTER_WHAT);
        return;
    }
    room->row = item->sell;
    talk(BL_BUY_FOR, item->sell, NULL, AFTER_ASK_SELL);
}

static int move(int count)
{
    if ((pad_press_repeat[0] & PDD_DGT_KU) && room->selected > 0) {
        room->selected--;
        return -1;
    }
    if ((pad_press_repeat[0] & PDD_DGT_KD) && room->selected < count - 1) {
        room->selected++;
        return 1;
    }
    return 0;
}

static void market_step(struct task *task)
{
    int shown, moved;

    (void)task;
    switch (room->step) {
    case MARKET_TALK:
        if (pad_press_repeat[0] & pad_choose_buttons) {
            sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
            go_on();
        }
        break;
    case MARKET_MENU:
        if (move(CHOICES) != 0) {
            sound_play(SERVICE_CURSOR_SOUND, NULL, 0, 0);
        } else if (pad_press_repeat[0] & pad_choose_buttons) {
            sound_play(SERVICE_ACCEPT_SOUND, NULL, 0, 0);
            switch (room->selected) {
            case 0:
                if (market_stock_count() > 0) {
                    room->top = 0;
                    room->selected = 0;
                    say(BL_GOOD_ITEMS, 0, NULL);
                    open_list();
                }
                break;
            case 1:
                close_menu();
                sell();
                break;
            default:
                goodbye();
                break;
            }
        } else if (pad_press_repeat[0] & pad_cancel_buttons) {
            sound_play(SERVICE_BACK_SOUND, NULL, 0, 0);
            goodbye();
        }
        break;
    case MARKET_LIST:
        shown = market_stock_count() - room->top;
        shown = shown < ROWS ? shown : ROWS;
        moved = move(shown);
        if (moved != 0) {
            sound_play(SERVICE_CURSOR_SOUND, NULL, 0, 0);
        } else if ((pad_press_repeat[0] & PDD_DGT_KD) &&
                   room->top + shown < market_stock_count()) {
            room->top++;
            sound_play(SERVICE_CURSOR_SOUND, NULL, 0, 0);
            open_list();
        } else if ((pad_press_repeat[0] & PDD_DGT_KU) && room->top > 0) {
            room->top--;
            sound_play(SERVICE_CURSOR_SOUND, NULL, 0, 0);
            open_list();
        } else if (pad_press_repeat[0] & pad_choose_buttons) {
            const struct market_item *item;

            room->row = room->top + room->selected;
            item = market_item(market_stock_category(room->row),
                               market_stock_kind(room->row));
            sound_play(SERVICE_ACCEPT_SOUND, NULL, 0, 0);
            close_menu();
            talk(BL_COST, item != NULL ? item->buy : 0, NULL, AFTER_ASK);
        } else if (pad_press_repeat[0] & pad_cancel_buttons) {
            sound_play(SERVICE_BACK_SOUND, NULL, 0, 0);
            close_menu();
            say(BL_WHAT, 0, NULL);
            open_menu();
        }
        break;
    case MARKET_ASK:
        if (pad_press_repeat[0] & pad_choose_buttons) {
            sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
            buy();
        } else if (pad_press_repeat[0] & pad_cancel_buttons) {
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
            say(BL_GOOD_ITEMS, 0, NULL);
            open_list();
        }
        break;
    case MARKET_ASK_SELL:
        if (pad_press_repeat[0] & pad_choose_buttons) {
            sound_play(SERVICE_RESULT_SOUND, NULL, 0, 0);
            ring_bank_add(room->row);
            market_carried_sold();
            talk(BL_SOLD, 0, NULL, AFTER_WHAT);
        } else if (pad_press_repeat[0] & pad_cancel_buttons) {
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
            talk(BL_NO_TRADE, 0, NULL, AFTER_WHAT);
        }
        break;
    case MARKET_LEAVE:
        close_menu();
        kinder_dialog_set(KINDER_NO_MESSAGE, KINDER_SERVICE_BANK);
        kinder_request_room(KINDER_CORRIDOR, CORRIDOR_FROM_BLACK_MARKET);
        room->task->step = NULL;
        break;
    }
}

static void market_destroy(struct task *task)
{
    (void)task;
    kinder_message_table(NULL, KINDER_SERVICE_BANK);
    kinder_messages_release(KINDER_SERVICE_BANK);
    if (room != NULL) {
        if (room->item_names != NULL) {
            loader_free(room->item_names);
        }
        syFree(room);
        room = NULL;
    }
}

void kinder_market_init(struct task *task)
{
    char path[32];
    int i;

    room = syMalloc(sizeof(*room));
    if (room == NULL) {
        kinder_request_room(KINDER_CORRIDOR, CORRIDOR_FROM_BLACK_MARKET);
        return;
    }
    memset(room, 0, sizeof(*room));
    room->task = task;
    for (i = 0; i < BL_LINES; i++) {
        room->script[i].text = (Sint16)i;
        room->script[i].next = KINDER_MESSAGE_END;
    }
    kinder_messages_load("MsgAlKinderBl", KINDER_SERVICE_BANK);
    kinder_message_table(room->script, KINDER_SERVICE_BANK);
    strcpy(path, "MSGALITEM");
    strcat(path, kinder_message_suffixes[game_state.text_language]);
    strcat(path, ".PRS");
    room->item_names = loader_read_prs_alloc(path);
    strncpy(room->choice_text[0], kinder_message_text(BL_SHOPPING, KINDER_SERVICE_BANK),
            sizeof(room->choice_text[0]) - 1);
    strncpy(room->choice_text[1], kinder_message_text(BL_SELL, KINDER_SERVICE_BANK),
            sizeof(room->choice_text[1]) - 1);
    strncpy(room->choice_text[2], kinder_message_text(BL_BACK, KINDER_SERVICE_BANK),
            sizeof(room->choice_text[2]) - 1);
    task->step = market_step;
    task->destructor = market_destroy;
    kinder_dialog_create(task, 0, 0);
    market_open();
    /* "Welcome to the Black Market!", "You can buy various items with
     * your rings.", "What can I do for you?" */
    talk(BL_WELCOME, 0, NULL, AFTER_RINGS);
}
