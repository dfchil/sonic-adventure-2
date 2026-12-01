/* Battle's new Kindergarten rooms (ULTIMATE.md, step 4), on the Dreamcast
 * Kindergarten's dialog: the Fortune-Telling House, as Battle's
 * ChaoStgKinder fn_73_8D14 runs it, and the Black Market's door (its shop
 * is step 6). their text is Battle's own: MsgAlKinderFo, MsgAlKinderFoName,
 * MsgAlKinderBl */
#include <ninja.h>
#include <sg_xpt.h>
#include <stdlib.h>
#include <string.h>

#include "advertise/menus.h"
#include "chao/life.h"
#include "chao/work.h"
#include "chaostgkinder/message_data.h"
#include "chaostgkinder/messages.h"
#include "chaostgkinder/rooms.h"
#include "engine/dc/ultimate/kinder_naming.h"
#include "engine/dc/ultimate/kinder_ultimate.h"
#include "sound/sound.h"
#include "system/game_state.h"
#include "system/loader.h"
#include "system/pad.h"
#include "system/task.h"

/* MsgAlKinderFo's lines, by Battle's numbers */
enum fortune_line {
    FO_WELCOME = 0,
    FO_INTRO = 1,
    FO_LUCKY_NAME = 2,
    FO_HAS_NAME = 3,
    FO_CHANGE_NAME = 4,
    FO_NEWBORN = 5,
    FO_NEWBORN_NAME = 6,
    FO_BIG_UNNAMED = 7,
    FO_BIG_NAME = 8,
    FO_NO_EGGS = 9,
    FO_BRING_CHAO = 10,
    FO_LUCKY_IS = 11,
    FO_SUMMONING = 12,
    FO_PRESTO = 13,
    FO_HOW_ABOUT = 14,  /* How about the name "%s"? */
    FO_PERFECT = 15,    /* Perfect! Your Chao's name is now "%s". */
    FO_GOOD_NAME = 16,
    FO_DONT_LIKE = 17,
    FO_DIFFERENT = 18,
    FO_TRY_AGAIN = 19,
    FO_NAME_YOURSELF = 20,
    FO_LIKE_IT = 21,    /* Do you like the name "%s"? */
    FO_GOOD_OWN = 22,   /* It's a good name. */
    FO_WISH_FIRST = 23, /* three wishes for "%s" */
    FO_SEE_YOU = 26,
    FO_SEE_YOU_AGAIN = 28,
    FO_SEE_YOU_LATER = 29,
    FO_LINES = 42
};

/* the room's steps, as fn_73_8D14's */
enum fortune_step {
    FORTUNE_OPEN,
    FORTUNE_TALK,   /* a page shows: A goes on to after */
    FORTUNE_ASK,    /* a yes-or-no page shows: A says yes, B says no */
    FORTUNE_NAME,
    FORTUNE_LEAVE
};

struct fortune {
    int step;                  /* an enum fortune_step */
    int after;                 /* where FORTUNE_TALK goes on to: a step or a branch */
    int yes, no;               /* where FORTUNE_ASK goes on each answer */
    Sint32 *names;             /* MsgAlKinderFoName */
    Bool entry_loaded;         /* the name entry's art and layout loaded */
    struct task *task;         /* the room's task */
    char name[8];              /* the lucky name, in the Chao names' code */
    struct kinder_message_entry script[FO_LINES];
};

static struct fortune *fortune;

/* a Chao name's code to the text font's: its letters run 0x20 below ASCII */
static void name_text(const char *name, char *out, size_t size)
{
    size_t i;

    for (i = 0; i + 1 < size && i < 7 && name[i] != '\0'; i++) {
        out[i] = (char)((Uint8)name[i] + 0x20);
    }
    out[i] = '\0';
}

/* the dialog's width in columns: a page breaks between words at it, as
 * the Dreamcast's own messages are broken into lines. a Shift-JIS character
 * takes two columns and never splits */
#define PAGE_COLUMNS 40
static char page[160];

/* line of the bank, with name in place of its %s (or NULL for none),
 * broken into lines, as the dialog's page. Battle's text wraps by itself;
 * the Dreamcast's dialog takes a line at a time */
