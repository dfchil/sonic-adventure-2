/* the Ultimate Edition's Battle Chao records (ULTIMATE.md, step 3): what
 * Sonic Adventure 2: Battle keeps about the Chao world that the Dreamcast
 * file has no room for. a block after the Dreamcast world file's Chao
 * records holds the world's part; each Chao's Karate record lies in its own
 * record's unused tail (residents.h). a file the Dreamcast game wrote loads
 * with the block empty, and the Dreamcast game reads a file this port wrote
 * as its own, ignoring the block */
#ifndef ENGINE_DC_ULTIMATE_BATTLE_SAVE_H
#define ENGINE_DC_ULTIMATE_BATTLE_SAVE_H
#include <ninja.h>
#include <sg_xpt.h>

#include "chao/garden_save.h"

/* a Chao's Karate record, as Battle's AL_KARATE_PERSONAL_INFO */
struct chao_karate {
    Uint8 rank;       /* the tournament level it has cleared */
    Uint8 level;      /* its fighting level */
    Uint8 tournament; /* the tournament it is in */
    Uint8 pad;
    Uint16 battles, wins, losses, draws;
};

/* Karate's tournaments, as Battle's Beginner, Standard, Expert and Super */
#define KARATE_TOURNAMENTS 4

/* an object Battle keeps in a garden between visits: fruit, seeds, hats,
 * toys and eggs, from the Black Market or the garden itself */
#define GARDEN_ITEM_NONE 0
struct garden_item_save {
    Uint8 category; /* GARDEN_ITEM_NONE for an empty slot */
    Uint8 kind;
    Uint8 garden;   /* CHAO_AREA_ of the garden it lies in */
    Uint8 pad;
    NJS_POINT3 position;
};
/* the items each garden keeps */
#define GARDEN_ITEMS 24

/* the Black Market's goods, each a bit once on sale */
#define MARKET_GOODS_WORDS 8
/* the purchases the inventory holds (Battle's "You can carry up to %d
 * items") */
#define MARKET_INVENTORY 24

#define BATTLE_SAVE_MAGIC 0x31544c42 /* "BLT1" */
struct garden_battle_save {
    Uint32 magic;
    Uint32 size; /* sizeof(struct garden_battle_save) when written */
    /* by tournament, 1 once a Chao has won it */
    Uint8 karate_cleared[KARATE_TOURNAMENTS];
    Uint32 market_open[MARKET_GOODS_WORDS];
    Uint32 market_bought[MARKET_GOODS_WORDS];
    struct garden_item_save items[CHAO_GARDENS][GARDEN_ITEMS];
    /* the Black Market's purchases, as (Battle category, kind), until a
     * garden takes them (engine/dc/ultimate/market.h). it fills what were
     * reserved bytes, so a file written before it reads as empty */
    Uint8 inventory_count;
    Uint8 inventory_pad;
    Uint8 inventory[MARKET_INVENTORY][2];
    Uint8 reserved[64 - 2 - MARKET_INVENTORY * 2];
};

extern struct garden_battle_save garden_battle_world;

/* empty the block, as a new garden or a Dreamcast file starts it */
void garden_battle_init(void);
/* take the block from a world file's bytes after its Chao records: size of
 * them, 0 for a Dreamcast file. a block whose magic or size is wrong starts
 * empty */
void garden_battle_unpack(const void *bytes, Uint32 size);
/* the Karate record in a Chao's saved record */
struct chao_save;
struct chao_karate *garden_karate_record(struct chao_save *save);

#endif
