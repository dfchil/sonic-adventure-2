/* The simple toggles' resident helpers (HANDOFF_toggles_simple.md): ids 0..7
 * of toggles.h. The game's sites call these under NONMATCHING only. */
#ifndef ULTIMATE_TOGGLES_SIMPLE_H
#define ULTIMATE_TOGGLES_SIMPLE_H
#include <sg_xpt.h>

/* every upgrade bit player_register can give character, or 0 */
Uint32 ultimate_character_upgrades(int character);
/* TOGGLE_ALL_UPGRADES: the bits to add to a 1P, non-demo player's record */
Uint32 ultimate_upgrades_given(int character);
/* TOGGLE_LIVES: count, or 0 for a loss where lives don't fall */
Sint16 ultimate_lives_change(Sint16 count);
/* TOGGLE_LIVES HIDDEN: no lives counter */
Bool ultimate_lives_hidden(void);
/* TOGGLE_STORY_TIMER. the total (hundredths) lives in the toggles block at
 * 0x90 and is saved with the main save. A clear in a story or boss course
 * adds that stage's play; a new story or course from its start resets it */
Bool ultimate_story_run(void);
void ultimate_story_total_reset(void);
void ultimate_story_clock_add(void);
/* the total to draw under the clock, with the current play: FALSE where none
 * is shown */
Bool ultimate_story_total(Uint32 *hundredths);
/* TOGGLE_QUICK_RESTART: TRUE where player's L+R+Start should restart now */
Bool ultimate_quick_restart(int player);
/* TOGGLE_COSTUME: 1P's game_state.costume[], at stage start */
void ultimate_costume_latch(void);
#endif
