# AICAflow on Shinobi

The platform layer that runs [AICAflow](https://github.com/dfchil/AICAflow)'s
SH4 library over the SDK in this tree, and AICAflow in place of the SDK's
sound library. `make dc AICAFLOW=/path/to/AICAflow` (or `dc-disc`) builds it
into every image; without `AICAFLOW`, nothing builds or links it.

With `AICAFLOW` set, the SDK's sound driver never starts:

- ADX's music, voices and movie sound play through AICAflow's stream channels,
  by the middleware's sound buffer table (`mw_afx.c`).
- The game's calls of the SDK's sound library go to stand-ins
  (`aicaflow_sound.c`). They start AICAflow, upload the game's sound banks to
  sound memory through it, and keep the ports' state.
- The game's sound effects play from the MIDI messages it sends its ports,
  through AICAflow's flows (`sfx.c`, [below](#sound-effects)).
- ADX's blocks decode in AICAflow's SH-4 assembly (`<aicaflow/adx.h>`,
  `sdk/sofdec/adx_dcd3.c`), which gives the samples of the C it stands in for
  (`tests/test_adx_decode.py`).
- ADX's server runs in Kamui's waits for the flip, where the frame has time
  to spare, rather than in the vertical blank's interrupt
  (`src/sound/adx.c`, `sdk/sofdec/adx_inis.c`).
- AICAflow's splash ends the logos, after Sofdec's where the edition shows
  it (`splash.c`, [below](#the-splash)).
- `AICAFLOW_SELFTEST=1` adds a hardware self-test at boot (`selftest.c`),
  which reports through kos-tool's GD resident.

## Building

From the tree's root, with a checkout of AICAflow's main from 3ce7c03 on,
which has `AFX_NO_FILE_IO`, `aicaflow/stream.h`, `aicaflow/adx.h` and a
splash that gives its sound's bank back after a skip, and with SH4ZAM
fetched (`make dc-check` fetches it):

```sh
make -f engine/dc/aicaflow/aicaflow.mk AICAFLOW=/path/to/AICAflow
make -f engine/dc/aicaflow/aicaflow.mk check AICAFLOW=/path/to/AICAflow
```

The first writes `build/aicaflow/libaicaflow.a` with the port's compiler
flags, and `build/aicaflow/splash_audio.o`, which the main executable links
whole. The second runs the layer on the PC, against a stand-in for the SDK
(`test/`) over AICAflow's software sound chip, and runs AICAflow's console
checks through it, then the effects' own (`test/check_sfx.c`) and the
splash's (`test/check_splash.c`). Both of those run in real time, and a
loaded PC can fail check_sfx's timing.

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
  velocity by the split's curve, the channel's volume and expression, its
  pan, or none in mono.
- A note-off mutes the flow's lane, which keys its channel off, so that the
  split's release sounds as the chip plays it. The voice stops once that
  release would have ended, and a split that doesn't loop stops once its
  sample has.
- A note that finds no channel takes one from the voice of lowest priority,
  then one released, then the oldest, but never from one of higher priority.
- The game's calls only record, and `aicaflow_sound_frame` sends AICAflow
  the frame's starts, patches and stops, after the game's sound update.
- A sequence bank (SMSB) stays in main memory. A sequence's start sets its
  port's channels' banks, programs and controls, which is how the game sets
  up the ring and character sounds, and plays none of its notes.

Not yet: the notes of sequences, drum banks (SMDB), noise splits, which no
AICAflow flow can play, the master volume's step down in mono, and the DSP's
effect program and the ports' sends to it.

## The splash

AICAflow's splash (its `driver/splash`) ends the logos: its logo turns in
out of the fog while a pulse, struck faster and faster, rings the DSP into a
chord. It runs about 7.7 s with the sound's tail, by Shinobi's timer, and
Start fades it out in half a second.

- The picture follows AICAflow's timeline and draws its logo's strips with
  Ninja's `njDrawPolygon` on the logos' black screen (`splash.c`). The fog,
  which AICAflow's draws with the PVR's table fog, is in the vertices'
  colours.
- The sound is AICAflow's DSP program, bank and flow (`splash_audio.c`). It
  takes 129 KB of sound memory, most of it the DSP's delay ring, and gives it
  all back at the end. Where it doesn't load, the picture plays alone.
- `splash.c` is in OTHERPRINT's overlay, which takes it from the archive.
  `splash_audio.c` is in the main executable (dc.mk's
  `DC_AICAFLOW_RESIDENT`), with the DSP presets and the bank and flow it
  takes from the archive, so the overlay calls the main executable's AICAflow
  and holds none of its own.
- The game has no DSP program of its own yet (above), so the splash has the
  DSP to itself, and turns it off as it ends.

## Using it

dc.mk does this for the game. Elsewhere, link the archive ahead of the SDK's
objects and libgcc, embed AICAflow's `firmware/aicaflow.drv`, and then:

1. Have Shinobi's hardware and heap up, and its sound library down.
   AICAflow replaces that library's ARM7 driver and takes its DMA channel.
2. `afx_shinobi_init()`, then `afx_init()`.
3. Call `afx_shinobi_poll()` once a frame.

Banks and flows load from memory only; read files with GDFS. Of AICAflow's
DSP effect presets only the splash's sound calls any; they work their
coefficients out with the SDK's math, and what more of it `include/math.h`
gives them.

Shinobi has no threads, so a wait inside AICAflow holds the game for its
length: up to a second in `afx_init()`, and a few milliseconds when a DSP
scene loads. Do both outside play.

## What it takes from the SDK

`syG2Read`, `syG2Write`, the `syG2Dma*` calls, `syChainAddHandler`,
`syTmrGetCount`, the heap, and the C string functions. It writes the level 4
external interrupt mask and the sound chip's registers itself. The splash
also takes `syTmrDiffCount`, `syTmrCountToMicro`, Ninja's `njDrawPolygon`,
`njColorBlendingMode` and fog switches, and the math library's `powf`,
`cos`, `_in_coss`, `_in_exps` and `_in_pows`.

## Checked on a Dreamcast

- The self-test: `afx_init()` in 24 ms, a PCM16 stereo and an ADPCM mono
  stream with every frame played and no underrun, and the game running on.
- The game: the title screen and the attract demo play ADX's music and
  voices at 60 FPS with no underrun, and 96 to 100% of ADX's server passes
  run in Kamui's waits. The readout's sound page shows these figures.

The splash isn't, yet: the PC check plays it over the software chip, into a
stand-in for Ninja's call.

The PC check's stand-in moves DMA data at once and knows nothing of the G2
bus's FIFO, so only a console shows timing.
