/* Battle's Black Market (market.h). the catalogue is Battle's
 * (BT_MARKET_ITEMS.PRS, from ChaoMain), and so are the stock's rules
 * (BT_MARKET_STOCK.PRS, ChaoStgKinder's lbl_73_rodata_990 to B70; the
 * numbers below are fn_73_2D14's, from lbl_73_rodata_C9C to D3C). goods the
 * Dreamcast has no object for yet (its new trees' seeds, the
 * mushrooms, mint candy and grapes, and the menu themes) stay off the
 * shelves until they come (ULTIMATE.md) */
#include <ninja.h>
#include <sg_xpt.h>
#include <stdlib.h>
#include <string.h>

#include "chao/egg.h"
#include "chao/fruit.h"
#include "chao/garden.h"
#include "chao/world.h"
#include "chao/genes.h"
#include "chao/identity.h"
#include "chao/residents.h"
#include "chao/seed.h"
#include "engine/dc/ultimate/battle_save.h"
#include "engine/dc/ultimate/goods.h"
#include "engine/dc/ultimate/hats.h"
#include "engine/dc/ultimate/market.h"
#include "player/player.h"
#include "save/save.h"
#include "system/flags.h"
#include "system/loader.h"
#include "system/task.h"

#define CATEGORIES 5
#define EGG_TIERS 10
#define SHINY_KINDS 27 /* a shiny egg's kind is its color's plus this */
#define RESTOCK_BASE 10800 /* frames: 0x2a30, then up to 14400 more */
#define RESTOCK_SPREAD 14400
#define DELIVERY_WAIT 90 /* frames after the garden opens */

static const Uint8 category_ids[CATEGORIES] = {
    MARKET_EGG, MARKET_FRUIT, MARKET_SEED, MARKET_HAT, MARKET_THEME};

static Uint8 *catalogue; /* the counts, padded to 8, then the items */
static const struct market_item *items[CATEGORIES];
static Uint8 *rules; /* raw big-endian, from lbl_73_rodata_990 */
static Uint8 stock[MARKET_STOCK][2];
static int stock_count;
static Bool stocked;
static Sint32 restock_at;

#define FRUIT_LIFT 6.0F

static void bring_back(NJS_POINT3 *position);
static int carried_category;

static Float unit(void)
{
    return rand() / (RAND_MAX + 1.0F);
}

static Sint16 be16(const Uint8 *at)
{
    return (Sint16)((at[0] << 8) | at[1]);
}

void market_load(void)
{
    int i, offset = 8;

    if (catalogue == NULL) {
        catalogue = loader_read_prs_alloc("BT_MARKET_ITEMS.PRS");
    }
    if (rules == NULL) {
        rules = loader_read_prs_alloc("BT_MARKET_STOCK.PRS");
    }
    if (catalogue == NULL) {
        return;
    }
    for (i = 0; i < CATEGORIES; i++) {
        items[i] = (const struct market_item *)(catalogue + offset);
        offset += catalogue[i] * (int)sizeof(struct market_item);
    }
}

Bool market_ready(void)
{
    return catalogue != NULL && rules != NULL;
}

const struct market_item *market_item(int category, int kind)
{
    int i;

    if (catalogue == NULL || kind < 0) {
        return NULL;
    }
    for (i = 0; i < CATEGORIES; i++) {
        if (category_ids[i] == category) {
            return kind < catalogue[i] ? &items[i][kind] : NULL;
        }
    }
    return NULL;
}

/* Battle's fruit kinds to the Dreamcast's (enum garden_fruit), or -1 */
static int dc_fruit(int kind)
{
    switch (kind) {
    case 5:
        return GARDEN_FRUIT_HERO;
    case 6:
        return GARDEN_FRUIT_DARK;
    case 7:
        return GARDEN_FRUIT_ROUND;
    case 8:
        return GARDEN_FRUIT_TRIANGLE;
    case 9:
        return GARDEN_FRUIT_SQUARE;
    case 10:
        return GARDEN_FRUIT_HEART;
    case 11:
        return GARDEN_FRUIT_CHAO;
    case 12:
        return GARDEN_FRUIT_SMART;
    /* Battle's own, on its models (goods.h) */
    case 3:
        return goods_ready() ? GARDEN_FRUIT_STRONG : -1;
    case 4:
        return goods_ready() ? GARDEN_FRUIT_TASTY : -1;
    case 20:
        return goods_ready() ? GARDEN_FRUIT_MUSHROOM : -1;
    case 21:
        return goods_ready() ? GARDEN_FRUIT_MUSHROOM_2 : -1;
    case 22:
        return goods_ready() ? GARDEN_FRUIT_MINT_CANDY : -1;
    case 23:
        return goods_ready() ? GARDEN_FRUIT_GRAPES : -1;
    default:
        return -1;
    }
}

