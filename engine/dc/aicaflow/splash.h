/* AICAflow's splash, which ends the logos in dc.mk's AICAFLOW builds
 * (modules/otherprint/logos.c): AICAflow's logo turns in out of the dark and
 * drifts closer, while a pulse struck in an accelerating train rings the
 * sound chip's DSP into a chord. About 7.7 seconds with the sound's tail;
 * Start fades it out over half a second.
 *
 * It plays AICAflow's own splash (AICAflow's driver/splash): its timeline,
 * logo and sound, the picture drawn with Ninja in place of KOS. The picture
 * is splash.c's, a member of the library aicaflow.mk builds, which
 * OTHERPRINT.PRS takes. The sound is AICAflow's splash_audio.c, which the
 * main executable links whole (dc.mk's DC_AICAFLOW_RESIDENT), so that the
 * overlay calls it there, on the main executable's AICAflow */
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
/* stops the sound and frees what aicaflow_splash_begin loaded. it does
 * nothing where the splash isn't set up */
void aicaflow_splash_end(void);

#endif
