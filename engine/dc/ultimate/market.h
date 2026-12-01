/* Battle's Black Market (ULTIMATE.md, step 6): its catalogue, its stock
 * (Battle's fn_73_2D14), the inventory of what was bought, and the
 * delivery of it into the gardens */
#ifndef ENGINE_DC_ULTIMATE_MARKET_H
#define ENGINE_DC_ULTIMATE_MARKET_H
#include <sg_xpt.h>

/* Battle's item categories (its ChaoItemCategory) */
#define MARKET_EGG 1
#define MARKET_FRUIT 3
#define MARKET_SEED 7
#define MARKET_HAT 9
#define MARKET_THEME 16

/* Battle's BlackMarketItemAttributes */
struct market_item {
    Sint32 buy, sell;
    Sint16 emblems; /* needed to stock it; 999 never stocked */
    Sint16 name, description; /* MsgAlItem's lines */
    Sint16 pad;
};

#define MARKET_STOCK 32

/* read the catalogue and the stock rules, at the Chao world's start: the
 * market stays shut on a disc without them */
void market_load(void);
Bool market_ready(void);
/* category's item kind, or NULL */
const struct market_item *market_item(int category, int kind);
/* restock where Battle's timer ran out, as the market's door opens */
void market_open(void);
int market_stock_count(void);
/* the stock's goods, by row */
int market_stock_category(int row);
int market_stock_kind(int row);
void market_stock_take(int row);
/* whether a garden can take the item (the Dreamcast has it) */
Bool market_deliverable(int category, int kind);
/* a menu theme's game flag (Battle's: Omochao 103, Amy 100, Maria 101;
 * advertise/options.c unlocks the theme by it), or -1 */
int market_theme_flag(int kind);
/* add to the inventory: FALSE where it's full */
Bool market_inventory_add(int category, int kind);
int market_inventory_count(void);
/* a garden area's step: the inventory goes into the garden by the player */
void market_deliver_start(int area);

/* the player leaves a garden holding held: a fruit, seed or hat is
 * remembered, for the Black Market to buy or the next garden to take back */
struct task;
void market_carry(struct task *held);
/* the carried item as Battle's category and kind (-1 a kind Battle has
 * not): FALSE where none */
Bool market_carried(int *category, int *kind);
void market_carried_sold(void);

#endif