static void say(int line, const char *name)
{
    char text[16];
    char joined[sizeof(page)];
    const char *from = kinder_message_text(line, KINDER_SERVICE_BANK);
    const char *at;
    size_t used = 0;

    if (from == NULL) {
        kinder_dialog_set((Sint16)line, KINDER_SERVICE_BANK);
        return;
    }
    /* the text with the name in, then the lines */
    text[0] = '\0';
    if (name != NULL) {
        name_text(name, text, sizeof(text));
    }
    for (at = from; *at != '\0' && used + 1 < sizeof(joined); at++) {
        if (at[0] == '%' && at[1] == 's') {
            const char *n;
            for (n = text; *n != '\0' && used + 1 < sizeof(joined); n++) {
                joined[used++] = *n;
            }
            at++;
            continue;
        }
        joined[used++] = *at;
    }
    joined[used] = '\0';
    kinder_bt_show(joined);
}

/* text, broken into lines at PAGE_COLUMNS, as the dialog's page */
void kinder_bt_show(const char *joined)
{
    const char *at;
    char *out = page;
    size_t used = 0;
    int column = 0;
    int space = -1; /* the page's last space on this line, or -1 */
    int width;

    for (at = joined; *at != '\0' && used + 2 < sizeof(page); at++) {
        if (*at == '\n') {
            /* the text's own break starts a line */
            out[used++] = '\n';
            column = 0;
            space = -1;
            continue;
        }
        width = ((Uint8)*at >= 0x80 && at[1] != '\0') ? 2 : 1;
        if (column + width > PAGE_COLUMNS) {
            if (*at == ' ') {
                /* the space that overflows becomes the break */
                out[used++] = '\n';
                column = 0;
                space = -1;
                continue;
            }
            if (space >= 0 && width == 1) {
                out[space] = '\n';
                column = (int)used - space - 1;
            } else {
                out[used++] = '\n';
                column = 0;
            }
            space = -1;
        }
        if (*at == ' ') {
            space = (int)used;
        }
        out[used++] = *at;
        if (width == 2) {
            out[used++] = *++at;
        }
        column += width;
    }
    out[used] = '\0';
    kinder_dialog_set_text(out, used);
}

static void talk(int line, int after)
{
    say(line, NULL);
    kinder_dialog_show_arrow();
    fortune->step = FORTUNE_TALK;
    fortune->after = after;
}

static void ask(int line, int yes, int no)
{
    say(line, NULL);
    kinder_dialog_show_arrow();
    fortune->step = FORTUNE_ASK;
    fortune->yes = yes;
    fortune->no = no;
}

/* the carried Chao's parameters, or NULL for none, or an egg */
static struct chao_parameters *carried(Bool *egg)
{
    struct task *held = kinder_carried_chao;

    *egg = FALSE;
    if (held == NULL) {
        return NULL;
    }
    /* an egg the player carries has a Chao's profile, of type CHAO_EGG, as
     * the doctor's checkup (checkup.c) reads it */
    if (CHAO_WORK(held)->profile.parameters.type == CHAO_EGG) {
        *egg = TRUE;
        return NULL;
    }
    return &CHAO_WORK(held)->profile.parameters;
}

/* a lucky name from MsgAlKinderFoName, at random as fn_73_94FC picks it */
static void pick_name(void)
{
    int count;
    const char *name;

    memset(fortune->name, 0, sizeof(fortune->name));
    if (fortune->names == NULL || (count = fortune->names[0] / 4) <= 0) {
        return;
    }
    name = (const char *)fortune->names + fortune->names[rand() % count];
    strncpy(fortune->name, name, sizeof(fortune->name) - 1);
}

static void fortune_destroy(struct task *task)
{
    (void)task;
    if (fortune == NULL) {
        return;
    }
    kinder_message_table(NULL, KINDER_SERVICE_BANK);
    kinder_messages_release(KINDER_SERVICE_BANK);
    if (fortune->names) {
        loader_free(fortune->names);
    }
    kinder_naming_release();
    syFree(fortune);
    fortune = NULL;
}

/* the fortune teller's talk, as fn_73_8D14 runs it: each page goes on, on
 * A, to a branch, and each question's answer to one of two */
