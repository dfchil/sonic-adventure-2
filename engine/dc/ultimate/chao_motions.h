/* Battle's Chao motions (ULTIMATE.md): its motion table is the Dreamcast's
 * 576 entries and 46 more (Karate's moves among them). Where the disc holds
 * them, every Chao takes the longer table */
#ifndef ENGINE_DC_ULTIMATE_CHAO_MOTIONS_H
#define ENGINE_DC_ULTIMATE_CHAO_MOTIONS_H
#include <sg_xpt.h>

/* Battle's table's length */
#define BATTLE_CHAO_MOTIONS 622

struct motion_table_entry;

/* build the longer table at the Chao world's start, and let it go at its
 * end */
void chao_motions_load(void);
void chao_motions_release(void);
/* the table a Chao's motions play from: Battle's where it loaded, else the
 * Dreamcast's */
struct motion_table_entry *chao_motions_table(void);
/* the motions the table holds */
int chao_motions_count(void);

#endif
