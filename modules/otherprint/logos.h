/* the logos OTHERPRINT.PRS shows under OTHER_PRINT_LOGOS */
#ifndef OTHERPRINT_LOGOS_H
#define OTHERPRINT_LOGOS_H

/* starts the SEGA and Sonic Team logos. EDITION_TENTO opens with tento_alert
 * and ends with ADX and Sofdec. Start on port A skips the SEGA fade-in.
 * after the first step, destroying the task releases its textures and sets
 * otherprint_done. the retail build assumes the task and work allocations
 * succeed */
void logos_start(void);

#endif
