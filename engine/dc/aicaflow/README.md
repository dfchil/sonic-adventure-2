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
- `AICAFLOW_SELFTEST=1` adds a hardware self-test at boot (`selftest.c`),
  which reports through kos-tool's GD resident.

## Building

From the tree's root, with a checkout of AICAflow that has `AFX_NO_FILE_IO`,
`aicaflow/stream.h` and `aicaflow/adx.h` (its `feature/adx-codec` branch,
until main holds it), and with SH4ZAM fetched (`make dc-check` fetches it):

```sh
make -f engine/dc/aicaflow/aicaflow.mk AICAFLOW=/path/to/AICAflow
make -f engine/dc/aicaflow/aicaflow.mk check AICAFLOW=/path/to/AICAflow
```

The first writes `build/aicaflow/libaicaflow.a` with the port's compiler
flags. The second runs the layer on the PC, against a stand-in for the SDK
(`test/`) over AICAflow's software sound chip, and runs AICAflow's console
checks through it, then the effects' own (`test/check_sfx.c`).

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

## Using it

dc.mk does this for the game. Elsewhere, link the archive ahead of the SDK's
objects and libgcc, embed AICAflow's `firmware/aicaflow.drv`, and then:

1. Have Shinobi's hardware and heap up, and its sound library down.
   AICAflow replaces that library's ARM7 driver and takes its DMA channel.
2. `afx_shinobi_init()`, then `afx_init()`.
3. Call `afx_shinobi_poll()` once a frame.

Banks and flows load from memory only; read files with GDFS. AICAflow's DSP
effect presets are left out.

Shinobi has no threads, so a wait inside AICAflow holds the game for its
length: up to a second in `afx_init()`, and a few milliseconds when a DSP
scene loads. Do both outside play.

## What it takes from the SDK

`syG2Read`, `syG2Write`, the `syG2Dma*` calls, `syChainAddHandler`,
`syTmrGetCount`, the heap, and the C string functions. It writes the level 4
external interrupt mask and the sound chip's registers itself.

## Checked on a Dreamcast

- The self-test: `afx_init()` in 24 ms, a PCM16 stereo and an ADPCM mono
  stream with every frame played and no underrun, and the game running on.
- The game: the title screen and the attract demo play ADX's music and
  voices at 60 FPS with no underrun, and 96 to 100% of ADX's server passes
  run in Kamui's waits. The readout's sound page shows these figures.

The PC check's stand-in moves DMA data at once and knows nothing of the G2
bus's FIFO, so only a console shows timing.
