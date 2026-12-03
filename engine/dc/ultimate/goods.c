/* Battle's new garden goods (goods.h), loaded as hats.c loads the hats */
#include <ninja.h>
#include <sg_xpt.h>

#include "chao/identity.h"
#include "engine/dc/pvm.h"
#include "engine/dc/ultimate/goods.h"
#include "engine/dc/ultimate/land_blob.h"
#include "system/areas.h"
#include "draw/lines.h"
#include "system/loader.h"
#include "system/util.h"

#define GOODS_TEXTURES 23 /* assets.py's GOODS_TEXTURES */

static NJS_TEXNAME names[GOODS_TEXTURES];
static NJS_TEXLIST textures = {names, GOODS_TEXTURES};
static Uint32 *blob; /* a count, then (object, motion) pairs */
static Bool ready;
#define JEWEL_TEXTURES 18 /* 16 jewels, the shine, the white */
static NJS_TEXNAME jewel_names[JEWEL_TEXTURES];
static NJS_TEXLIST jewels = {jewel_names, JEWEL_TEXTURES};
static Bool jewels_ready;

void goods_load(void)
{
    Sint32 size;

    ready = FALSE;
    blob = (Uint32 *)ultimate_land_load("BT_GOODS.PRS");
    if (blob == NULL || blob[0] != GOODS_OBJECTS) {
        goods_release();
        return;
    }
    size = loader_read_prs_buffer("AL_BT_GOODS_TEX.PRS", WORK_AREA,
                                  WORK_AREA_END - WORK_AREA);
    if (size < 0 ||
        !texture_load_pvm_memory(WORK_AREA, (Uint32)size, &textures)) {
        goods_release();
        return;
    }
    ready = TRUE;
    size = loader_read_prs_buffer("AL_BT_JEWEL_TEX.PRS", WORK_AREA,
                                  WORK_AREA_END - WORK_AREA);
    jewels_ready =
        size >= 0 && texture_load_pvm_memory(WORK_AREA, (Uint32)size, &jewels);
}

NJS_TEXLIST *goods_jewel_texlist(void)
{
    return jewels_ready ? &jewels : NULL;
}

void goods_release(void)
{
    if (ready) {
        njReleaseTexture(&textures);
    }
    if (jewels_ready) {
        njReleaseTexture(&jewels);
    }
    ready = FALSE;
    jewels_ready = FALSE;
    if (blob != NULL) {
        ultimate_land_free((struct land_table *)blob);
        blob = NULL;
    }
}

Bool goods_ready(void)
{
    return ready;
}

NJS_CNK_OBJECT *goods_object(int index)
{
    if (!ready || index < 0 || index >= GOODS_OBJECTS) {
        return NULL;
    }
    return (NJS_CNK_OBJECT *)blob[1 + index * 2];
}

void goods_set_texture(void)
{
    njSetTexture(&textures);
}

NJS_TEXLIST *goods_texlist(void)
{
    return &textures;
}

/* Battle's seed objects for Strong, Tasty, Round, Triangle and Square */
static const Uint8 seeds[GOODS_SEED_KINDS] = {
    GOODS_SEED_STRONG, GOODS_SEED_TASTY, GOODS_SEED_ROUND, GOODS_SEED_TRIANGLE,
    GOODS_SEED_SQUARE};

NJS_CNK_OBJECT *goods_seed(int seed_kind)
{
    if (!GOODS_SEED_IS_BATTLE(seed_kind)) {
        return NULL;
    }
    return goods_object(seeds[seed_kind - GOODS_SEED_FIRST]);
}

NJS_CNK_OBJECT *goods_tree(int seed_kind, int which)
{
    if (!GOODS_SEED_IS_BATTLE(seed_kind) || which < 0 || which > 2) {
        return NULL;
    }
    return goods_object(GOODS_TREE_STRONG + (seed_kind - GOODS_SEED_FIRST) * 3 +
                        which);
}

void goods_egg_gene(int egg_kind, struct chao_gene *gene)
{
    int color = 0, texture = 0, shiny = 0, mono = 0, k = egg_kind;

    if (k >= 1 && k <= 13) {
        color = k, mono = 1;
    } else if (k >= 14 && k <= 26) {
        color = k - 13;
    } else if (k == 27) {
        shiny = 1;
    } else if (k >= 28 && k <= 40) {
        color = k - 27, mono = 1, shiny = 1;
    } else if (k >= 41 && k <= 53) {
        color = k - 40, shiny = 1;
    } else if (k >= 54 && k <= 68) {
        texture = BATTLE_JEWEL(k - 53);
    }
    gene->color[0] = gene->color[1] =
        (Uint8)(color ? BATTLE_BODY_COLOR(color) | (mono ? BATTLE_MONOTONE : 0)
                      : 0);
    gene->texture[0] = gene->texture[1] = (Uint8)texture;
    gene->shiny[0] = gene->shiny[1] = (Uint8)shiny;
}

/* Battle's 13 colours (ChaoMain data + 0x30) */
static const Uint32 battle_colors[13] = {
    0xffffff00, 0xffffffff, 0xff966400, 0xff00d2fa, 0xffff78e6,
    0xff3c46ff, 0xff8c8c8c, 0xff009600, 0xffff0000, 0xffaaff00,
    0xffb400ff, 0xffff7d00, 0xff373737};

#define LOOK_EDITS 512
static Sint16 *edit_at[LOOK_EDITS];
static Sint16 edit_old[LOOK_EDITS];
static int edits;

