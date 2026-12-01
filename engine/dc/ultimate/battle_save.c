/* the Battle Chao records (battle_save.h) */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "engine/dc/ultimate/battle_save.h"
#include "chao/residents.h"

struct garden_battle_save garden_battle_world;

void garden_battle_init(void)
{
    memset(&garden_battle_world, 0, sizeof(garden_battle_world));
    garden_battle_world.magic = BATTLE_SAVE_MAGIC;
    garden_battle_world.size = sizeof(garden_battle_world);
}

void garden_battle_unpack(const void *bytes, Uint32 size)
{
    struct garden_battle_save block;
    int garden;
    int slot;

    if (bytes == NULL || size < sizeof(block)) {
        garden_battle_init();
        return;
    }
    memcpy(&block, bytes, sizeof(block));
    if (block.magic != BATTLE_SAVE_MAGIC || block.size != sizeof(block)) {
        garden_battle_init();
        return;
    }
    /* an item that names no garden it can lie in is dropped */
    for (garden = 0; garden < CHAO_GARDENS; garden++) {
        for (slot = 0; slot < GARDEN_ITEMS; slot++) {
            if (block.items[garden][slot].garden > 7) {
                block.items[garden][slot].category = GARDEN_ITEM_NONE;
            }
        }
    }
    garden_battle_world = block;
}

struct chao_karate *garden_karate_record(struct chao_save *save)
{
    if (save == NULL) {
        return NULL;
    }
    return (struct chao_karate *)save->record.saved.karate;
}
