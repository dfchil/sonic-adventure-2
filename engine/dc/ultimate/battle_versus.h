/* Battle's 2P stage select (engine/dc/ultimate/battle_versus.c): the
 * versus select's list of stages, as Battle's table has them, its three
 * types (race, treasure hunt, shooting) of four tiers of up to three
 * stages, in Battle's art */
#ifndef ENGINE_DC_ULTIMATE_BATTLE_VERSUS_H
#define ENGINE_DC_ULTIMATE_BATTLE_VERSUS_H
#include <sg_xpt.h>

enum battle_versus_type {
    BATTLE_VERSUS_RACE,
    BATTLE_VERSUS_HUNT,
    BATTLE_VERSUS_SHOOT
};
enum battle_versus_result {
    BATTLE_VERSUS_OPEN,
    BATTLE_VERSUS_BACK,
    BATTLE_VERSUS_CHOSEN
};

/* read its art, cells and table: FALSE where the disc lacks them, and the
 * Dreamcast's list of stages stands */
Bool battle_versus_load(void);
void battle_versus_release(void);
/* show or hide it: battle_versus_draw draws only while shown */
void battle_versus_show(Bool on);
/* a frame of the select: Up and Down a tier, Left and Right a stage, L and
 * R the type, Choose a stage that is open, Cancel back. either pad */
int battle_versus_step(void);
void battle_versus_draw(void);
/* the type the cursor is on, and whether the select shows */
int battle_versus_type(void);
/* the battles a match takes, Battle's option: 1 or 3 */
int battle_versus_battles(void);
Bool battle_versus_showing(void);
/* the chosen stage's number (Battle's: 46 to 59 are its own stages) and
 * its type */
void battle_versus_chosen(int *stage, int *type);

#endif
