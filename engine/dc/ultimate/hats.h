/* Battle's hats (ULTIMATE.md, hats; ~/.local/state/sa2-ultimate/hats_map.md):
 * its kinds 3 to 15 (apple to pacifier) as the Dreamcast's headgear kinds 4
 * to 16, after its own pumpkin 1, skull 2 and shell 3 */
#ifndef ENGINE_DC_ULTIMATE_HATS_H
#define ENGINE_DC_ULTIMATE_HATS_H
#include <sg_xpt.h>

#define HAT_FIRST_BATTLE 4 /* the Dreamcast kind of Battle's hat 3 */
#define HAT_LAST_BATTLE 16
/* Battle's hat kind as the Dreamcast's, and back (-1 none) */
#define HAT_FROM_BATTLE(kind) ((kind) + 1)
#define HAT_TO_BATTLE(kind) ((kind) - 1)

void hats_load(void);
void hats_release(void);
Bool hats_ready(void);
/* draw kind's loose model, or its worn models on the head: FALSE where kind
 * isn't Battle's or its models didn't load */
Bool hats_draw_loose(int kind);
Bool hats_draw_worn(int kind);

#endif
