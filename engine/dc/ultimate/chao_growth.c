/* Battle's Chao levels (chao_growth.h): SADX's AL_ParameterGrow, the same
 * code as Battle's, with Battle's tables from the disc (BT_CHAO_GROW.PRS:
 * Battle's ChaoMain lbl_59_rodata_6890, 25 rows for animals and drives,
 * then lbl_59_rodata_6A84, 24 for fruit; each row mood, belly, exp[8] as
 * s16) */
#include <ninja.h>
#include <sg_xpt.h>
#include <stdlib.h>
#include <string.h>

#include "chao/fruit.h"
#include "chao/life.h"
#include "chao/residents.h"
#include "chao/tuning.h"
#include "chao/work.h"
#include "engine/dc/ultimate/battle_save.h"
#include "engine/dc/ultimate/chao_growth.h"
#include "engine/dc/ultimate/toggles.h"
#include "system/loader.h"

#define ANIMAL_ROWS 25
#define FRUIT_ROWS 24
#define ROW_WORDS 10 /* mood, belly, exp[8] */
#define LEVEL_MOST 99
#define EXP_LEVEL 100
#define POINTS_MOST 4000

static Sint16 table[(ANIMAL_ROWS + FRUIT_ROWS) * ROW_WORDS];
static Bool active;

/* Battle's skill order to the Dreamcast's */
static const Sint8 dc_skill[BATTLE_SKILLS] = {
    CHAO_SWIM,    CHAO_FLY,  CHAO_RUN,         CHAO_POWER,
    CHAO_STAMINA, CHAO_LUCK, CHAO_INTELLIGENCE};

int chao_growth_dc_skill(int battle)
{
    return battle >= 0 && battle < BATTLE_SKILLS ? dc_skill[battle] : CHAO_SWIM;
}

void chao_growth_load(void)
{
    Sint16 *data = loader_read_prs_alloc("BT_CHAO_GROW.PRS");

    active = FALSE;
    if (data == NULL) {
        return;
    }
    memcpy(table, data, sizeof(table));
    loader_free(data);
    active = TRUE;
}

Bool chao_growth_active(void)
{
    return active;
}

struct chao_growth *chao_growth_of(struct task *chao)
{
    struct chao_work *work = CHAO_WORK(chao);
    struct chao_growth *growth;
    int i;

    if (work->save == NULL) {
        return NULL;
    }
    growth = (struct chao_growth *)(garden_karate_record(work->save) + 1);
    if (growth->version != CHAO_GROWTH_VERSION) {
        /* a Dreamcast Chao starts at level 0, its points as they are. its
         * grade is the allele it expressed at birth, 0 to 4, as Battle's
         * is: the Dreamcast keeps it as best_stats = allele * skill_step */
        memset(growth, 0, sizeof(*growth));
        growth->version = CHAO_GROWTH_VERSION;
        for (i = 0; i < BATTLE_SKILLS; i++) {
            growth->grade[i] =
                (Uint8)(chao_tuning.skill_step > 0
                            ? work->profile.parameters.best_stats[dc_skill[i]] /
                                  chao_tuning.skill_step
                            : 0);
            if (growth->grade[i] > 5) {
                growth->grade[i] = 5;
            }
        }
    }
    return growth;
}

/* Battle's sub_730730: a level's points, by the skill's grade */
static void level_up(struct task *chao, struct chao_growth *growth, int i)
{
    int gain =
        3 * growth->grade[i] + (int)(rand() * (5.0F / (RAND_MAX + 1.0F))) + 11;
    struct chao_parameters *p = &CHAO_WORK(chao)->profile.parameters;
    int points = p->stats[dc_skill[i]] + gain;

    p->stats[dc_skill[i]] =
        (Uint16)(points > POINTS_MOST ? POINTS_MOST : points);
}