/* Battle's seeds to the Dreamcast's (garden_seed_models): its hero and dark
 * seeds grow the Dreamcast's first hero and dark trees. its strong, tasty,
 * round, triangle and square trees are Battle's own, not yet here */
static int dc_seed(int kind)
{
    switch (kind) {
    case 2:
        return 3;
    case 3:
        return 6;
    /* Battle's own trees (goods.h): Strong, Tasty, then Round, Triangle,
     * Square */
    case 0:
    case 1:
        return goods_ready() ? GOODS_SEED_FIRST + kind : -1;
    case 4:
    case 5:
    case 6:
        return goods_ready() ? GOODS_SEED_FIRST + kind - 2 : -1;
    default:
        return -1;
    }
}

int market_theme_flag(int kind)
{
    switch (kind) {
    case 0:
        return 103; /* Omochao */
    case 1:
        return 100; /* Amy */
    case 2:
        return 101; /* Maria */
    default:
        return -1;
    }
}

Bool market_deliverable(int category, int kind)
{
    switch (category) {
    case MARKET_EGG:
        /* Battle's egg kinds 1 to 68, on its colours and maps (goods.h) */
        return kind >= 1 && kind <= 68 && goods_ready();
    case MARKET_FRUIT:
        return dc_fruit(kind) >= 0;
    case MARKET_SEED:
        return dc_seed(kind) >= 0;
    case MARKET_HAT:
        return kind >= 3 && kind <= 15 && hats_ready();
    case MARKET_THEME:
        /* bought once: its flag set, it leaves the stock for good */
        return market_theme_flag(kind) >= 0 &&
               !flag_get(market_theme_flag(kind));
    default:
        return FALSE;
    }
}

static void add(int category, int kind)
{
    if (stock_count < MARKET_STOCK && market_deliverable(category, kind)) {
        stock[stock_count][0] = (Uint8)category;
        stock[stock_count][1] = (Uint8)kind;
        stock_count++;
    }
}

/* count of the kinds in list, each at most once, at random */
static void add_some(int category, const Sint8 *list, int length, int count)
{
    Uint8 taken[8];
    int i, pick, tries = 0;

    memset(taken, 0, sizeof(taken));
    for (i = 0; i < count && tries < 64; tries++) {
        pick = (int)(unit() * length);
        if (pick < length && !taken[pick]) {
            taken[pick] = 1;
            add(category, list[pick]);
            i++;
        }
    }
}

/* fn_73_2D14 */
#define THEME_CHANCE 0.1F /* lbl_73_rodata_D3C */

