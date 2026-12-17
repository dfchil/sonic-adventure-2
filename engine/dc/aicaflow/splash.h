/* AICAflow's splash, which ends the logos in dc.mk's AICAFLOW builds
 * (modules/otherprint/logos.c): AICAflow's own (its driver/splash), about
 * 5.5 seconds, the picture drawn with Ninja (splash.c, in OTHERPRINT.PRS)
 * and the sound AICAflow's splash_audio.c, in the main executable (dc.mk's
 * DC_AICAFLOW_RESIDENT). Start fades it out over half a second */
#ifndef ENGINE_DC_AICAFLOW_SPLASH_H
#define ENGINE_DC_AICAFLOW_SPLASH_H
#include <sg_xpt.h>

/* sets the splash up and loads its sound: a DSP program, which takes 128 KB
 * of sound memory for its delay ring, a bank and a flow. where they don't
 * load, the picture plays alone */
void aicaflow_splash_begin(void);
/* moves the splash on by the time since the last call, on Shinobi's timer.
 * the first call starts the sound. skip fades the splash out. FALSE once it
 * is over: the picture faded out and the sound rung out */
Bool aicaflow_splash_update(Bool skip);
/* draws the current frame on the 640 by 480 screen with njDrawPolygon: each
 * stroke's opaque core and its translucent one-pixel edges */
void aicaflow_splash_draw(void);
/* stops the sound and frees what aicaflow_splash_begin loaded, and puts the
 * game's effect back. it does nothing where the splash isn't set up */
void aicaflow_splash_end(void);

#endif
