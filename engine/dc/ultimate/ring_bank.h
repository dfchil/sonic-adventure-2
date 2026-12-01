/* Battle's ring bank (ULTIMATE.md, step 6): the rings of each stage
 * cleared, which the Black Market takes. it keeps the save's unused first
 * word of save_data.unk_2c */
#ifndef ENGINE_DC_ULTIMATE_RING_BANK_H
#define ENGINE_DC_ULTIMATE_RING_BANK_H
#include <sg_xpt.h>

#define RING_BANK_MOST 9999999

Sint32 ring_bank(void);
void ring_bank_add(Sint32 rings);
/* take rings from the bank: FALSE, taking none, where it holds fewer */
Bool ring_bank_spend(Sint32 rings);

#endif