enum fortune_branch {
    BRANCH_CHECK = 100, /* look at what the player carries */
    BRANCH_LUCKY,       /* summon a lucky name */
    BRANCH_PRESTO,
    BRANCH_OFFER,       /* "How about the name "%s"?" */
    BRANCH_TAKE_LUCKY,
    BRANCH_REFUSED,     /* "Really? You don't like this name?" */
    BRANCH_DIFFERENT,   /* "Do you want a different name?" */
    BRANCH_AGAIN,       /* "OK. I'll try again." */
    BRANCH_OWN,         /* "How about naming your Chao yourself?" */
    BRANCH_ENTRY,       /* the name entry is open */
    BRANCH_TAKE_OWN,
    BRANCH_FAREWELL,    /* a wish for the named Chao, then goodbye */
    BRANCH_BYE,         /* goodbye, unnamed */
    BRANCH_LEAVE
};

static void named(int line, int after)
{
    say(line, fortune->name);
    kinder_dialog_show_arrow();
    fortune->step = FORTUNE_TALK;
    fortune->after = after;
}

static void name_chao(void)
{
    struct chao_parameters *chao;
    Bool egg;

    if ((chao = carried(&egg)) != NULL) {
        memset(chao->name, 0, sizeof(chao->name));
        strncpy(chao->name, fortune->name, sizeof(chao->name) - 1);
    }
}

static void branch(int to)
{
    struct chao_parameters *chao;
    Bool egg;

    switch (to) {
    case BRANCH_CHECK:
        chao = carried(&egg);
        if (egg) {
            talk(FO_NO_EGGS, BRANCH_BYE);
        } else if (chao == NULL) {
            talk(FO_BRING_CHAO, BRANCH_BYE);
        } else if (chao->name[0] != '\0') {
            talk(FO_HAS_NAME, FO_CHANGE_NAME);
        } else if (chao->type == CHAO_CHILD) {
            talk(FO_NEWBORN, FO_NEWBORN_NAME);
        } else {
            talk(FO_BIG_UNNAMED, FO_BIG_NAME);
        }
        break;
    case FO_CHANGE_NAME:
        ask(FO_CHANGE_NAME, BRANCH_LUCKY, BRANCH_BYE);
        break;
    case FO_NEWBORN_NAME:
    case FO_BIG_NAME:
        talk(to, BRANCH_LUCKY);
        break;
    case BRANCH_LUCKY:
        pick_name();
        talk(FO_LUCKY_IS, BRANCH_PRESTO);
        break;
    case BRANCH_PRESTO:
        talk(FO_SUMMONING, FO_PRESTO);
        break;
    case FO_PRESTO:
        talk(FO_PRESTO, BRANCH_OFFER);
        break;
    case BRANCH_OFFER:
        named(FO_HOW_ABOUT, 0);
        fortune->step = FORTUNE_ASK;
        fortune->yes = BRANCH_TAKE_LUCKY;
        fortune->no = BRANCH_REFUSED;
        break;
    case BRANCH_TAKE_LUCKY:
        name_chao();
        named(FO_PERFECT, FO_GOOD_NAME);
        break;
    case FO_GOOD_NAME:
        talk(FO_GOOD_NAME, BRANCH_FAREWELL);
        break;
    case BRANCH_REFUSED:
        talk(FO_DONT_LIKE, BRANCH_DIFFERENT);
        break;
    case BRANCH_DIFFERENT:
        ask(FO_DIFFERENT, BRANCH_AGAIN, BRANCH_OWN);
        break;
    case BRANCH_AGAIN:
        talk(FO_TRY_AGAIN, BRANCH_LUCKY);
        break;
    case BRANCH_OWN:
        ask(FO_NAME_YOURSELF, BRANCH_ENTRY, BRANCH_BYE);
        break;
    case BRANCH_ENTRY:
        if (!fortune->entry_loaded) {
            talk(FO_SEE_YOU_AGAIN, BRANCH_LEAVE);
            break;
        }
        kinder_dialog_set(KINDER_NO_MESSAGE, KINDER_SERVICE_BANK);
        kinder_naming_open(fortune->task, fortune->name);
        fortune->step = FORTUNE_NAME;
        break;
    case BRANCH_TAKE_OWN:
        name_chao();
        talk(FO_GOOD_OWN, BRANCH_FAREWELL);
        break;
    case BRANCH_FAREWELL:
        /* fn_73_8D14's state 0x10: one of three wishes, at random */
        named(FO_WISH_FIRST + rand() % 3, FO_SEE_YOU);
        break;
    case FO_SEE_YOU:
        talk(FO_SEE_YOU, BRANCH_LEAVE);
        break;
    case BRANCH_BYE:
    default:
        talk(FO_SEE_YOU_AGAIN, BRANCH_LEAVE);
        break;
    }
}

