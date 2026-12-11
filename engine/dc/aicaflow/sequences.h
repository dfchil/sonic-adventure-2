/* the game's sequences, played as AICAflow flows by the stand-ins in
 * aicaflow_sound.c.
 *
 * make dc-disc, given AICAFORGE, converts each sequence of an MLT file that
 * the game plays as a sequence and that plays a note into an AICAflow flow at
 * build time, with AICAforge's afx_mlt, and packs a file's flows into a flow
 * file beside it on the disc (config/images.mk, tools/sequence_flows.py): the
 * MLT's name with .SQF in place of its extension, .MLT or, for a packed MLT,
 * .PRS. a flow plays from the program banks of the game's own upload, which it
 * names by their identity: AICAforge's FNV-1a of the bank's bytes, which
 * sfx.c gives each program bank it attaches.
 *
 * a flow file holds "SQF1", the count of flows, then a record of 12 bytes for
 * each: its sequence bank, its sequence, two bytes of 0, and the flow's offset
 * in the file and its bytes. each flow is an AFX file, or for a sequence that
 * loops forever an AFM song, at an offset of a multiple of 32. its words are
 * little-endian.
 *
 * a sequence's start on a port plays its flow, if it has one, at the port's
 * volume less the master volume's fall, and the port plays until the flow
 * ends, or until the game stops it: a song of a loop never ends, as the
 * driver's loop doesn't. the game's sequences loop so to keep their port, and
 * the sound's slot, playing after the sound itself. the port's pan, pitch and
 * effect level move the flow's lane 0, on which afx_mlt puts every channel,
 * as manatee.drv, the game's sound driver, moves the port's voices: a flow of
 * no lanes keeps its own. a pause pauses the flow's instance, whose notes
 * go, and a continue resumes it where it stopped, with none of them, as
 * manatee.drv pauses and continues a port.
 *
 * none of these calls may be made from an interrupt handler */
#ifndef AICAFLOW_SEQUENCES_H
#define AICAFLOW_SEQUENCES_H

#include <aicaflow/bank.h>
#include <stdint.h>

/* upload the flows of the flow file of size bytes at data, in place of those
 * of the same sequences. a flow whose banks sound memory doesn't hold is
 * left out. it returns the flows uploaded, or -1 for data that isn't a flow
 * file */
int afx_sequences_attach(const void *data, uint32_t size);
/* stop and free the flows of sequence bank number */
void afx_sequences_bank_detach(int number);
/* stop and free the flows that play from bank, so that it may go */
void afx_sequences_programs_detach(const afx_bank_t *bank);
/* play sequence number of sequence bank bank on port, in place of what the
 * port plays. it returns 1 where the sequence has a flow, else 0 */
int afx_sequences_play(int port, int bank, int number);
/* stop the port's flow */
void afx_sequences_stop(int port);
/* whether the port's flow plays, or waits to start */
int afx_sequences_playing(int port);
/* whether the port is paused, from a pause until a continue or a play */
int afx_sequences_paused(int port);
/* pause the port's flow where paused isn't 0, and resume it where it is 0:
 * a flow that waits to start waits for the resume. a play ends the pause */
void afx_sequences_pause(int port, int paused);
/* the port's volume, as sdMidiSetVol gives it: 0 plays the flow as it was
 * converted, and each step below it 0.375 dB lower */
void afx_sequences_volume(int port, int volume);
/* the port's pan, as sdMidiSetPan gives it: -128 to 127, 0 the middle.
 * manatee.drv adds it to each voice's MIDI pan of 0 to 127, which keeps the
 * middle from 48 to 79. the flow moves by as many of the chip's steps as a
 * voice at the middle does, a voice the sequence pans too */
void afx_sequences_pan(int port, int pan);
/* the port's pitch, as sdMidiSetPitch gives it: 1/256 of a semitone, as
 * manatee.drv adds it to each voice's. the flow follows it from an octave
 * down to 7 semitones up, in steps of 1/256 of its frequency */
void afx_sequences_pitch(int port, int pitch);
/* the port's effect level, as sdMidiSetFxLev gives it: -128 to 127, 0 the
 * level the flow was converted at. manatee.drv adds half of it to the send of
 * each note that starts after it, in quarters of the chip's steps
 * (afx_sfx_driver_level). the flow's lane takes its sends down by the share
 * of a full send that the level leaves, at once: -119 and below silence them,
 * and a level above 0 keeps them as they were converted */
void afx_sequences_effect(int port, int level);
/* the master volume, 0 to 15: each step below 15 takes the flows 3 dB lower,
 * and 0 silences them */
void afx_sequences_master(int level);
/* once a frame: start the flows that wait for channels, and note those that
 * ended */
void afx_sequences_frame(void);
/* stop and free every flow. call it before sfx.c drops its banks */
void afx_sequences_shutdown(void);

#endif
