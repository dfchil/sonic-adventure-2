/* the ULTIMATE page's Chao toggles over the Chao's own code: CHAO LIFE (death),
 * CHAO GROWTH and CHAO LIFESPAN. tests/test_chao_toggles.py links
 * modules/chao/life.c and takes can_reincarnate (cocoon.c) and score_death
 * (intention.c) into toggles.inc. engine/dc/ultimate/chao_growth.c is read
 * here whole, for its static grow */
#include <assert.h>
#include <string.h>

#include <ninja.h>
#include <sg_xpt.h>

#include "chao/behavior.h"
#include "chao/cocoon.h"
#include "chao/emotion.h"
#include "chao/garden.h"
#include "chao/knowledge.h"
#include "chao/intention.h"
#include "chao/life.h"
#include "chao/movement.h"
#include "chao/tuning.h"
#include "chao/work.h"
#include "chao/world.h"
#include "engine/dc/ultimate/battle_save.h"
#include "engine/dc/ultimate/toggles.h"
#include "system/task.h"

struct chao_tuning chao_tuning;
static Uint8 toggles[TOGGLE_COUNT];

Sint32 ultimate_toggle_value(enum ultimate_toggle t)
{
    return toggles[t];
}

#include "engine/dc/ultimate/chao_growth.c"
#include "toggles.inc"

static int stress;
static int settled = TRUE;
static chao_behavior_fn behavior_set;

int chao_emotion_get(const struct task *chao, Uint32 which)
{
    return which == CHAO_STRESS ? stress : 0;
}

void chao_emotion_add(struct task *chao, Uint32 which, int delta)
{
}

void chao_emotion_set(struct task *chao, Uint32 which, int value)
{
}

int chao_current_area(void)
{
    return -1;
}

void chao_age_memories(struct task *chao)
{
}

Bool chao_settled(struct task *chao)
{
    return settled;
}

void chao_set_behavior(struct task *chao, chao_behavior_fn action)
{
    behavior_set = action;
}

void chao_clear_intention(struct task *chao)
{
}

int chao_die_behavior(struct task *chao)
{
    return 0;
}

static Uint8 record[0x400];

struct chao_karate *garden_karate_record(struct chao_save *save)
{
    return (struct chao_karate *)record;
}

static struct task task;
static struct chao_work work;
#define PARAMS (work.profile.parameters)

static void fresh(int type)
{
    memset(&work, 0, sizeof(work));
    memset(toggles, 0, sizeof(toggles));
    work.flags = CHAO_AGES;
    PARAMS.type = type;
    task.work = (void *)&work;
}

/* one forced age tick: the adult's lifespan fall */
static int age_fall(int adult_age, int lifespan_toggle, int death)
{
    fresh(CHAO_CHAOS - 1);
    toggles[TOGGLE_CHAO_LIFESPAN] = lifespan_toggle;
    toggles[TOGGLE_CHAO_DEATH] = death;
    PARAMS.adult_age = adult_age - 1;
    PARAMS.lifespan = PARAMS.life = 1000;
    PARAMS.age_timer = chao_tuning.age_interval;
    chao_age(&task);
    assert(PARAMS.adult_age == adult_age);
    return 1000 - PARAMS.lifespan;
}

static void growth(void)
{
    int shift;

    for (shift = 0; shift < 3; shift++) {
        /* +10 at x1, x2, x4, doubled below the best; losses as they are */
        fresh(CHAO_CHILD);
        toggles[TOGGLE_CHAO_GROWTH] = shift;
        PARAMS.stats[CHAO_RUN] = 100;
        chao_add_skill(&task, CHAO_RUN, 10);
        assert(PARAMS.stats[CHAO_RUN] == 100 + (10 << shift));
        PARAMS.stats[CHAO_RUN] = 100;
        PARAMS.best_stats[CHAO_RUN] = 500;
        chao_add_skill(&task, CHAO_RUN, 10);
        assert(PARAMS.stats[CHAO_RUN] == 100 + (20 << shift));
        chao_add_skill(&task, CHAO_RUN, -10);
        assert(PARAMS.stats[CHAO_RUN] == 100 + (20 << shift) - 20);
        /* the limit holds */
        chao_add_skill(&task, CHAO_RUN, 3000);
        assert(PARAMS.stats[CHAO_RUN] == chao_tuning.skill_limit);

        /* a child matures x1, x2, x4 as fast; an adult as it was */
        PARAMS.evolution = 0.0F;
        chao_add_evolution(&task, 0.1F);
        assert(PARAMS.evolution > (0.1F * (1 << shift)) - 0.0001F &&
               PARAMS.evolution < (0.1F * (1 << shift)) + 0.0001F);
        chao_add_evolution(&task, -0.05F);
        assert(PARAMS.evolution > (0.1F * (1 << shift)) - 0.0501F &&
               PARAMS.evolution < (0.1F * (1 << shift)) - 0.0499F);
        PARAMS.type = CHAO_CHAOS - 1;
        PARAMS.evolution = 0.0F;
        chao_add_evolution(&task, 0.1F);
        assert(PARAMS.evolution > 0.0999F && PARAMS.evolution < 0.1001F);
    }
}

