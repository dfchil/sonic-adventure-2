/* Battle's Chao motions (chao_motions.h): the Dreamcast's chao_motion_table,
 * then Battle's entries 576 to 621 (BT_CHAO_MOTION_TABLE.PRS, ChaoMain's
 * lbl_59_data_2EB360 raw) with their motions (BT_CHAO_MOTIONS.PRS, from
 * ChaoMotionsD, a relocatable blob) */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "chao/motion_ids.h"
#include "draw/motion.h"
#include "engine/dc/ultimate/chao_motions.h"
#include "engine/dc/ultimate/land_blob.h"
#include "system/loader.h"

extern struct motion_table_entry chao_motion_table[CHAO_ANIM_COUNT];

#define BATTLE_ONLY (BATTLE_CHAO_MOTIONS - CHAO_ANIM_COUNT)
#define ENTRY_BYTES 28

static struct motion_table_entry table[BATTLE_CHAO_MOTIONS];
static void *motions; /* the blob: a count, then the motions */
static Bool ready;

static Uint32 be32(const Uint8 *at)
{
    return ((Uint32)at[0] << 24) | ((Uint32)at[1] << 16) | ((Uint32)at[2] << 8) | at[3];
}

void chao_motions_load(void)
{
    Uint8 *raw;
    Uint32 *root, word;
    int i;

    ready = FALSE;
    raw = loader_read_prs_alloc("BT_CHAO_MOTION_TABLE.PRS");
    if (raw == NULL) {
        return;
    }
    motions = (void *)ultimate_land_load("BT_CHAO_MOTIONS.PRS");
    root = motions;
    if (root == NULL || root[0] != BATTLE_ONLY) {
        loader_free(raw);
        chao_motions_release();
        return;
    }
    memcpy(table, chao_motion_table, sizeof(chao_motion_table));
    for (i = 0; i < BATTLE_ONLY; i++) {
        const Uint8 *at = raw + i * ENTRY_BYTES;
        struct motion_table_entry *e = &table[CHAO_ANIM_COUNT + i];

        e->motion = (NJS_MOTION *)root[1 + i];
        e->mode = (Uint16)(be32(at + 4) >> 16);
        e->pose = (Uint16)be32(at + 4);
        e->next = (Sint32)be32(at + 8);
        e->link_frames = (Sint32)be32(at + 12);
        word = be32(at + 16);
        memcpy(&e->start, &word, 4);
        word = be32(at + 20);
        memcpy(&e->end, &word, 4);
        word = be32(at + 24);
        memcpy(&e->speed, &word, 4);
    }
    loader_free(raw);
    ready = TRUE;
}

void chao_motions_release(void)
{
    ready = FALSE;
    if (motions != NULL) {
        ultimate_land_free((struct land_table *)motions);
        motions = NULL;
    }
}

struct motion_table_entry *chao_motions_table(void)
{
    return ready ? table : chao_motion_table;
}

int chao_motions_count(void)
{
    return ready ? BATTLE_CHAO_MOTIONS : CHAO_ANIM_COUNT;
}