static void restock(void)
{
    Sint8 eggs[EGG_TIERS];
    int emblems = save_data.emblems;
    int tiers = 0, i, count, kind;
    Uint32 seed = save_data.date;
    const Uint8 *row;

    stock_count = 0;
    /* eggs: each tier the emblems open gives one of its three colors, by
     * the save, and past its second mark a shiny one three times in ten */
    for (i = 0; i < EGG_TIERS; i++) {
        row = rules + i * 8;
        if (be16(row) <= emblems) {
            kind = (Sint8)row[4 + (seed & 0x7fffffff) % 3];
            if (be16(row + 2) <= emblems && unit() < 0.3F) {
                kind += SHINY_KINDS;
            }
            eggs[tiers++] = (Sint8)kind;
        }
    }
    count = (int)(5.0F * unit()) + 1;
    if (count < tiers) {
        add_some(MARKET_EGG, eggs, tiers, count);
    } else {
        for (i = 0; i < tiers; i++) {
            add(MARKET_EGG, eggs[i]);
        }
    }
    /* fruit, each at its chance (lbl_73_rodata_B58) */
    for (i = 0; i < 4; i++) {
        row = rules + 0x1c8 + i * 2;
        if ((int)(100.0F * unit()) < (Sint8)row[1]) {
            add(MARKET_FRUIT, (Sint8)row[0]);
        }
    }
    /* two of the round, triangle and square fruit (B60) */
    add_some(MARKET_FRUIT, (const Sint8 *)rules + 0x1d0, 3, 2);
    /* the strong seed; seven times in ten one of the tasty, hero and dark
     * seeds (B64); two of the round, triangle and square seeds (B68) */
    add(MARKET_SEED, 0);
    if (unit() < 0.7F) {
        add(MARKET_SEED, ((const Sint8 *)rules)[0x1d4 + (int)(3.0F * unit())]);
    }
    add_some(MARKET_SEED, (const Sint8 *)rules + 0x1d8, 3, 2);
    /* hats: those the emblems open (but 13 and 14, which 12 stands for),
     * all of them under six, else five at random, 12 now and then 13 or
     * 14 */
    {
        Sint8 hats[16];
        int n = 0, k, picks = 0, tries = 0;
        const struct market_item *hat;

        for (k = 0; k < 16; k++) {
            hat = market_item(MARKET_HAT, k);
            if (hat != NULL && hat->buy > 0 && hat->emblems <= emblems &&
                k != 13 && k != 14) {
                hats[n++] = (Sint8)k;
            }
        }
        if (n < 6) {
            for (k = 0; k < n; k++) {
                add(MARKET_HAT, hats[k]);
            }
        } else {
            Uint8 taken[16];

            memset(taken, 0, sizeof(taken));
            while (picks < 5 && tries++ < 64) {
                int at = (int)(unit() * n), pick, roll;

                if (at >= n || taken[at]) {
                    continue;
                }
                taken[at] = 1;
                pick = hats[at];
                if (pick == 12) {
                    roll = (int)(31.0F * unit());
                    if (roll < 5 &&
                        market_item(MARKET_HAT, 14)->emblems <= emblems) {
                        pick = 14;
                    } else if (roll < 15 &&
                               market_item(MARKET_HAT, 13)->emblems <=
                                   emblems) {
                        pick = 13;
                    }
                }
                add(MARKET_HAT, pick);
                picks++;
            }
        }
    }
    /* the mushroom (B6C), at its chance */
    row = rules + 0x1dc;
    if ((int)(100.0F * unit()) < (Sint8)row[1]) {
        add(MARKET_FRUIT, (Sint8)row[0]);
    }
    /* the menu themes, each at THEME_CHANCE while its emblems are in
     * (fn_73_2D14: Omochao's, Amy's). Battle offers Maria's only with a
     * Game Boy Advance plugged in (fn_73_B50); the Dreamcast has none, so
     * here her emblems alone open it (ULTIMATE_TODO.md) */
    for (i = 0; i < 3; i++) {
        const struct market_item *theme = market_item(MARKET_THEME, i);

        if (theme != NULL && theme->emblems <= emblems &&
            unit() < THEME_CHANCE) {
            add(MARKET_THEME, i);
        }
    }
    stocked = TRUE;
    restock_at =
        save_data.play_time + RESTOCK_BASE + (Sint32)(RESTOCK_SPREAD * unit());
}

void market_open(void)
{
    if (!market_ready()) {
        return;
    }
    if (!stocked || save_data.play_time >= restock_at ||
        restock_at - save_data.play_time > RESTOCK_BASE + RESTOCK_SPREAD) {
        restock();
    }
}

int market_stock_count(void)
{
    return stock_count;
}

int market_stock_category(int row)
{
    return row >= 0 && row < stock_count ? stock[row][0] : 0;
}

int market_stock_kind(int row)
{
    return row >= 0 && row < stock_count ? stock[row][1] : 0;
}

void market_stock_take(int row)
{
    if (row < 0 || row >= stock_count) {
        return;
    }
    memmove(stock[row], stock[row + 1], (stock_count - row - 1) * 2);
    stock_count--;
}

Bool market_inventory_add(int category, int kind)
{
    struct garden_battle_save *b = &garden_battle_world;

    if (b->inventory_count >= MARKET_INVENTORY) {
        return FALSE;
    }
    b->inventory[b->inventory_count][0] = (Uint8)category;
    b->inventory[b->inventory_count][1] = (Uint8)kind;
    b->inventory_count++;
    return TRUE;
}

int market_inventory_count(void)
{
    return garden_battle_world.inventory_count;
}

/* one purchase into the garden at position: FALSE where the garden can't
 * take it yet (an egg into a full garden), and it waits */
static Bool deliver(int category, int kind, int area, NJS_POINT3 *position,
                    Angle yaw)
{
    NJS_VECTOR velocity;
    struct chao_gene gene;
    struct chao_save *save;

    velocity.x = 0.0F;
    velocity.y = 0.3F;
    velocity.z = 0.0F;
    /* a fruit falls 20 steps through everything before it meets the
     * ground (fruit.c's DROP_STEPS): from FRUIT_LIFT higher it ends them
     * above it, as a tree's fruit does */
    if (category == MARKET_FRUIT) {
        position->y += FRUIT_LIFT;
    }
    switch (category) {
    case MARKET_FRUIT:
        return garden_fruit_create(dc_fruit(kind), position, yaw, &velocity) !=
               NULL;
    case MARKET_SEED:
        return garden_seed_create(dc_seed(kind), position, yaw, &velocity) !=
               NULL;
    case MARKET_HAT:
        return garden_drop_headgear(HAT_FROM_BATTLE(kind), position, yaw,
                                    &velocity) != NULL;
    case MARKET_EGG:
        if (garden_chao_count(area) >= CHAO_PER_GARDEN ||
            (save = garden_unused_chao()) == NULL) {
            return FALSE;
        }
        chao_new_gene(&gene);
        /* Battle's egg kind: colour, tone, shine or jewel (goods.c) */
        goods_egg_gene(kind, &gene);
        /* its look and its shell's, kept in the record (goods.h) */
        GOODS_EGG_KIND(save) = (Uint8)kind;
        return chao_create_egg(&gene, position, EGG_RESIDENT, save) != NULL;
    }
    return TRUE; /* nothing the Dreamcast can make: let it go */
}

