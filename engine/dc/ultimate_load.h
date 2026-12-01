/* the Ultimate area's loader (system/areas.h ULTIMATE_AREA): resident in
 * 1ST_READ.BIN itself, as it must run before the area holds anything */
#ifndef ENGINE_DC_ULTIMATE_LOAD_H
#define ENGINE_DC_ULTIMATE_LOAD_H

/* read ULTIMATE.BIN into the area and clear the area's BSS. sbInitSystem
 * calls it once the GD-ROM's file system is up, before anything runs code
 * of the area. a disc without the file can't run the game: it leaves for the
 * boot ROM, as a failed gdFsInit does */
void ultimate_load(void);

#endif
