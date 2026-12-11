/* the sound library's MIDI, played by AICAflow: what the stand-ins in
 * aicaflow_sound.c give the game's effects.
 *
 * a program bank (SMPB) holds up to 128 programs, each of up to four layers
 * of splits. a split begins with the sound chip's channel registers 0x00 to
 * 0x44, which are an AICAflow setup as they stand, and its sample address
 * counts from the bank's start. attaching a bank that is in sound memory
 * keeps its tables here and builds a flow for each split: one note that
 * parks. a note-on starts the flow of each layer's split for the key, and
 * patches its pitch, level, pan and send to the DSP in before the note
 * sounds: its level, the send and the direct level as manatee.drv sets
 * them, through its tables of levels. a note-off mutes the flow's lane, which
 * keys its channel off: the split's release sounds, as the chip plays it.
 *
 * the calls only record what the game asks for. afx_sfx_frame, once a frame
 * from the main loop, starts and patches the voices, and stops those whose
 * sample or release has ended. a start that finds no channel takes one from
 * a voice of no higher priority. a sequence bank (SMSB) stays here: a
 * sequence's start sets its port's channels by its controls. its notes play
 * as a flow that dc.mk converts at build time (sequences.h).
 *
 * none of these calls may be made from an interrupt handler */
#ifndef AICAFLOW_SFX_H
#define AICAFLOW_SFX_H

#include <aicaflow/bank.h>
#include <aicaflow/host.h>
#include <stdint.h>

/* the sound library's MIDI ports, and the channels of each */
#define SFX_PORTS 8
#define SFX_CHANNELS 16

/* what the effects have counted since boot, but voices, which is now */
struct afx_sfx_counts {
    uint32_t notes; /* note-ons that started a voice */
    /* note-ons no split took: no bank, program or split for the key */
    uint32_t unplayed;
    uint32_t steals; /* voices stopped to give their channel to a note */
    /* voices that never sounded: AICAflow refused them, and no voice of
     * no higher priority had a channel to give */
    uint32_t dropped;
    uint32_t voices; /* voices that hold a channel or wait for one */
    uint32_t voices_most;
    uint32_t flows; /* the flows of the attached program banks */
    /* splits that can't play: a sample outside its bank, or no flow */
    uint32_t bad_splits;
};
extern struct afx_sfx_counts afx_sfx_counts;

/* program bank number, size bytes at data, which asset holds in sound
 * memory, in place of the one there was. asset must stay until the bank is
 * detached. the bank's identity is AICAforge's FNV-1a of the size bytes, by
 * which the sequences' flows name it. it returns 0, or -1 for a bank whose
 * tables don't lie within size or that finds no room here: then no program
 * of number plays */
int afx_sfx_programs_attach(int number, const void *data, uint32_t size,
                            afx_asset_t asset);
/* the attached program bank of the identity low and high, or null */
const afx_bank_t *afx_sfx_programs_bank(uint32_t low, uint32_t high);
/* stop the voices of program bank number, and the sequences' flows that
 * play from it, and free its flows, so its asset may go. it waits for AICAflow
 * to give their channels back, up to a tenth of a second */
void afx_sfx_programs_detach(int number);
/* keep a copy of sequence bank number, in place of the one there was, whose
 * sequences' flows go. it returns 0, or -1 for one that isn't a sequence bank
 * or finds no room */
int afx_sfx_sequences_attach(int number, const void *data, uint32_t size);
/* a MIDI message to port: status, with its channel, and its data bytes.
 * priority, 0 to 31, ranks a note-on's voices for a channel's taking */
void afx_sfx_midi(int port, uint8_t status, uint8_t first, uint8_t second,
                  uint8_t priority);
/* set port's channels by the bank, program and controller events of
 * sequence number of sequence bank bank, in the sequence's order */
void afx_sfx_sequence_start(int port, int bank, int number);
/* release every voice of port */
void afx_sfx_port_stop(int port);
/* the port's effect level, as sdMidiSetFxLev gives it: -128 to 127. the
 * notes that start after it send to the DSP at their split's level plus
 * half of it, in quarters of the chip's steps, as manatee.drv's do: -119
 * and below send nothing. the notes that sound keep theirs */
void afx_sfx_port_effect(int port, int level);
/* the chip's level, 0 to 15, that manatee.drv sets as a note starts for a
 * send's or a direct level of quarters, 0 to 63, which is four times the
 * split's own, at a port's level of -128 to 127: the port adds half its
 * level, and the sum holds within 0 to 63 */
int afx_sfx_driver_level(int quarters, int port_level);
/* the chip's total level, 0 to 255, that manatee.drv sets for a voice's
 * linear level of 0 to 255, held within it: its table at 0x4f70. the driver
 * multiplies a note's velocity by its curve, its channel's volume and
 * expression and what its split's total level leaves to that level, and adds
 * twice its port's volume */
int afx_sfx_driver_total(int linear);
/* the chip's pan that manatee.drv gives a MIDI pan of 0 to 127, held
 * within it: the 3 dB steps by which the side away from the pan falls, 0 to
 * 15 to the right and -1 to -15 to the left */
int afx_sfx_pan_steps(int pan);
/* pan every voice centred while mono isn't 0 */
void afx_sfx_mono(int mono);
/* the master volume, level 0 to 15: each step below 15 takes every voice
 * 3 dB lower, and 0 silences them */
void afx_sfx_master(int level);
/* the frame's work, as the head of this file says */
void afx_sfx_frame(void);
/* stop every voice, and drop every bank. call it before afx_shutdown() */
void afx_sfx_shutdown(void);

#endif