static void delivery_step(struct task *task)
{
    struct garden_battle_save *b = &garden_battle_world;
    int area = task->work->mode;
    NJS_POINT3 at;
    Angle yaw;
    int i, kept = 0;

    if (task->work->timer++ < DELIVERY_WAIT) {
        return;
    }
    if (player_work[0] != NULL && carried_category >= 0) {
        at = player_work[0]->pos;
        at.x -= 4.0F;
        at.y += 3.0F;
        bring_back(&at);
    }
    if (player_work[0] != NULL) {
        for (i = 0; i < b->inventory_count; i++) {
            yaw = (Angle)(i * 0x2000);
            at = player_work[0]->pos;
            at.x += 6.0F * njCos(yaw);
            at.z += 6.0F * njSin(yaw);
            at.y += 3.0F;
            if (!deliver(b->inventory[i][0], b->inventory[i][1], area, &at,
                         yaw)) {
                b->inventory[kept][0] = b->inventory[i][0];
                b->inventory[kept][1] = b->inventory[i][1];
                kept++;
            }
        }
        b->inventory_count = (Uint8)kept;
    }
    task_kill(task);
}

void market_deliver_start(int area)
{
    struct task *task;

    if (area < CHAO_AREA_NEUTRAL || area > CHAO_AREA_DARK ||
        (garden_battle_world.inventory_count == 0 && carried_category < 0)) {
        return;
    }
    task = task_create(TASK_WORK, 3, delivery_step, "MarketDelivery");
    if (task != NULL) {
        task->work->mode = (Sint8)area;
        task->work->timer = 0;
    }
}

/* an item the player carried out of a garden (Battle's lbl_59_bss_1D4FC):
 * its Dreamcast category and kind, or -1. the Black Market buys it; else
 * it comes back into the next garden */
static int carried_category = -1;
static int carried_kind;

void market_carry(struct task *held)
{
    int category;

    if (held == NULL) {
        return;
    }
    category = garden_object_category(held);
    switch (category) {
    case GARDEN_OBJECT_FRUIT:
    case GARDEN_OBJECT_SEED:
    case GARDEN_OBJECT_HEADGEAR:
        carried_category = category;
        carried_kind =
            held->work->ang.x; /* FRUIT_KIND, SEED_KIND, HEADGEAR_KIND */
        break;
    }
}

/* the Dreamcast's kinds to Battle's, for the catalogue's sell prices */
static int battle_kind(int category, int kind)
{
    int i;

    switch (category) {
    case MARKET_FRUIT:
        for (i = 0; i < 24; i++) {
            if (dc_fruit(i) == kind) {
                return i;
            }
        }
        return -1;
    case MARKET_SEED:
        for (i = 0; i < 7; i++) {
            if (dc_seed(i) == kind) {
                return i;
            }
        }
        return -1;
    case MARKET_HAT:
        /* the pumpkin and the skull are Battle's hats 1 and 2; the egg
         * shell its 16 */
        if (kind >= HAT_FIRST_BATTLE && kind <= HAT_LAST_BATTLE) {
            return HAT_TO_BATTLE(kind);
        }
        return kind == GARDEN_HEADGEAR_PUMPKIN ? 1
               : kind == GARDEN_HEADGEAR_SKULL ? 2
                                               : 16;
    }
    return -1;
}

Bool market_carried(int *category, int *kind)
{
    if (carried_category < 0) {
        return FALSE;
    }
    *category = carried_category;
    *kind = battle_kind(carried_category, carried_kind);
    return TRUE;
}

void market_carried_sold(void)
{
    carried_category = -1;
}

/* the carried item back into the garden at position */
static void bring_back(NJS_POINT3 *position)
{
    NJS_VECTOR velocity = {0.0F, 0.3F, 0.0F};

    switch (carried_category) {
    case GARDEN_OBJECT_FRUIT:
        position->y += FRUIT_LIFT;
        garden_fruit_create(carried_kind, position, 0, &velocity);
        break;
    case GARDEN_OBJECT_SEED:
        garden_seed_create(carried_kind, position, 0, &velocity);
        break;
    case GARDEN_OBJECT_HEADGEAR:
        garden_drop_headgear(carried_kind, position, 0, &velocity);
        break;
    }
    carried_category = -1;
}