static void change(Sint16 *at, Sint16 value)
{
    if (edits < LOOK_EDITS) {
        edit_at[edits] = at;
        edit_old[edits] = *at;
        edits++;
        *at = value;
    }
}

/* color 0 leaves the material, texture -1 the texture ids */
static void look_model(NJS_CNK_MODEL *model, Uint32 color, int texture,
                       Bool env)
{
    Sint16 *cursor;
    int type;

    if (model == NULL || model->plist == NULL) {
        return;
    }
    cursor = model->plist;
    for (;;) {
        type = *cursor & 0xff;
        if (type == NJD_CE) {
            return;
        } else if (type < NJD_TINYOFF) {
            cursor++;
        } else if (type < NJD_MATOFF) {
            if (type == NJD_CT_TID && texture >= 0) {
                change(cursor + 1, (Sint16)((cursor[1] & ~0x1fff) | texture));
            }
            cursor += 2;
        } else if (type < NJD_VERTOFF) {
            /* a material: its diffuse first where it has one */
            if ((type & 1) && color != 0) {
                change(cursor + 2, (Sint16)(color & 0xffff));
                change(cursor + 3, (Sint16)(color >> 16));
            }
            cursor += 2 + (Uint16)cursor[1];
        } else if (type >= NJD_STRIPOFF) {
            if (env) {
                change(cursor, (Sint16)(*cursor | NJD_FST_ENV));
            } else if (texture >= 0) {
                change(cursor, (Sint16)(*cursor & ~NJD_FST_ENV));
            }
            cursor += 2 + (Uint16)cursor[1];
        } else {
            return; /* nothing else belongs in a polygon list */
        }
    }
}

static void look_object(NJS_CNK_OBJECT *object, Uint32 color, int texture,
                        Bool env)
{
    for (; object != NULL; object = object->sibling) {
        look_model(object->model, color, texture, env);
        look_object(object->child, color, texture, env);
    }
}

static Uint32 look_color; /* the constant material the look draws with */
/* the draw control's material bits as begin found them, which end puts back */
static Uint32 look_control;
#define LOOK_CONTROL                                                           \
    (NJD_CONTROL_3D_CONSTANT_MATERIAL |                                        \
     NJD_CONTROL_3D_CONSTANT_TEXTURE_MATERIAL)

static int look(int egg_kind, NJS_CNK_OBJECT *object, NJS_CNK_MODEL *model)
{
    int k = egg_kind, texture = -1;
    Uint32 color = 0;
    Bool env = FALSE;

    if (k >= 1 && k <= 13) {
        color = battle_colors[k - 1], texture = BATTLE_WHITE_TEXTURE;
    } else if (k >= 14 && k <= 26) {
        color = battle_colors[k - 14];
    } else if (k >= 28 && k <= 40) {
        color = battle_colors[k - 28], texture = BATTLE_WHITE_TEXTURE;
    } else if (k >= 41 && k <= 53) {
        color = battle_colors[k - 41];
    } else if (k >= 54 && k <= 68) {
        color = 0xffffffff, texture = BATTLE_JEWEL_MAP(BATTLE_JEWEL(k - 53)),
        env = TRUE;
    }
    if (texture >= 0 && goods_jewel_texlist() == NULL) {
        texture = -1, env = FALSE; /* tinted, without Battle's maps */
    }
    look_object(object, color, texture, env);
    look_model(model, color, texture, env);
    look_color = color;
    return texture;
}

void goods_egg_look_begin(int egg_kind, NJS_CNK_OBJECT *object,
                          NJS_CNK_MODEL *model, NJS_TEXLIST *texlist)
{
    edits = 0;
    njSetTexture(look(egg_kind, object, model) >= 0 ? goods_jewel_texlist()
                                                    : texlist);
    /* the egg models colour by their vertices, past their materials: a
     * constant material (as the costumes draw) takes the colour */
    look_control = _nj_control_3d_flag_ & LOOK_CONTROL;
    if (look_color != 0) {
        /* the game draws textured strips by the light alone
         * (CONSTANT_TEXTURE_MATERIAL, as main.c sets it); the look's colour
         * needs the material, as the Chao body's draw clears it */
        draw_control_clear(NJD_CONTROL_3D_CONSTANT_TEXTURE_MATERIAL);
        draw_control_set(NJD_CONTROL_3D_CONSTANT_MATERIAL);
        constant_material_set(1.0F, (look_color >> 16 & 0xff) / 255.0F,
                              (look_color >> 8 & 0xff) / 255.0F,
                              (look_color & 0xff) / 255.0F);
    }
}

void goods_egg_look_more(int egg_kind, NJS_CNK_OBJECT *object,
                         NJS_CNK_MODEL *model)
{
    look(egg_kind, object, model);
}

void goods_egg_look_end(void)
{
    if (look_color != 0) {
        draw_control_clear(LOOK_CONTROL);
        draw_control_set(look_control);
        constant_material_set(0.0F, 0.0F, 0.0F, 0.0F);
        look_color = 0;
    }
    while (edits > 0) {
        edits--;
        *edit_at[edits] = edit_old[edits];
    }
}

int goods_chao_look_kind(int color, int texture)
{
    int battle;

    if (IS_BATTLE_JEWEL(texture)) {
        battle = texture - BATTLE_JEWEL_FIRST + 1;
        return battle <= 15 ? 53 + battle : 0; /* no egg wears the 16th */
    }
    if (texture == 0 && (color & BATTLE_MONOTONE)) {
        battle = BATTLE_COLOR(color) - BATTLE_BODY_COLOR(0);
        return battle >= 1 && battle <= 13 ? battle : 0;
    }
    return 0;
}
