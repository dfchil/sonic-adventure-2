/* Keep each source separately: unchanged records retain their taint. */
#include <string.h>
#include "engine/dc/ultimate/toggles.h"
#define SOURCES                                                                \
    (SAVE_STAGES + SAVE_CART_STAGES + SAVE_KART_RECORDS + SAVE_BOSS_TOTALS)
static Uint8 snapshots[SOURCES][sizeof(struct save_record)];
static Bool snapped;
static const void *source(int n, int *size)
{
    *size = sizeof(struct save_record);
    if (n < SAVE_STAGES) {
        return &save_data.stages[n].records[0][0];
    }
    n -= SAVE_STAGES;
    if (n < SAVE_CART_STAGES) {
        return &save_data.cart_stage[n].records[0][0];
    }
    n -= SAVE_CART_STAGES;
    if (n < SAVE_KART_RECORDS) {
        *size = sizeof(struct save_kart_time);
        return &save_data.kart_records[n].best[0];
    }
    return &save_data.boss_totals[n - SAVE_KART_RECORDS].records[0][0];
}
static Uint8 *taint_byte(int n, int *mask)
{
    if (n < SAVE_STAGES) {
        *mask = 1 << (n % 8);
        return ULT_BLOCK + 0x88 + n / 8;
    }
    *mask = 1 << (n - SAVE_STAGES);
    return ULT_BLOCK + 0x8e;
}
static Bool changed(int n)
{
    int size;
    const void *p = source(n, &size);
    return snapped && memcmp(snapshots[n], p, size) != 0;
}
void ultimate_taint_snapshot(void)
{
    int n, size;
    for (n = 0; n < SOURCES; ++n) {
        const void *p = source(n, &size);
        memcpy(snapshots[n], p, size);
    }
    snapped = TRUE;
}
void ultimate_taint_judge(void)
{
    int n, mask;
    for (n = 0; n < SOURCES; ++n) {
        if (changed(n)) {
            Uint8 *b = taint_byte(n, &mask);
            *b = (*b & ~mask) | (ultimate_toggles_tainted() ? mask : 0);
        }
    }
}
Bool ultimate_tainted(enum ultimate_taint kind, int index)
{
    int n, mask;
    Uint8 *b;
    static const int starts[] = {0, SAVE_STAGES, SAVE_STAGES + SAVE_CART_STAGES,
                                 SAVE_STAGES + SAVE_CART_STAGES +
                                     SAVE_KART_RECORDS};
    static const int counts[] = {SAVE_STAGES, SAVE_CART_STAGES,
                                 SAVE_KART_RECORDS, SAVE_BOSS_TOTALS};
    if (kind < TAINT_STAGE || kind > TAINT_BOSS || index < 0 ||
        index >= counts[kind]) {
        return TRUE;
    }
    n = starts[kind] + index;
    if (changed(n)) {
        return ultimate_toggles_tainted();
    }
    b = taint_byte(n, &mask);
    return (*b & mask) != 0;
}