static void grow(struct task *chao, const Sint16 *row, int divide, Bool finish)
{
    struct chao_growth *growth = chao_growth_of(chao);
    /* the ULTIMATE page's CHAO GROWTH: gains x1, x2 or x4, losses as they are
     */
    int shift = ultimate_toggle_value(TOGGLE_CHAO_GROWTH);
    int i, exp, gain;

    if (growth == NULL) {
        return;
    }
    for (i = 0; i < BATTLE_SKILLS; i++) {
        gain = row[2 + i];
        if (gain > 0) {
            gain <<= shift;
        }
        exp = gain / divide;
        if (finish) {
            exp += gain % divide;
        }
        exp += growth->exp[i];
        growth->exp[i] = (Uint8)(exp < 0 ? 0 : exp > 255 ? 255 : exp);
        /* a row can give more than a level under CHAO GROWTH */
        while (growth->exp[i] >= EXP_LEVEL) {
            if (growth->level[i] >= LEVEL_MOST) {
                growth->exp[i] = EXP_LEVEL - 1;
                break;
            }
            growth->exp[i] -= EXP_LEVEL;
            growth->level[i]++;
            level_up(chao, growth, i);
        }
    }
}

void chao_growth_animal(struct task *chao, int kind)
{
    if (!active || kind < 0 || kind >= ANIMAL_ROWS) {
        return;
    }
    grow(chao, &table[kind * ROW_WORDS], 1, FALSE);
}

/* the Dreamcast's fruit kinds to Battle's fruit rows (Battle's order: the
 * Chao, Hero and Dark gardens' fruit, Strong, Tasty, Hero, Dark, Round,
 * Triangle, Square, Heart, Chao, Smart, ...). the trees' fruit are their
 * gardens'. the Dreamcast's Active and Calm fruit take Strong's and
 * Tasty's rows, the market's two plain fruit beside the garden ones */
static Sint8 fruit_row(int kind)
{
    switch (kind) {
    case 0:
    case 1:
    case 2:
    case GARDEN_FRUIT_NEUTRAL:
        return 0;
    case GARDEN_FRUIT_HERO_TREE_1:
    case GARDEN_FRUIT_HERO_TREE_2:
    case GARDEN_FRUIT_HERO_TREE_3:
    case GARDEN_FRUIT_HERO_GARDEN:
        return 1;
    case GARDEN_FRUIT_DARK_TREE_1:
    case GARDEN_FRUIT_DARK_TREE_2:
    case GARDEN_FRUIT_DARK_TREE_3:
    case GARDEN_FRUIT_DARK_GARDEN:
        return 2;
    case GARDEN_FRUIT_ACTIVE:
        return 3;
    case GARDEN_FRUIT_CALM:
        return 4;
    case GARDEN_FRUIT_HERO:
        return 5;
    case GARDEN_FRUIT_DARK:
        return 6;
    case GARDEN_FRUIT_ROUND:
        return 7;
    case GARDEN_FRUIT_TRIANGLE:
        return 8;
    case GARDEN_FRUIT_SQUARE:
        return 9;
    case GARDEN_FRUIT_HEART:
        return 10;
    case GARDEN_FRUIT_CHAO:
        return 11;
    case GARDEN_FRUIT_SMART:
        return 12;
    /* Battle's own: Strong and Tasty share the Active and Calm rows above;
     * the Mushroom's two rows, Mint candy's, the Grapes' */
    case GARDEN_FRUIT_STRONG:
        return 3;
    case GARDEN_FRUIT_TASTY:
        return 4;
    case GARDEN_FRUIT_MUSHROOM:
        return 20;
    case GARDEN_FRUIT_MUSHROOM_2:
        return 21;
    case GARDEN_FRUIT_MINT_CANDY:
        return 22;
    case GARDEN_FRUIT_GRAPES:
        return 23;
    default:
        return -1;
    }
}

#define FRUIT_BITES 4

void chao_growth_fruit(struct task *chao, int kind, Bool last)
{
    int row = fruit_row(kind);

    if (!active || row < 0) {
        return;
    }
    grow(chao, &table[(ANIMAL_ROWS + row) * ROW_WORDS], FRUIT_BITES, last);
}
