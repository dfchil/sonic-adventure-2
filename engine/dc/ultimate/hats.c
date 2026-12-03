/* Battle's hats (hats.h): its loose and worn models (BT_HATS.PRS, from
 * ChaoMain; per kind its loose object, then its worn objects) on its hat
 * textures (AL_BT_HAT_TEX.PRS: AL_BODY's 69 to 95 at their own ids, which the
 * models name), drawn as fn_59_52FDC and fn_59_2D5D8 draw them */
#include <ninja.h>
#include <sg_xpt.h>

#include "engine/dc/pvm.h"
#include "engine/dc/ultimate/hats.h"
#include "engine/dc/ultimate/land_blob.h"
#include "system/areas.h"
#include "system/loader.h"

#define HAT_TEXTURES 27 /* AL_BODY's 69 to 95, as 0 to 26 */
#define BATTLE_KINDS 13 /* 3 to 15 */
#define OBJECTS 28

/* per Battle kind 3 to 15: its loose object's index, its first worn
 * object's and how many it has */
static const Uint8 layout[BATTLE_KINDS][3] = {
    {0, 1, 1},   {2, 3, 1},   {4, 5, 1},   {6, 7, 1},   {8, 9, 1},
    {10, 11, 1}, {12, 13, 3}, {16, 17, 1}, {18, 19, 1}, {20, 21, 1},
    {22, 23, 1}, {24, 25, 1}, {26, 27, 1}};

static NJS_TEXNAME names[HAT_TEXTURES];
static NJS_TEXLIST textures = {names, HAT_TEXTURES};
static Uint32 *blob; /* a count, then (object, motion) pairs */
static Bool ready;
/* how far hats_load got: 1 the models failed, 2 their count, 3 the
 * textures, 4 ready (for debugging on the console) */
Sint32 hats_status;

void hats_load(void)
{
    Sint32 size;

    ready = FALSE;
    hats_status = 1;
    blob = (Uint32 *)ultimate_land_load("BT_HATS.PRS");
    if (blob == NULL || blob[0] != OBJECTS) {
        if (blob != NULL) {
            hats_status = 2;
        }
        hats_release();
        return;
    }
    hats_status = 3;
    size = loader_read_prs_buffer("AL_BT_HAT_TEX.PRS", WORK_AREA,
                                  WORK_AREA_END - WORK_AREA);
    if (size < 0 ||
        !texture_load_pvm_memory(WORK_AREA, (Uint32)size, &textures)) {
        hats_release();
        return;
    }
    hats_status = 4;
    ready = TRUE;
}

void hats_release(void)
{
    if (ready) {
        njReleaseTexture(&textures);
    }
    ready = FALSE;
    if (blob != NULL) {
        ultimate_land_free((struct land_table *)blob);
        blob = NULL;
    }
}

Bool hats_ready(void)
{
    return ready;
}

static NJS_CNK_OBJECT *object(int index)
{
    return (NJS_CNK_OBJECT *)blob[1 + index * 2];
}

static const Uint8 *entry(int kind)
{
    int battle = HAT_TO_BATTLE(kind);

    if (!ready || kind < HAT_FIRST_BATTLE || kind > HAT_LAST_BATTLE) {
        return NULL;
    }
    return layout[battle - 3];
}

/* TRUE where a model of object's tree has an environment-mapped strip */
static Bool has_env(NJS_CNK_OBJECT *object)
{
    Sint16 *cursor;
    int type;

    for (; object != NULL; object = object->sibling) {
        cursor = object->model != NULL ? object->model->plist : NULL;
        while (cursor != NULL) {
            type = *cursor & 0xff;
            if (type == NJD_CE) {
                break;
            } else if (type < NJD_TINYOFF) {
                cursor++;
            } else if (type < NJD_MATOFF) {
                cursor += 2;
            } else if (type < NJD_VERTOFF) {
                cursor += 2 + (Uint16)cursor[1];
            } else if (type >= NJD_STRIPOFF) {
                if (*cursor & NJD_FST_ENV) {
                    return TRUE;
                }
                cursor += 2 + (Uint16)cursor[1];
            } else {
                break;
            }
        }
        if (has_env(object->child)) {
            return TRUE;
        }
    }
    return FALSE;
}

/* Battle draws every hat by one drawer, which maps the pan's metal by its
 * environment (fn_8011D20C); here the easy drawer leaves an environment strip
 * plain, so such an object draws simply, as the Chao's jewels do */
static void draw(NJS_CNK_OBJECT *object)
{
    if (has_env(object)) {
        njCnkSimpleDrawObject(object);
    } else {
        njCnkEasyDrawObject(object);
    }
}

Bool hats_draw_loose(int kind)
{
    const Uint8 *e = entry(kind);

    if (e == NULL) {
        return FALSE;
    }
    njSetTexture(&textures);
    draw(object(e[0]));
    return TRUE;
}

Bool hats_draw_worn(int kind)
{
    const Uint8 *e = entry(kind);
    int i;

    if (e == NULL) {
        return FALSE;
    }
    njSetTexture(&textures);
    for (i = 0; i < e[2]; i++) {
        draw(object(e[1] + i));
    }
    return TRUE;
}
