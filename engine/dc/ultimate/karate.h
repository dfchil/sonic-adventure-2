/* Battle's Chao Karate stage (engine/dc/ultimate/karate.c) */
#ifndef ENGINE_DC_ULTIMATE_KARATE_H
#define ENGINE_DC_ULTIMATE_KARATE_H
#include <sg_xpt.h>

struct task;

/* the Stadium's CHAO KARATE: the area's next opening is Karate */
void karate_request(void);
/* whether this opening is Karate's, once */
Bool karate_wanted(void);
/* open Karate in the area's task, its land in land_buffer: FALSE where the
 * disc lacks it or the gardens have no Chao to send */
Bool karate_open(struct task *task, Uint32 land_buffer);

#endif
