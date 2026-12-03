/* Battle's 2P stages as variants of the Dreamcast's (battle_stage.h).
 * ~/.local/state/sa2-ultimate/battle_2p_map.md lists each one's files */
#include <ninja.h>
#include <sg_xpt.h>
#include <stdio.h>
#include <string.h>

#include "collision/world.h"
#include "engine/dc/ultimate/battle_stage.h"
#include "engine/dc/ultimate/land_blob.h"
#include "stage/stage.h"
#include "system/areas.h"
#include "system/game_state.h"
#include "system/loader.h"

struct variant {
    Sint8 battle, base;
    const char *land; /* BT_LANDnn.PRS: its land blob, on LANDTXnn.PRS */
    const char *music; /* Battle's 2P track, or NULL for the base's */
    Uint32 room; /* the land's bytes below DEMO_AREA, or 0 for LAND_ROOM */
};

static const struct variant variants[] = {
    {46, 18, "BT_LAND46.PRS", NULL}, /* Dry Lagoon 2P */
    {47, 23, "BT_LAND47.PRS", "btl_hb.adx"}, /* Pyramid Race */
    {48, 23, "BT_LAND48.PRS", "btl_hb.adx"}, /* Hidden Base 2P */
    {49, 7, "BT_LAND49.PRS", NULL}, /* Pool Quest */
    {50, 44, "BT_LAND50.PRS", NULL}, /* Planet Quest */
    {51, 12, "BT_LAND51.PRS", "btl_wb.adx"}, /* Deck Race */
    {55, 27, "BT_LAND55.PRS", NULL}, /* Lost Colony 2P */
    {56, 29, "BT_LAND56.PRS", NULL}, /* Eternal Engine 2P */
    {57, 10, "BT_LAND57.PRS", "btl_mh.adx"}, /* Metal Harbor 2P */
    {58, 11, "BT_LAND58.PRS", "btl_ig.adx"}, /* Iron Gate 2P */
    {59, 25, "BT_LAND59.PRS", NULL}, /* Death Chamber 2P */
    /* Grind Race's land takes 2.5 MB; Pyramid Cave's module ends 4.6 MB
     * below DEMO_AREA */
    {54, 28, "BT_LAND54.PRS", "btl_pc.adx", 0x290000},
    /* Downtown Race's land takes 2.4 MB; City Escape's module ends 3.8 MB
     * below DEMO_AREA */
    {52, 13, "BT_LAND52.PRS", "btl_ce.adx", 0x280000},
};
#define VARIANTS (sizeof(variants) / sizeof(variants[0]))

/* the stage's model area runs from its module's end to DEMO_AREA; the land
 * takes its top LAND_ROOM (or the variant's room), below which the land and
 * its objects build. world_build_land stops BUILD_RESERVE short of it, for
 * the stage's own builds after the land's, which have no bound */
#define LAND_ROOM 0x200000
#define BUILD_RESERVE 0x80000

static const struct variant *chosen;
static struct land_table *placed; /* the variant's land, once read */
static struct land_table *replaced; /* the land it stands in for */

int battle_stage_choose(int battle)
{
    Uint32 i;

    chosen = NULL;
    placed = NULL;
    replaced = NULL;
    if (battle == 0) {
        return -1;
    }
    for (i = 0; i < VARIANTS; i++) {
        if (variants[i].battle == battle) {
            chosen = &variants[i];
            return chosen->base;
        }
    }
    return -1;
}

int battle_stage_current(void)
{
    return chosen != NULL ? chosen->battle : 0;
}

int battle_stage_file_number(int stage)
{
    return chosen != NULL && stage == chosen->base ? chosen->battle : stage;
}

static Uint32 land_room(void)
{
    return chosen != NULL && chosen->room != 0 ? chosen->room : LAND_ROOM;
}

static Uint8 *land_start(void)
{
    return DEMO_AREA - land_room();
}

Uint8 *battle_stage_build_end(void)
{
    return placed != NULL ? land_start() - BUILD_RESERVE : DEMO_AREA;
}

struct land_table *battle_stage_land(struct land_table *own)
{
    if (chosen == NULL || own == NULL) {
        return own;
    }
    if (placed == NULL) {
        placed = ultimate_blob_place(chosen->land, land_start(), land_room(),
                                     sizeof(struct land_table));
        if (placed == NULL) {
            /* the Dreamcast's own land plays where Battle's doesn't load */
            chosen = NULL;
            return own;
        }
        replaced = own;
    }
    return own == replaced ? placed : own;
}

NJS_TEXLIST *battle_stage_texlist(NJS_TEXLIST *texlist)
{
    if (placed != NULL && replaced != NULL && texlist == replaced->texlist) {
        return placed->texlist;
    }
    return texlist;
}

/* the variants whose lights differ from their base's (BT_STGnn_LIGHT.BIN,
 * Battle's stgnn_light.bin from big-endian) */
static const Sint8 own_lights[] = {54, 58};