static void fortune_step(struct task *task)
{
    int result;

    switch (fortune->step) {
    case FORTUNE_OPEN:
        break;
    case FORTUNE_TALK:
        if (pad_press_repeat[0] & pad_choose_buttons) {
            sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
            if (fortune->after == BRANCH_LEAVE) {
                fortune->step = FORTUNE_LEAVE;
            } else if (fortune->after == FORTUNE_TALK) {
                talk(FO_INTRO, BRANCH_CHECK);
            } else {
                branch(fortune->after);
            }
        }
        break;
    case FORTUNE_ASK:
        if (pad_press_repeat[0] & pad_choose_buttons) {
            sound_play(SOUND_CHOOSE_ID, NULL, 0, 0);
            branch(fortune->yes);
        } else if (pad_press_repeat[0] & pad_cancel_buttons) {
            sound_play(MENU_SOUND_BACK, NULL, 0, 0);
            branch(fortune->no);
        }
        break;
    case FORTUNE_NAME:
        result = kinder_naming_step();
        if (result == KINDER_NAMING_OK) {
            memset(fortune->name, 0, sizeof(fortune->name));
            strncpy(fortune->name, kinder_naming_name(), sizeof(fortune->name) - 1);
            /* "Do you like the name "%s"?" */
            named(FO_LIKE_IT, 0);
            fortune->step = FORTUNE_ASK;
            fortune->yes = BRANCH_TAKE_OWN;
            fortune->no = BRANCH_DIFFERENT;
        } else if (result == KINDER_NAMING_CANCEL) {
            talk(FO_SEE_YOU_LATER, BRANCH_DIFFERENT);
        }
        break;
    case FORTUNE_LEAVE:
        kinder_dialog_set(KINDER_NO_MESSAGE, KINDER_SERVICE_BANK);
        kinder_request_room(KINDER_CORRIDOR, CORRIDOR_FROM_FORTUNE);
        task->step = NULL;
        break;
    }
}

/* the lit candelabra on the fortune teller's desk, where Battle's
 * fn_73_AE70 draws it. Battle never shows the fortune teller: her chair
 * stands empty */
static void fortune_draw(struct task *task)
{
    NJS_CNK_OBJECT *candles = kinder_ultimate_figure(KINDER_FIGURE_CANDELABRA);

    (void)task;
    if (candles != NULL) {
        njSetTexture(kinder_ultimate_object_texlist());
        njPushMatrixEx();
        njTranslate(NULL, -2.8F, 3.6F, -3.17F);
        njCnkEasyDrawObject(candles);
        njPopMatrixEx();
    }
    kinder_naming_draw();
}

void kinder_fortune_init(struct task *task)
{
    static const char names_base[] = "MSGALKINDERFONAME";
    char path[32];
    int i;

    fortune = syMalloc(sizeof(*fortune));
    if (fortune == NULL) {
        kinder_request_room(KINDER_CORRIDOR, CORRIDOR_FROM_FORTUNE);
        return;
    }
    memset(fortune, 0, sizeof(*fortune));
    for (i = 0; i < FO_LINES; i++) {
        fortune->script[i].text = (Sint16)i;
        fortune->script[i].next = KINDER_MESSAGE_END;
    }
    kinder_messages_load("MsgAlKinderFo", KINDER_SERVICE_BANK);
    kinder_message_table(fortune->script, KINDER_SERVICE_BANK);
    strcpy(path, names_base);
    strcat(path, kinder_message_suffixes[game_state.text_language]);
    strcat(path, ".PRS");
    fortune->names = loader_read_prs_alloc(path);
    fortune->entry_loaded = kinder_naming_load();
    fortune->task = task;
    task->destructor = fortune_destroy;
    task->step = fortune_step;
    task->draw = fortune_draw;
    kinder_dialog_create(task, 0, 0);
    /* fn_73_8D14's opening: the welcome, what the house is, then a look at
     * the Chao the player brought */
    talk(FO_WELCOME, FORTUNE_TALK);
}
