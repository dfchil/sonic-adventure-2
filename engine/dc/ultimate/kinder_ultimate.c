/* the Ultimate Edition's Kindergarten (kinder_ultimate.h) */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "chaostgkinder/rooms.h"
#include "collision/world.h"
#include "engine/dc/ultimate/kinder_ultimate.h"
#include "engine/dc/ultimate/land_blob.h"
#include "system/game_state.h"
#include "system/loader.h"
#include "system/texture.h"

/* the blob of Battle's doors (BT_KINDER_DOORS.PRS): its root is a count,
 * then each door's object and motion, in this order of their rooms */
static const Sint8 door_rooms[] = {KINDER_HOUSE,         KINDER_CORRIDOR,
                                   KINDER_BLACK_MARKET,  KINDER_CLASSROOM,
                                   KINDER_HEALTH_CENTER, KINDER_PRINCIPAL,
                                   KINDER_FORTUNE};
struct door_table {
    Uint32 count;
    struct {
        NJS_CNK_OBJECT *object;
        NJS_MOTION *motion;
    } doors[1];
};

/* Battle's object textures: 100 to the Dreamcast's 42 */
#define OBJECT_TEXTURES 100
static NJS_TEXNAME object_names[OBJECT_TEXTURES];
static NJS_TEXLIST object_texlist = {object_names, OBJECT_TEXTURES};

static Bool active;
static struct land_table *doors_blob;
static struct door_table *doors;
static struct land_table *room_land;
static Sint32 *corridor_strings;

/* each room's land blob, by its KINDER_ id */
static const char *land_file(Sint32 room)
{
    switch (room) {
    case KINDER_HOUSE:
        return "BT_KINDER_HO_LAND.PRS";
    case KINDER_CORRIDOR:
        return "BT_KINDER_CO_LAND.PRS";
    case KINDER_BLACK_MARKET:
        return "BT_KINDER_BL_LAND.PRS";
    case KINDER_CLASSROOM:
        return "BT_KINDER_CL_LAND.PRS";
    case KINDER_HEALTH_CENTER:
        return "BT_KINDER_HE_LAND.PRS";
    case KINDER_PRINCIPAL:
        return "BT_KINDER_PR_LAND.PRS";
    case KINDER_FORTUNE:
        return "BT_KINDER_FO_LAND.PRS";
    }
    return NULL;
}

void kinder_ultimate_start(void)
{
    static const char suffixes[] = "jefgsi";
    char path[32];
    int language = game_state.text_language;

    active = FALSE;
    /* the doors' blob is a land blob whose root is the door table */
    doors_blob = ultimate_land_load("BT_KINDER_DOORS.PRS");
    doors = (struct door_table *)doors_blob;
    if (doors == NULL || doors->count < sizeof(door_rooms)) {
        ultimate_land_free(doors_blob);
        doors_blob = NULL;
        doors = NULL;
        return;
    }
    texture_load_pvm("AL_BT_KINDER_OBJ_TEX", &object_texlist);
    strcpy(path, "MSGALKINDERCO_");
    path[14] =
        suffixes[language >= 0 && language < 6 ? language : 1] - 'a' + 'A';
    path[15] = '\0';
    strcat(path, ".PRS");
    corridor_strings = loader_read_prs_alloc(path);
    active = TRUE;
}

void kinder_ultimate_stop(void)
{
    if (active) {
        njReleaseTexture(&object_texlist);
    }
    ultimate_land_free(room_land);
    room_land = NULL;
    ultimate_land_free(doors_blob);
    doors_blob = NULL;
    doors = NULL;
    if (corridor_strings != NULL) {
        loader_free(corridor_strings);
        corridor_strings = NULL;
    }
    active = FALSE;
}

Bool kinder_ultimate_active(void)
{
    return active;
}

struct land_table *kinder_ultimate_land(Sint32 room)
{
    const char *file;

    ultimate_land_free(room_land);
    room_land = NULL;
    if (!active || (file = land_file(room)) == NULL) {
        return NULL;
    }
    room_land = ultimate_land_load(file);
    return room_land;
}

Bool kinder_ultimate_door(Sint32 room, NJS_CNK_OBJECT **object,
                          NJS_MOTION **motion)
{
    Uint32 i;

    if (!active) {
        return FALSE;
    }
    for (i = 0; i < doors->count; i++) {
        if (door_rooms[i] == room) {
            *object = doors->doors[i].object;
            *motion = doors->doors[i].motion;
            return *object != NULL;
        }
    }
    return FALSE;
}

NJS_CNK_OBJECT *kinder_ultimate_figure(int figure)
{
    Uint32 at = sizeof(door_rooms) + (Uint32)figure;

    if (!active || figure < 0 || at >= doors->count) {
        return NULL;
    }
    return doors->doors[at].object;
}

NJS_TEXLIST *kinder_ultimate_object_texlist(void)
{
    return &object_texlist;
}

Sint32 kinder_ultimate_corridor_entrance(Sint32 entrance)
{
    /* by the Dreamcast's door slot: house, black market, classroom, health
     * center, library (Battle's fortune house), principal. Battle's
     * entrances are house 0, black market 1, classroom 3, principal 4,
     * health center 5 and fortune house 6 */
    static const Sint8 battle[] = {0, 1, 3, 5, 6, 4};

    if (!active || entrance < 0 || entrance >= (Sint32)sizeof(battle)) {
        return entrance;
    }
    return battle[entrance];
}

const char *kinder_ultimate_corridor_text(int line)
{
    if (corridor_strings == NULL || line < 0 ||
        line >= corridor_strings[0] / 4) {
        return NULL;
    }
    return (const char *)corridor_strings + corridor_strings[line];
}