static void battle_levels(void)
{
    struct chao_growth *grown;
    Sint16 row[ROW_WORDS];

    memset(row, 0, sizeof(row));
    row[2 + 0] = 60;
    row[2 + 1] = -20;
    fresh(CHAO_CHAOS - 1);
    work.save = (struct chao_save *)record;
    memset(record, 0, sizeof(record));
    /* x1: 60 exp, no level */
    grow(&task, row, 1, FALSE);
    grown = chao_growth_of(&task);
    assert(grown->exp[0] == 60 && grown->level[0] == 0);
    /* x4: 240 exp: two levels in one call */
    toggles[TOGGLE_CHAO_GROWTH] = 2;
    grown->exp[0] = 0;
    grow(&task, row, 1, FALSE);
    assert(grown->level[0] == 2 && grown->exp[0] == 40);
    assert(PARAMS.stats[CHAO_SWIM] >= 2 * 11);
    /* a loss stays a loss */
    grown->exp[1] = 50;
    grow(&task, row, 1, FALSE);
    assert(grown->exp[1] == 30);
    /* at level 98, one level and then the cap */
    grown->level[0] = 98;
    grown->exp[0] = 0;
    grow(&task, row, 1, FALSE);
    assert(grown->level[0] == 99 && grown->exp[0] == 99);
    /* a fruit's row by bites: the gain scales before the division, 3 * 4 / 4
     * a bite where x1 gives 3 / 4 = 0 */
    grown->level[0] = 0;
    grown->exp[0] = 0;
    row[2 + 0] = 3;
    grow(&task, row, 4, FALSE);
    assert(grown->exp[0] == 3);
    toggles[TOGGLE_CHAO_GROWTH] = 0;
    grow(&task, row, 4, FALSE);
    assert(grown->exp[0] == 3);
    grow(&task, row, 4, TRUE);
    assert(grown->exp[0] == 6);
}

static void lifespan(void)
{
    /* adult_age 50: (50 + 100) / 15 = 10 at x1, 5 at x2, 2 at x4 */
    assert(age_fall(50, 0, CHAO_DEATH_NORMAL) == 10);
    assert(age_fall(50, 1, CHAO_DEATH_NORMAL) == 5);
    assert(age_fall(50, 2, CHAO_DEATH_NORMAL) == 2);
    /* adult_age 0: 6 at x1, 1 (not 0) at x4 */
    assert(age_fall(0, 0, CHAO_DEATH_NORMAL) == 6);
    assert(age_fall(0, 2, CHAO_DEATH_NORMAL) == 1);
    /* NEVER DIE: no fall */
    assert(age_fall(50, 0, CHAO_DEATH_NEVER) == 0);
    /* a Chaos Chao: no fall */
    fresh(CHAO_CHAOS);
    PARAMS.lifespan = PARAMS.life = 1000;
    PARAMS.age_timer = chao_tuning.age_interval;
    chao_age(&task);
    assert(PARAMS.lifespan == 1000);
    /* the floor */
    fresh(CHAO_CHAOS - 1);
    PARAMS.lifespan = PARAMS.life = 3;
    PARAMS.adult_age = 50;
    PARAMS.age_timer = chao_tuning.age_interval;
    chao_age(&task);
    assert(PARAMS.lifespan == 0 && PARAMS.life == 0);
}

static void death(void)
{
    Float best;

    fresh(CHAO_CHAOS - 1);
    PARAMS.affection = 0;
    stress = 0;
    assert(!can_reincarnate(&task));
    toggles[TOGGLE_CHAO_DEATH] = CHAO_DEATH_ALWAYS_REBORN;
    assert(can_reincarnate(&task));
    toggles[TOGGLE_CHAO_DEATH] = CHAO_DEATH_NEVER;
    assert(can_reincarnate(&task));
    /* loved and calm: reborn by the Dreamcast's rule */
    toggles[TOGGLE_CHAO_DEATH] = CHAO_DEATH_NORMAL;
    PARAMS.affection = chao_tuning.rebirth_affection + 1;
    assert(can_reincarnate(&task));

    /* score_death at life 0: NORMAL chooses death */
    PARAMS.life = 0;
    PARAMS.lifespan = 100;
    best = 0.0F;
    behavior_set = NULL;
    score_death(&task, &best);
    assert(behavior_set == chao_die_behavior && best == 1.0F);
    /* NEVER DIE lifts life to 1 and chooses nothing */
    toggles[TOGGLE_CHAO_DEATH] = CHAO_DEATH_NEVER;
    best = 0.0F;
    behavior_set = NULL;
    score_death(&task, &best);
    assert(behavior_set == NULL && best == 0.0F && PARAMS.life == 1);
    /* ALWAYS REBORN still dies, to be reborn */
    toggles[TOGGLE_CHAO_DEATH] = CHAO_DEATH_ALWAYS_REBORN;
    PARAMS.life = 0;
    score_death(&task, &best);
    assert(behavior_set == chao_die_behavior);
}

int main(void)
{
    chao_tuning.skill_limit = 3000;
    chao_tuning.evolution_limit = 10.0F;
    chao_tuning.lifespan_limit = 5000;
    chao_tuning.age_interval = 10;
    chao_tuning.feeling_interval = 1000000;
    chao_tuning.need_interval = 1000000;
    chao_tuning.illness_interval = 1000000;
    chao_tuning.rebirth_affection = 50;
    chao_tuning.rebirth_stress_limit = 50;
    chao_tuning.skill_step = 0;
    growth();
    battle_levels();
    lifespan();
    death();
    return 0;
}