const char *battle_stage_light(const char *name)
{
    static char own[24];
    char base[24];
    Uint32 i;

    if (chosen == NULL || placed == NULL) {
        return name;
    }
    sprintf(base, "stg%02d_light.bin", chosen->base);
    for (i = 0; i < sizeof(own_lights); i++) {
        if (own_lights[i] == chosen->battle && strcmp(name, base) == 0) {
            sprintf(own, "BT_STG%02d_LIGHT.BIN", chosen->battle);
            return own;
        }
    }
    return name;
}

/* Battle's 2P tracks for the Dreamcast's own stages, in place of each one's
 * track (battle_2p_map.md, 1.3: stg04, 14, 15, 17 and 45's modules play
 * them; the module plays its btl_ track in 2P alone) */
static const struct {
    const char *own, *battle;
} two_player_tracks[] = {
    {"w_jungl.adx", "btl_wj.adx"}, {"r_hwy.adx", "btl_rh.adx"},
    {"w_bed.adx", "btl_wb.adx"},   {"m_street.adx", "btl_rh.adx"},
    {"s_ocean.adx", "btl_so.adx"},
};

static Bool same_name(const char *a, const char *b)
{
    char x, y;

    do {
        x = *a++;
        y = *b++;
        if (x >= 'A' && x <= 'Z') {
            x += 'a' - 'A';
        }
        if (y >= 'A' && y <= 'Z') {
            y += 'a' - 'A';
        }
        if (x != y) {
            return FALSE;
        }
    } while (x != 0);
    return TRUE;
}

Sint8 *battle_stage_select_cursor(void)
{
    static Sint8 cursor[4];

    return cursor;
}

const char *battle_stage_music(const char *name)
{
    Uint32 i;

    if (chosen != NULL && chosen->music != NULL) {
        return chosen->music;
    }
    if (game_state.two_players != 0 && name != NULL) {
        for (i = 0;
             i < sizeof(two_player_tracks) / sizeof(two_player_tracks[0]);
             i++) {
            if (same_name(name, two_player_tracks[i].own)) {
                return two_player_tracks[i].battle;
            }
        }
    }
    return name;
}

/* BT_INTROS.BIN's records (tools/battle/assets.py, intros) */
struct battle_place {
    Sint16 stage;
    Sint16 ang_y[2];
    Sint16 pad;
    NJS_POINT3 pos[2];
};
#define INTRO_TABLES 6
#define INTRO_END 91 /* a table's last record */
static struct battle_place *intros;
static Sint32 intro_records;
static Bool intros_read;

static const struct battle_place *find_intro(int table, int stage)
{
    Sint32 i;
    int t = 0;

    if (!intros_read) {
        intros_read = TRUE;
        intros = loader_read_alloc("BT_INTROS.BIN");
        intro_records = intros != NULL
                            ? (Sint32)(loader_file_size("BT_INTROS.BIN") /
                                       sizeof(struct battle_place))
                            : 0;
    }
    for (i = 0; i < intro_records && t <= table; i++) {
        if (intros[i].stage == INTRO_END) {
            t++;
        } else if (t == table && intros[i].stage == stage) {
            return &intros[i];
        }
    }
    return NULL;
}

Bool battle_stage_intro(int table, int player, Bool dc_has, Sint32 *ang_y,
                        NJS_POINT3 *pos)
{
    const struct battle_place *place;
    int stage = stage_current_id();

    if (table < 0 || table >= INTRO_TABLES || player < 0 || player > 1) {
        return FALSE;
    }
    if (chosen != NULL && stage == chosen->base) {
        place = find_intro(table, chosen->battle);
    } else if (!dc_has) {
        place = find_intro(table, stage);
    } else {
        return FALSE;
    }
    if (place == NULL) {
        return FALSE;
    }
    *ang_y = place->ang_y[player];
    *pos = place->pos[player];
    return TRUE;
}

/* BT_STARTS.BIN's records (tools/battle/assets.py, starts) */
struct battle_start {
    Sint16 stage;
    Sint16 ang_y[3];
    NJS_POINT3 pos[3];
};
#define START_TABLES 9
static struct battle_start *starts;
static Sint32 start_records;
static Bool starts_read;

Bool battle_stage_start(int table, int place, Bool dc_has, Sint32 *ang_y,
                        NJS_POINT3 *pos)
{
    int stage = stage_current_id();
    int want, t = 0;
    Sint32 i;

    if (table < 0 || table >= START_TABLES || place < 0 || place > 2) {
        return FALSE;
    }
    if (chosen != NULL && stage == chosen->base) {
        want = chosen->battle;
    } else if (!dc_has) {
        want = stage;
    } else {
        return FALSE;
    }
    if (!starts_read) {
        starts_read = TRUE;
        starts = loader_read_alloc("BT_STARTS.BIN");
        start_records = starts != NULL
                            ? (Sint32)(loader_file_size("BT_STARTS.BIN") /
                                       sizeof(struct battle_start))
                            : 0;
    }
    for (i = 0; i < start_records && t <= table; i++) {
        if (starts[i].stage == INTRO_END) {
            t++;
        } else if (t == table && starts[i].stage == want) {
            *ang_y = starts[i].ang_y[place];
            *pos = starts[i].pos[place];
            return TRUE;
        }
    }
    return FALSE;
}
