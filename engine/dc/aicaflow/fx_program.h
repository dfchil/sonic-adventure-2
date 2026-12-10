/* the sound library's effect programs, on AICAflow's DSP: what the stand-ins
 * in aicaflow_sound.c give sdSndSetFxPrg and sdSndClearFxPrg.
 *
 * a program bank (SFPB) holds the DSP's programs, each an image of the
 * chip's DSP registers: its coefficients (COEF), its delay addresses
 * (MADRS) and its 128 steps (MPRO), with the size of its delay ring (RBL).
 * an output bank (SFOB) holds, for each output, the level and pan of each
 * of the DSP's 16 returns (EFREG). attaching a bank translates it here, into
 * AICAflow's DSP programs, whose builder checks each step, so the game's
 * copy need not stay in memory. AICAflow routes EFREG0 and EFREG1 alone,
 * the two returns a program it takes may write.
 *
 * setting a program installs it as AICAflow's DSP scene, with its delay
 * ring in sound memory. the splash's sound takes the DSP for a scene of its
 * own and turns it off as it ends: afx_fx_program_restore puts the game's
 * back.
 *
 * none of these calls may be made from an interrupt handler */
#ifndef AICAFLOW_FX_PROGRAM_H
#define AICAFLOW_FX_PROGRAM_H

#include <stdint.h>

/* the programs and outputs kept at once */
#define FX_PROGRAMS 4
#define FX_OUTPUTS 4

/* translate the program bank's programs, size bytes at data, in place of
 * those there were. 0, or -1 where the bank is malformed, or holds a
 * program AICAflow's DSP can't run, and none is kept */
int afx_fx_programs_attach(const void *data, uint32_t size);
/* keep the returns of the output bank's outputs, in place of those there
 * were. 0, or -1 where the bank is malformed, and none is kept */
int afx_fx_outputs_attach(const void *data, uint32_t size);
/* install program, with output's returns, as AICAflow's DSP scene. 0, or -1
 * where either isn't kept or AICAflow refuses the scene, and the DSP is
 * off */
int afx_fx_program_set(int program, int output);
/* turn the DSP off, and forget the program set */
void afx_fx_program_clear(void);
/* install the program set last again, where one is set: after the splash,
 * whose sound took the DSP */
void afx_fx_program_restore(void);
/* the master volume, level 0 to 15: each step below 15 takes the returns
 * 3 dB lower, as the chip's own master volume would, and 0 silences them.
 * the program set goes in again with the new returns */
void afx_fx_program_master(int level);

#endif
