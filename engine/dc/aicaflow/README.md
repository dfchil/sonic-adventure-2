# AICAflow on Shinobi

The platform layer that runs [AICAflow](https://github.com/dfchil/AICAflow)'s
SH4 library over the SDK in this tree, and AICAflow in place of the SDK's
sound library. `make dc AICAFLOW=/path/to/AICAflow` (or `dc-disc`) builds it
into every image; without `AICAFLOW`, nothing builds or links it.

With `AICAFLOW` set, the SDK's sound driver never starts:

- ADX's music, voices and movie sound play through AICAflow's stream channels,
  by the middleware's sound buffer table (`mw_afx.c`). A full-screen movie's
  loop waits on no frame, so the player's server (`mwPlyExecServer`,
  `sdk/middleware/mwply.c`) runs AICAflow's work for it. When the renderer
  runs dry and moves on to the play position, the stream goes on from its
  next write, as the hardware's ring did, and the readout's sound page counts
  it as a gap.
- The game's calls of the SDK's sound library go to stand-ins
  (`aicaflow_sound.c`). They start AICAflow, upload the game's sound banks to
  sound memory through it, and keep the ports' state.
- The game's sound effects play from the MIDI messages it sends its ports,
  through AICAflow's flows (`sfx.c`, [below](#sound-effects)).
