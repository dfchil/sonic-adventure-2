/* Battle's Chao levels (ULTIMATE.md, step 5): a skill's experience, from
 * Battle's tables of what each animal, drive and fruit gives, levels it up
 * to 99, and each level adds points by the skill's grade. on a disc without
 * Battle's tables the Dreamcast's growth runs as it was */
#ifndef ENGINE_DC_ULTIMATE_CHAO_GROWTH_H
#define ENGINE_DC_ULTIMATE_CHAO_GROWTH_H
#include <sg_xpt.h>

struct task;
struct chao_save;

/* a Chao's Battle skills, in its record's tail after its Karate record,
 * by Battle's skill order: swim, fly, run, power, stamina, luck,
 * intelligence */
#define BATTLE_SKILLS 7
#define CHAO_GROWTH_VERSION 1
struct chao_growth {
    Uint8 version; /* CHAO_GROWTH_VERSION once set up */
    Uint8 exp[BATTLE_SKILLS];
    Uint8 grade[BATTLE_SKILLS]; /* Battle's Abl: 0 E to 5 S */
    Uint8 level[BATTLE_SKILLS];
};

/* read Battle's tables from the disc, at the Chao world's start */
void chao_growth_load(void);
Bool chao_growth_active(void);
/* chao's growth record, set up on first use, or NULL for a Chao with no
 * garden record */
struct chao_growth *chao_growth_of(struct task *chao);
/* chao took the animal or drive kind (an item_stock.h item) */
void chao_growth_animal(struct task *chao, int kind);
/* chao took a bite of a fruit of kind (an enum garden_fruit); last is its
 * last bite */
void chao_growth_fruit(struct task *chao, int kind, Bool last);
/* the Dreamcast skill for Battle's skill */
int chao_growth_dc_skill(int battle);

#endif
