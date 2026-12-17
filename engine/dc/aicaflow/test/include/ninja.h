/* the PC test's stand-in for what AICAflow's splash (splash.c) draws with of
 * Ninja's. check_splash.c gives the calls, and records what they draw */
#ifndef FAKE_NINJA_H
#define FAKE_NINJA_H
#include "sg_xpt.h"

typedef struct {
    Float x, y, z;
    Uint32 col;
} NJS_POLYGON_VTX;

#define NJD_SOURCE_COLOR 0
#define NJD_DESTINATION_COLOR 1
#define NJD_COLOR_BLENDING_INVSRCALPHA 6
#define NJD_COLOR_BLENDING_SRCALPHA 8

void njDrawPolygon(NJS_POLYGON_VTX *polygon, Int count, Int trans);
void njColorBlendingMode(Int target, Int mode);
void njFogDisable(void);
void njFogEnable(void);

#endif
