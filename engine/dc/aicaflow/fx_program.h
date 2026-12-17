/* the sound library's effect programs, on AICAflow's DSP, for the stand-ins
 * of sdSndSetFxPrg and sdSndClearFxPrg
 * (engine/dc/aicaflow/README.md#the-effect). the splash takes the DSP for a
 * scene of its own: afx_fx_program_restore puts the game's back.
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
/* Retry a refused splash handoff from the foreground. */
void afx_fx_program_retry(void);

#endif
