/* Battle's extra emblems (emblems.h) */
#include <sg_xpt.h>

#include "engine/dc/ultimate/emblems.h"
#include "save/save.h"

/* their bytes in save_data.unk_2c: the ring bank takes 0 to 3 */
#define AWARD_BYTE 4
#define KARATE_BYTE 5

Bool ultimate_karate_emblem(int level)
{
    if (level < 0 || level >= ULTIMATE_KARATE_LEVELS) {
        return FALSE;
    }
    return save_data.unk_2c[KARATE_BYTE + level] != 0;
}

Bool ultimate_karate_emblem_set(int level)
{
    if (level < 0 || level >= ULTIMATE_KARATE_LEVELS ||
        save_data.unk_2c[KARATE_BYTE + level] != 0) {
        return FALSE;
    }
    save_data.unk_2c[KARATE_BYTE + level] = 1;
    save_award();
    return TRUE;
}

Bool ultimate_award(void)
{
    return save_data.unk_2c[AWARD_BYTE] != 0;
}

void ultimate_set_award(Bool on)
{
    save_data.unk_2c[AWARD_BYTE] = (Uint8)(on ? 1 : 0);
}
