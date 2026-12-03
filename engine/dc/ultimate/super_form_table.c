/* TOGGLE_SUPER_FORM's pure parts: the draw's action table, the physics
 * tuning and the stage test. No engine calls, so the host tests link it
 * alone (tests/ultimate/super_form.c). */
#include "engine/dc/ultimate/super_form.h"
#include "player/player.h"
#include "stage/stage.h"

/* SUPER_TUNING (HANDOFF_super_form.md 3.5): a first guess, to tune in
 * Flycast. speed_limit and fall_limit stay */
static const Float super_tuning[SUPER_FORM_TUNED] = {
    1.5F, /* top_speed */
    1.4F, /* full_speed */
    1.5F, /* ground_accel */
    1.5F, /* air_accel */
    1.15F, /* jump_speed */
};

static Float *tuned(struct character_constants *consts, int i)
{
    switch (i) {
    case 0:
        return &consts->top_speed;
    case 1:
        return &consts->full_speed;
    case 2:
        return &consts->ground_accel;
    case 3:
        return &consts->air_accel;
    default:
        return &consts->jump_speed;
    }
}

void super_form_actions(const struct player_action *from,
                        struct player_action *to, int count, int body,
                        int super_body)
{
    int i;

    for (i = 0; i < count; i++) {
        to[i] = from[i];
        if (to[i].model == body) {
            to[i].model = (Sint16)super_body;
        }
    }
    /* the super sets have no ball: the flicker shows the curled body */
    if (count > SUPER_FORM_ANIM_BALL && count > SUPER_FORM_ANIM_SPIN) {
        to[SUPER_FORM_ANIM_BALL] = from[SUPER_FORM_ANIM_SPIN];
        to[SUPER_FORM_ANIM_BALL].model = (Sint16)super_body;
    }
}

void super_form_tune(struct character_constants *consts,
                     Float saved[SUPER_FORM_TUNED])
{
    int i;

    for (i = 0; i < SUPER_FORM_TUNED; i++) {
        saved[i] = *tuned(consts, i);
        *tuned(consts, i) = saved[i] * super_tuning[i];
    }
}

void super_form_untune(struct character_constants *consts,
                       const Float saved[SUPER_FORM_TUNED])
{
    int i;

    for (i = 0; i < SUPER_FORM_TUNED; i++) {
        *tuned(consts, i) = saved[i];
    }
}

Bool super_form_stage_ok(int stage)
{
    return stage >= 0 && stage < STAGE_BOSS_BIGFOOT && !STAGE_VERSUS(stage);
}
