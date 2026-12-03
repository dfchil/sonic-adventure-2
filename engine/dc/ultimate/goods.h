/* Battle's new garden goods (ULTIMATE.md, Battle's goods;
 * ~/.local/state/sa2-ultimate/hats_map.md sections 2.1 to 2.3): the fruits,
 * seeds and trees the Dreamcast has not, on Battle's own models
 * (BT_GOODS.PRS) and AL_OBJECT textures (AL_BT_GOODS_TEX.PRS) */
#ifndef ENGINE_DC_ULTIMATE_GOODS_H
#define ENGINE_DC_ULTIMATE_GOODS_H
#include <ninja.h>
#include <sg_xpt.h>

/* the blob's objects, in tools/battle/assets.py's GOODS_OBJECTS order */
enum goods_object {
    GOODS_FRUIT_STRONG,
    GOODS_FRUIT_TASTY,
    GOODS_FRUIT_MUSHROOM,
    GOODS_FRUIT_MINT_CANDY,
    GOODS_FRUIT_GRAPES,
    GOODS_SEED_STRONG,
    GOODS_SEED_TASTY,
    GOODS_SEED_HERO,
    GOODS_SEED_DARK,
    GOODS_SEED_ROUND,
    GOODS_SEED_TRIANGLE,
    GOODS_SEED_SQUARE,
    /* per tree a sapling, grown and dead model: Strong, Tasty, Round,
     * Triangle, Square */
    GOODS_TREE_STRONG,
    GOODS_TREE_TASTY = GOODS_TREE_STRONG + 3,
    GOODS_TREE_ROUND = GOODS_TREE_TASTY + 3,
    GOODS_TREE_TRIANGLE = GOODS_TREE_ROUND + 3,
    GOODS_TREE_SQUARE = GOODS_TREE_TRIANGLE + 3,
    GOODS_OBJECTS = GOODS_TREE_SQUARE + 3
};

/* the Dreamcast's seed kinds for Battle's five new trees (Strong, Tasty,
 * Round, Triangle, Square), after its nine and a gap: a tree's kind is its
 * seed's plus 1, and tree kind 10 is the save's permanent tree
 * (tree.h's TREE_KIND_PERMANENT) */
#define GOODS_SEED_FIRST 10
#define GOODS_SEED_KINDS 5
#define GOODS_SEED_IS_BATTLE(kind)                                             \
    ((kind) >= GOODS_SEED_FIRST && (kind) < GOODS_SEED_FIRST + GOODS_SEED_KINDS)

void goods_load(void);
void goods_release(void);
Bool goods_ready(void);
/* an object, or NULL where the goods didn't load */
NJS_CNK_OBJECT *goods_object(int index);
/* Battle's jewels: the Dreamcast's texture values from BATTLE_JEWEL_FIRST
 * are Battle's textures 1 to 16 (its 1..15 gold to glass, 16 the "moon"),
 * on goods_jewel_texlist (NULL where it didn't load): its jewels 1 to 9 at
 * 0 to 8, its shine at 9 (the shiny pass's texture), 10 to 16 at 10 to 16 */
#define BATTLE_JEWEL_FIRST 17
#define BATTLE_JEWEL(battle_texture) (BATTLE_JEWEL_FIRST - 1 + (battle_texture))
#define IS_BATTLE_JEWEL(texture)                                               \
    ((texture) >= BATTLE_JEWEL_FIRST && (texture) < BATTLE_JEWEL_FIRST + 16)
NJS_TEXLIST *goods_jewel_texlist(void);
#define BATTLE_JEWEL_MAP(texture)                                              \
    ((texture) - BATTLE_JEWEL_FIRST + 1 <= 9                                   \
         ? (texture) - BATTLE_JEWEL_FIRST                                      \
         : (texture) - BATTLE_JEWEL_FIRST + 1)
/* goods_jewel_texlist's plain white texture, for monotone Chao */
#define BATTLE_WHITE_TEXTURE 17
/* Battle's tone (its gene +0xd9): here bit 7 of a colour byte, in both
 * the gene's copies and the parameters. a monotone Chao draws its colour
 * flat, on BATTLE_WHITE_TEXTURE */
#define BATTLE_MONOTONE 0x80
#define BATTLE_COLOR(color) ((color) & 0x7f)
/* Battle's colour 1 to 13 in the body palette (chao/model.c) */
#define BATTLE_BODY_COLOR(battle_color) (27 + (battle_color))
/* a Battle egg kind (its record +0xdc, 0 to 68: fn_59_34C38) as the
 * Dreamcast's gene: colour (with the tone bit), texture, shiny */
struct chao_gene;
void goods_egg_gene(int egg_kind, struct chao_gene *gene);

/* a Chao record's Battle egg kind (its +0xdc), kept in the record's tail
 * (chao/residents.h unk_3c0[0], which garden_pack_chao keeps): a bought
 * egg's look, which the Chao keeps after hatching */
#define GOODS_EGG_KIND(save) ((save)->record.saved.unk_3c0[0])
/* an egg-shell hat: Battle's 16 + egg kind; here the plain shell is the
 * Dreamcast's hat 3 and a coloured one 17 + egg kind (18 to 85) */
#define GOODS_SHELL_HAT(egg_kind) ((egg_kind) == 0 ? 3 : 17 + (egg_kind))
#define GOODS_SHELL_HAT_KIND(hat) ((hat) >= 18 && (hat) <= 85 ? (hat) - 17 : 0)
/* draw an egg or shell model (or every model of an object tree) with a
 * Battle egg kind's look (fn_59_3188): flat colour, tinted, jewel. begin
 * changes the models and sets the texture list where the look needs
 * Battle's (else texlist), end puts them back. Shine on eggs isn't drawn */
void goods_egg_look_begin(int egg_kind, NJS_CNK_OBJECT *object,
                          NJS_CNK_MODEL *model, NJS_TEXLIST *texlist);
/* begin's look on more models, kept to the same end */
void goods_egg_look_more(int egg_kind, NJS_CNK_OBJECT *object,
                         NJS_CNK_MODEL *model);
void goods_egg_look_end(void);
/* the egg look that draws a Chao's colour and texture bytes (a costume, as
 * fn_59_3080 colours it): a Battle jewel 1 to 15, or a monotone Battle
 * colour; 0 for every other look, which the costume's tint already draws */
int goods_chao_look_kind(int color, int texture);

/* set the goods' textures for drawing, or name them */
void goods_set_texture(void);
NJS_TEXLIST *goods_texlist(void);
/* a Battle seed kind's (GOODS_SEED_FIRST on) model, or its tree's sapling,
 * grown or dead model (0 to 2): NULL where the goods didn't load */
NJS_CNK_OBJECT *goods_seed(int seed_kind);
NJS_CNK_OBJECT *goods_tree(int seed_kind, int which);

#endif