- The game's DSP effect, its program bank's delay and reverb, runs on
  AICAflow's DSP, translated from the game's banks (`fx_program.c`,
  [below](#the-effect)).
- The master volume (`sdSndSetMasterVol`), which the game steps down 3 dB in
  mono, lowers each voice's total level, each stream's gain and the sequence gain ([below](#the-master-volume)).
- ADX's blocks decode in AICAflow's SH-4 assembly (`<aicaflow/adx.h>`,
  `sdk/sofdec/adx_dcd3.c`), which gives the samples of the C it stands in for
  (`tests/test_adx_decode.py`).
- ADX's server runs in Kamui's waits for the flip, where the frame has time
  to spare, rather than in the vertical blank's interrupt
  (`src/sound/adx.c`, `sdk/sofdec/adx_inis.c`), and AICAflow's work for the
  frame follows it there.
- AICAflow's splash ends the logos, after Sofdec's where the edition shows
  it (`splash.c`, [below](#the-splash)).

## Building

From the tree's root, with a checkout of AICAflow's main from 34177db
(dfchil/AICAflow#65) on, and with SH4ZAM fetched (`make dc-check` fetches
it):

```sh
make -f engine/dc/aicaflow/aicaflow.mk AICAFLOW=/path/to/AICAflow
make -f engine/dc/aicaflow/aicaflow.mk check AICAFLOW=/path/to/AICAflow
```

`make dc-disc` with `AICAFLOW` needs `DISC_FILES`: the boot file outgrows
the sectors that the retail disc's layout, which `GDI` patches in place,
leaves it, and a disc built from the files lays its track out afresh.
With `AICAFORGE` too, `make dc-disc` converts the sequences the game plays
into flows on the disc ([below](#sequences)).

The first writes `build/aicaflow/libaicaflow.a`, and the two objects the
main executable links whole (dc.mk's `DC_AICAFLOW_RESIDENT`). The second
runs the layer on the PC over AICAflow's software sound chip, against a
stand-in for the SDK (`test/`): AICAflow's console checks, then the
effects' and a sequence flow's, the DSP effect's and the splash's.
`check_sfx` runs on a clock of its own, which moves as it is read; the
others on the PC's.

## Sound effects

The game plays its effects as MIDI notes on the sound library's ports, from
the program banks (SMPB) it downloads. A program holds up to four layers of
splits, and a split begins with the sound chip's channel registers, which are
an AICAflow setup as they stand.

- A program bank, once in sound memory, keeps its tables in main memory, and
  each split gets a flow of one channel bound to the bank: one note, then
  park. Splits of the same registers share a flow.
- A note-on starts the flow of each layer's split for the key and velocity,
  and patches its pitch, level and pan in before the note sounds: the key
  from the split's own note, its fine tune, the channel's bend, the
  velocity by the split's curve, the channel's volume and expression, and
  the split's own pan moved by the channel's, or none in mono. The pan is
  `manatee.drv` 2.02.08's: it adds the channel's MIDI pan, less 64, to the
  MIDI pan the split's own stands for, keeps 48 to 79 in the middle and
  turns the rest into the chip's pan by its table.
- The level is the driver's too. It multiplies the velocity by the split's
  curve, the channel's volume times its expression, and what the split's
  total level leaves of 256 into a linear level of 0 to 255, and turns that
  into the chip's total level by its table at 0x4f70, about 17.6 dB for each
  halving. At a volume of 100, at which the game plays its effects, a note
  plays 6.4 dB down, and a split's total level of 20 takes 2.6 dB off it.
- A note-off mutes the flow's lane, which keys its channel off, so that the
  split's release sounds as the chip plays it. The voice stops once that
  release would have ended, and a split that doesn't loop stops once its
  sample has. A pitch change charges the samples already played at the old
  pitch before setting the deadline for the rest.
- Notes and sequences share the 58 MIDI channels the game requests. The
  other six channels fit three stereo streams. A waiting note expires after
  100 ms and a waiting sequence after one second.
- A note that finds no channel takes one from the voice of lowest priority,
  then one released, then the oldest, but never from one of higher priority.
- The game's calls only record, and `aicaflow_sound_frame` sends AICAflow
  the frame's starts, patches and stops, after the game's sound update: in a
  wait of Kamui's for the flip with 3 ms left before the blank, after ADX's
  server, or after the flip where no wait had that room.
- A sequence bank (SMSB) stays in main memory. A sequence's start sets its
  port's channels' banks, programs and controls, which is how the game sets
  up the ring and character sounds. Its notes play from a flow of their own,
  where the disc holds one ([below](#sequences)).
- A note's send to the DSP and its direct level play as `manatee.drv` sets
  them as the note starts: through the driver's table of levels (at 0x5070 in
  the driver), which plays a split's level of 1 to 14 3 to 9 dB louder than
  its registers hold, with the port's effect level (`sdMidiSetFxLev`) added
  to the send. The game sets that level only in the cart race: 0 in a
  tunnel, which adds nothing, and -127 in the open, which silences the
  send. An effect's note keeps the send it started with, as the
  driver's do. A sequence's flow plays its sends as a port at 0 does, and
  the port's level moves the flow's DSP-send lane, which takes the sends of
  the notes that sound with it.

Not yet: noise splits, which no AICAflow flow can play.

A split's drum group plays as none: only five splits of
`CHAO_SOUND_STD.MLT`'s bank 13 have one, and no note of a group starts
while another of it sounds. The game holds no drum banks (SMDB).

## Sequences

The game plays some of its sounds as sequences of its MLT files: a sound of
its lists whose number is 50 or more, whose bank is 6, or that its list
flags (`sound_plays_as` in `src/sound/sound.c`). Only two lists flag any: an
event's flags its track, sequence 0 of bank 4, and the Chao world's flags
sequences 0 to 14 of bank 4. The events' MLT files are in `SONIC2/EVENT`,
and before each event the game loads `E_TEST.MLT`, whose program bank 0 an
event's channels play from where they select no bank of their own. Its
other MLT files, a character's, a stage's, the menus', the Chao world's and
the kart races', are in `SONIC2`, packed as PRS files.

- `make dc-disc` with `AICAFLOW`, `AICAFORGE` (a checkout of
  [AICAforge](https://github.com/dfchil/AICAforge)'s main) and `DISC_FILES`
  converts each of those sequences that plays a note into an AFX flow with
  AICAforge's `afx_mlt`, into a flow file beside its MLT on the disc, `.SQF`
  in place of `.MLT` or `.PRS` (`tools/sequence_flows.py` says how). Make
  publishes them under `build/dc/flows/package` with a size and SHA-256
  inventory. The disc build checks it before packing. A bank without notes
  gets an empty table so the game can report a missing file separately.
- A flow names its program banks by AICAforge's identity, FNV-1a of the
  bank's bytes, which `sfx.c` gives each program bank the game uploads, so
  the flow plays the samples already in sound memory. Its notes need up to
  four banks, and `afx_mlt` reports a note it leaves out.
- A flow's notes play at the driver's levels, as an effect's do: `afx_mlt`
  works each voice's total level out from the velocity, the channel's volume
  and expression and the split's total level through the driver's table at
  0x4f70, and its send and direct level through the one at 0x5070, as at a
  port whose volume and effect level are 0. `sequences.c` adds those two
  through the flow's gain and its DSP-send lane.
- In a Forge build the game also reads the flow file with each MLT (`src/sound/sound.c`),
  and `sequences.c` uploads its flows, bound to those banks. A flow whose
  banks sound memory doesn't hold is left out, and its sequence plays its
  controls alone, as on a disc without flow files. The sound readout shows
  how many requested flows attached, how many tables failed to load and
  the last stream startup error. After repeated startup failures the port
  drains silently on the system timer so the movie can finish.
- A sequence's start on a port plays its flow, and `sdMidiGetStat` reports
  the port playing until the flow ends, as the game waits on it. A stop
  stops the flow.
- A pause pauses the flow's instance (`afx_instance_pause`), and a continue
  rebuilds it where it stopped (`afx_instance_rebuild`), with its next event
  as long after the continue as it was to come after the pause. The notes
  the pause stopped don't sound again. manatee.drv does the same: its pause
  keys the port's voices off and holds its events, and its continue sends
  the events on. Its voices ring out, where AICAflow's pause cuts them.
- A sequence that loops forever, 361 of the 1010 the game plays, becomes an
  AFM song in place of an AFX flow: the sequence until its loop's passes
  repeat, then those passes again and again. As with the driver, it keeps
  the port playing until the game stops it, and so its sound's slot taken.
- The port's volume (`sdMidiSetVol`) and the master volume set the flow's
  gain. The driver adds twice the port's volume to each voice's linear
  level; the gain follows what that takes from a voice at the full level,
  and each step of the master volume below 15 takes it 3 dB lower.
- The port's pan (`sdMidiSetPan`) and pitch (`sdMidiSetPitch`) move the
  flow's one lane, on which `afx_mlt` puts all its channels, as the driver
  moves the port's voices: the pan by as many of the chip's steps as a voice
  in the middle would move, and the pitch from an octave down to 7 semitones
  up, in steps of about 7 cents.
- A program bank that goes, or a sequence bank that another replaces, first
  stops and frees the flows that play from it.

## The effect

The game downloads the DSP's program bank (SFPB) and output bank (SFOB)
with its sound banks, and sets the effect after each download
(`sdSndSetFxPrg`). Its one program is a delay and a reverb, which reads the
voices' sends on MIXS0, keeps a ring of 128 KB in sound memory, and returns
on EFREG0 and EFREG1.

- A program in the bank is an image of the chip's DSP registers: COEF,
  MADRS and MPRO, each register in a word of its own, with the ring's size
  (RBL). `fx_program.c` gives every coefficient, address and step to
  AICAflow's DSP builder, which packs a step into the same four words and
  checks it: no TABLE, no return past EFREG1, memory only on odd steps.
- An output gives each return a level and a pan, which become the returns'
  words for EFREG0 and EFREG1, the two AICAflow routes.
- Setting the effect installs the program as AICAflow's DSP scene, with its
  ring of the program's RBL, and clearing it turns the DSP off. The banks
  stay in main memory, translated, and none of their bytes goes to sound
  memory.
- The splash's sound takes the DSP for its own scene, and the game's effect
  goes back in as it ends.

## The master volume

The game sets the master volume, 0 to 15, to 15 in stereo and 14 in mono.
AICAflow's firmware keeps the chip's own master volume full, so the stand-in
applies each 3 dB step at the sources. Level 0 silences the sources.

- A voice's total level gains 8 of its 0.375 dB steps a step (`sfx.c`).
- A stream's gain falls 3 dB a step with its volume (`mw_afx.c`), from the
  sound buffers' next pass. Its gain halves every 6 dB the renderer's volume
  and the master volume take off, and 48 dB down is silent.
- The DSP receives those lower levels. Its returns stay at the bank's levels
  so a volume change leaves the delay ring and any existing tail intact.

The mono setting centers sound effects. The driver has no common output
fold-down control. Movies, music, authored sequence pans and effect returns
can still be stereo.

## The splash

AICAflow's splash (its `driver/splash`) ends the logos: about 5.5 s of its
logo and fanfare, by Shinobi's timer, which Start fades out in half a
second.

- The picture follows AICAflow's timeline and draws its logo's strips with
  Ninja's `njDrawPolygon` on the logos' black screen (`splash.c`): the
  chip's strokes until the name comes in, out of sight past the screen's
  right edge, which the PVR clips. The fog, which AICAflow's draws with the
  PVR's table fog, is in the vertices' colours.
- The sound is AICAflow's DSP program, bank and flow (`splash_audio.c`). It
  takes 149 KB of sound memory, most of it the DSP's delay ring and the 21 KB
  flow, and gives it all back at the end. The flow plays on up to 57 of the
  chip's 64 channels. Where it doesn't load, the picture plays alone.
- `splash.c` is in OTHERPRINT's overlay, and `splash_audio.c` in the main
  executable (dc.mk's `DC_AICAFLOW_RESIDENT` says why).

## What it takes from the SDK

`syG2Read`, `syG2Write`, the `syG2Dma*` calls, `syChainAddHandler` and
`syChainDeleteHandler`, `syTmrGetCount`, `syTmrDiffCount` and
`syTmrCountToMicro`, the heap, and the C string functions. It writes the
level 4 external interrupt mask and the sound chip's registers itself. The
splash also takes Ninja's `njDrawPolygon`, `njColorBlendingMode` and fog
switches. Its math comes from `include/math.h`, over the SDK's `_in_coss`,
`_in_exps` and `_in_pows`, and the sequences take `powf`.

Shinobi has no threads, so a wait inside AICAflow holds the game for its
length: up to a second in `afx_init()`, and a few milliseconds when a DSP
scene loads.

`syG2Write` locks the bus for each call: it masks interrupts, suspends the
G2 DMA channels and waits for the FIFOs. `aicaflow.mk` builds AICAflow with
`AFX_HOST_G2_LOCK=1`, so where AICAflow has that switch (dfchil/AICAflow#58)
it locks the bus once for a command's words through
`aicaflow_shinobi.c`'s `afx_host_g2_lock()`, which writes the channels'
suspend registers itself. On a console that took a command from about 0.1 ms
to about 0.03 ms. An AICAflow without the switch ignores it, and writes each
word through `syG2Write`.

`aicaflow.mk` builds AICAflow with `AFX_HOST_STREAM_CLOCK_MS=64` as well: a
stream reads the sound chip's clock over G2 once in 64 ms and works it out
from `afx_host_timer_ms_gettime64()` in between, which counts the console's
real milliseconds with Shinobi's timer.

## Checked on a Dreamcast

- The game: the title screen and the attract demo play ADX's music and
  voices at 60 FPS with no underrun, and 96 to 100% of ADX's server passes
  run in Kamui's waits. The readout's sound page counts the underruns.
- The splash plays after the edition's logo, and its fanfare peaks at
  -3.1 dBFS on the HDMI capture, then rings out before the intro.
- The levels, in City Escape against Sega's driver on the same console:
  - effects at volumes of 127, 100 and 64, and program 35's two layers of
    total levels 20 and 30, play within 0.1 dB of it, and so do effects'
    sends and direct levels;
  - the same program as sequence 4:53, and sequences at a port volume of
    -30 and at a volume of 85, play within 0.3 dB of it;
  - the cart race's effect level of -127 silences the reverb, as the
    driver's does.
- Ordinary play, the title screen and the attract demo with no test patch,
  against Sega's driver on the same console:
  - the title music's two channels each play within 0.1 dB of it, their sum
    within 0.2 dB in each third of an octave, and the right channel on the
    same sample as the left;
  - the demo's music, voices and effects play within 0.1 dB of it in each
    band from 20 Hz to 20 kHz.
- Pause and continue, the game's own sound pause every 10 s for 3 s through
  the attract demo, against Sega's driver: every pause silences and every
  continue brings the sound back, and between the pauses the sound plays as
  often and as loud, within 0.6 dB.

The PC check's stand-in moves DMA data at once and knows nothing of the G2
bus's FIFO, so only a console shows timing.
