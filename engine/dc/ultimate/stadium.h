/* Battle's Chao Stadium (engine/dc/ultimate/stadium.c) */
#ifndef ENGINE_DC_ULTIMATE_STADIUM_H
#define ENGINE_DC_ULTIMATE_STADIUM_H
#include <sg_xpt.h>

struct task;

/* whether the race entrance, opening now, opens as the Stadium: from the
 * lobby, unless the Stadium's Race just sent the player on */
Bool stadium_wanted(void);
/* open the Stadium in the entrance's task, its land built in land_buffer:
 * FALSE where the disc lacks Battle's Stadium, and the entrance opens as
 * it was */
Bool stadium_open(struct task *task, Uint32 land_buffer);

#endif
