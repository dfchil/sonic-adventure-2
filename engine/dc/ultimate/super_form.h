/* Super Sonic and Super Shadow in the stages (HANDOFF_super_form.md):
 * TOGGLE_SUPER_FORM. Resident (`1st_read:`, the Ultimate area). The
 * framework's toggles_stage.c calls ultimate_super_started and
 * ultimate_super_stopping around the stage overlay's life. Nothing here is in
 * the matching build. */
#ifndef ULTIMATE_SUPER_FORM_H
#define ULTIMATE_SUPER_FORM_H
#include <sg_xpt.h>

struct player_action;
struct character_constants;

/* TOGGLE_SUPER_FORM values */
enum { SUPER_FORM_OFF, SUPER_FORM_ON, SUPER_FORM_STAGE_MUSIC };

/* the rings a transform needs, and the steps between two rings drained */
#define SUPER_FORM_RINGS 50
#define SUPER_FORM_DRAIN_STEPS 60
/* the super bodies' model slots (boss_last2/super.c's bases) */
#define SUPER_FORM_SONIC_BODY 0
#define SUPER_FORM_SHADOW_BODY 65
#define SUPER_FORM_SUPER_SONIC_BODY 328
#define SUPER_FORM_SUPER_SHADOW_BODY 355
/* the entries of a Sonic's or Shadow's action table */
#define SUPER_FORM_ANIMS 185
#define SUPER_FORM_ANIM_SPIN 11
#define SUPER_FORM_ANIM_BALL 30
/* the five consts a transform multiplies: top_speed, full_speed,
 * ground_accel, air_accel, jump_speed */
#define SUPER_FORM_TUNED 5

/* bit p: slot p is super. online.c sends bit 0 (this console's player) in
 * its state; the remote's bit comes back in ultimate_super_remote */
extern Uint8 ultimate_super_bits;
extern Uint8 ultimate_super_remote;

void ultimate_super_started(void);
void ultimate_super_stopping(void);

/* super_form_table.c: the pure parts, host-tested (tests/test_super_form.py).
 * to = from, with each entry on model body moved to super_body and the ball
 * (SUPER_FORM_ANIM_BALL) a copy of the spin with super_body */
void super_form_actions(const struct player_action *from,
                        struct player_action *to, int count, int body,
                        int super_body);
/* multiply the five consts by the super tuning, keeping the old ones in
 * saved; untune puts them back exactly */
void super_form_tune(struct character_constants *consts,
                     Float saved[SUPER_FORM_TUNED]);
void super_form_untune(struct character_constants *consts,
                       const Float saved[SUPER_FORM_TUNED]);
/* TRUE for a stage the form applies on: an action stage below the bosses,
 * not a versus stage */
Bool super_form_stage_ok(int stage);
#endif
