/* Battle's ring bank (ring_bank.h) */
#include <sg_xpt.h>
#include <string.h>

#include "engine/dc/ultimate/ring_bank.h"
#include "save/save.h"

static Sint32 read_bank(void)
{
    Sint32 rings;

    memcpy(&rings, save_data.unk_2c, sizeof(rings));
    if (rings < 0 || rings > RING_BANK_MOST) {
        rings = 0;
    }
    return rings;
}

static void write_bank(Sint32 rings)
{
    memcpy(save_data.unk_2c, &rings, sizeof(rings));
}

Sint32 ring_bank(void)
{
    return read_bank();
}

void ring_bank_add(Sint32 rings)
{
    Sint32 bank = read_bank();

    if (rings <= 0) {
        return;
    }
    bank = rings > RING_BANK_MOST - bank ? RING_BANK_MOST : bank + rings;
    write_bank(bank);
}

Bool ring_bank_spend(Sint32 rings)
{
    Sint32 bank = read_bank();

    if (rings < 0 || rings > bank) {
        return FALSE;
    }
    write_bank(bank - rings);
    return TRUE;
}
