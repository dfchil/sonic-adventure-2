/* Battle's emblems beyond the Dreamcast's (ULTIMATE.md, step 9): Karate's
 * four levels and Battle's thirteenth award, kept in the main save's unused
 * save_data.unk_2c after the ring bank (ring_bank.h), as Battle keeps them
 * in its main save */
#ifndef ENGINE_DC_ULTIMATE_EMBLEMS_H
#define ENGINE_DC_ULTIMATE_EMBLEMS_H
#include <sg_xpt.h>

#define ULTIMATE_KARATE_LEVELS 4

Bool ultimate_karate_emblem(int level);
/* a Karate level's tournament won: its emblem, and the emblems counted
 * again. returns TRUE where the emblem is new */
Bool ultimate_karate_emblem_set(int level);
/* Battle's thirteenth award: every mission of Cannon's Core at the top rank */
Bool ultimate_award(void);
void ultimate_set_award(Bool on);

#endif
