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
- The game's DSP effect, its program bank's delay and reverb, runs on
  AICAflow's DSP, translated from the game's banks (`fx_program.c`,
  [below](#the-effect)).
- The master volume (`sdSndSetMasterVol`), which the game steps down 3 dB in
  mono, lowers each voice's total level, each stream's gain and the effect's
  returns ([below](#the-master-volume)).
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

From the tree's root, with a checkout of AICAflow's main from 93121f1
(dfchil/AICAflow#51) on, and with SH4ZAM fetched (`make dc-check` fetches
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

The first writes `build/aicaflow/libaicaflow.a` with the port's compiler
flags, and `build/aicaflow/splash_audio.o` and `build/aicaflow/fx_program.o`,
which the main executable links whole. The second runs the layer on the PC,
against a stand-in for the SDK (`test/`) over AICAflow's software sound
chip, and runs AICAflow's console checks through it, then the effects' and
a sequence flow's (`test/check_sfx.c`), the DSP effect's
(`test/check_fx_program.c`) and the splash's (`test/check_splash.c`). The
splash's runs in real time; the effects' runs on a clock of its own, which
a busy PC doesn't upset.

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
  Read as the chip's own steps, they took 20 and 7.5 dB.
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

The game needs no drum banks (SMDB): none of its MLT files holds one. Five
splits, programs 0 to 4 of bank 13 in `CHAO_SOUND_STD.MLT`, set a split's
drum mode and drum group (its bytes 0x2d and 0x2e). As such a note starts,
`manatee.drv` keys off the voices of its port and channel in the same group.
Neither `sfx.c` nor `afx_mlt` does this, and it changes nothing: no list
plays bank 13 as effects, and in the Chao world's sequences that play it
(4:0 to 4:5 and 4:10 to 4:14) no note of a group starts while another of
the same group still has its key down.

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

- `make dc-disc` with `AICAFLOW`, `AICAFORGE`, a checkout of
  [AICAforge](https://github.com/dfchil/AICAforge)'s main, and `DISC_FILES`
  converts them at build time (`config/images.mk`). It builds `afx_mlt`
  against `AICAFLOW`'s format, and `tools/sequence_flows.py` converts each
  event's MLT with `E_TEST.MLT` beside it, and each packed MLT, unpacked with
  `prskit`, alone: the sequences the game plays of it play from its own banks.
  Each of those sequences that plays a note becomes an AFX flow, which plays
  its notes on AICAflow's channels from the program banks they select, and an
  MLT's flows go to a flow file beside it on the disc, its name with `.SQF` in
  place of `.MLT` or `.PRS` (`sequences.h`). A sequence the game never plays
  as one, such as those of the voices' bank 3, gets no flow. Neither the
  disc's files nor the flows go into the tree: make writes them under
  `build/dc/flows`.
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
- The game's load of an MLT reads its flow file too (`src/sound/sound.c`),
  and `sequences.c` uploads its flows, bound to those banks. A flow whose
  banks sound memory doesn't hold is left out, and its sequence plays its
  controls alone, as on a disc without flow files.
- A sequence's start on a port plays its flow, and `sdMidiGetStat` reports
  the port playing until the flow ends, as the game waits on it. A stop
  stops the flow.
- A pause pauses the flow's instance (`afx_instance_pause`), and a continue
  rebuilds it where it stopped (`afx_instance_rebuild`), with its next event
  as long after the continue as it was to come after the pause. The notes
  the pause stopped don't sound again. manatee.drv does the same: its pause
  keys the port's voices off and holds its events, and its continue sends
  the events on. Its voices ring out, where AICAflow's pause cuts them.
- A sequence that loops forever becomes an AFM song in place of an AFX flow,
  and the flow file holds it as it holds a flow. The driver goes back from
  a sequence's second loop mark to its first while notes still sound, and
  the song plays the sequence until the loop's passes repeat, then those
  passes again and again, its voices playing on across each join. It never
  ends by itself: the port plays until the game stops it, as with the
  driver. Of the 1010 sequences the game plays as sequences, 361 loop so,
  each a sound and then a loop with nothing in it. That loop keeps the port
  playing, so the sound's slot in `src/sound/sound.c` stays taken until the
  game stops it, and isn't freed after one pass of the sound.
- The port's volume (`sdMidiSetVol`) and the master volume set the flow's
  gain. The driver adds twice the port's volume to each voice's linear
  level; the gain follows what that takes from a voice at the full level,
  and each step of the master volume below 15 takes it 3 dB lower.
- The port's pan (`sdMidiSetPan`) and pitch (`sdMidiSetPitch`) move the
  flow, as they move the port's voices in `manatee.drv` 2.02.08, the game's
  sound driver. `afx_mlt` puts each flow's channels on one AICAflow lane,
  and `sequences.c` moves it with `afx_instance_lanes_set`. The driver adds
  the pan, -128 to 127, to a voice's MIDI pan, keeps 48 to 79 in the middle
  and turns the rest into the chip's pan by a table. The lane moves the flow
  by as many of the chip's steps as a voice in the middle would move. The
  driver adds the pitch to a voice's in 1/256 of a semitone; the lane follows
  it from an octave down to 7 semitones up, in steps of 1/256 of the
  frequency, about 7 cents. A flow converted before the lanes keeps its own
  pan and pitch.
- A program bank that goes, or a sequence bank that another replaces, first
  stops and frees the flows that play from it.

Without `AICAFORGE`, `make dc-disc` says it skips the flows, and the
sequences play their controls alone.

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
- The splash's sound takes the DSP for its own scene and turns it off as it
  ends; then the game's effect goes back in. `fx_program.c` is in the main
  executable (`DC_AICAFLOW_RESIDENT`), so the splash's overlay puts back the
  effect the main executable holds.

## The master volume

The game sets the master volume, 0 to 15, to 15 in stereo and 14 in mono.
AICAflow's firmware keeps the chip's own master volume full, so the stand-in
takes each step below 15 off what AICAflow sets per voice, stream and
return, 3 dB a step as the chip's would, and 0 silences them:

- A voice's total level gains 8 of its 0.375 dB steps a step (`sfx.c`).
- A stream's gain falls 3 dB a step with its volume (`mw_afx.c`), from the
  sound buffers' next pass.
- Each of the effect's returns falls a level a step, and the program goes in
  again with them (`fx_program.c`).

## The splash

AICAflow's splash (its `driver/splash`) ends the logos: its chip alone turns
in out of the fog and comes close until it nearly fills the screen, then
pulls back to the whole logo, "AICA" now beside it, while a fanfare spells
the name. It lands at 2 s on the fanfare's chord, which the DSP rings on,
as "flow" fades in beside "AICA", fully there by 2.25 s, and drifts closer
as it fades out. It runs about 5.5 s with the sound's tail, by Shinobi's
timer, and Start fades it out in half a second.

- The picture follows AICAflow's timeline and draws its logo's strips with
  Ninja's `njDrawPolygon` on the logos' black screen (`splash.c`): the
  chip's strokes until the name comes in, out of sight past the screen's
  right edge, which the PVR clips. The fog, which AICAflow's draws with the
  PVR's table fog, is in the vertices' colours.
- The sound is AICAflow's DSP program, bank and flow (`splash_audio.c`). It
  takes 149 KB of sound memory, most of it the DSP's delay ring and the 21 KB
  flow, and gives it all back at the end. The flow plays on up to 57 of the
  chip's 64 channels. Where it doesn't load, the picture plays alone.
- `splash.c` is in OTHERPRINT's overlay, which takes it from the archive.
  `splash_audio.c` is in the main executable (dc.mk's
  `DC_AICAFLOW_RESIDENT`), with the DSP presets and the bank and flow it
  takes from the archive, so the overlay calls the main executable's AICAflow
  and holds none of its own.
- The splash's sound has the DSP to itself, in place of the game's effect
  ([above](#the-effect)), which goes back in as the splash ends.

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
`cos`, `_in_coss`, `_in_exps` and `_in_pows`. The sequences take `powf`
too.

## Checked on a Dreamcast

- The self-test: `afx_init()` in 24 ms, a PCM16 stereo and an ADPCM mono
  stream with every frame played and no underrun, and the game running on.
- The game: the title screen and the attract demo play ADX's music and
  voices at 60 FPS with no underrun, and 96 to 100% of ADX's server passes
  run in Kamui's waits. The readout's sound page shows these figures.
- The splash, with dfchil/AICAflow#47's fanfare and close-up: after the
  edition's logo, the chip turns in out of the fog and comes close, the
  camera pulls back to the whole logo, which lands at 2 s and fades out at
  4 s, and the fanfare peaks at -3.1 dBFS on the HDMI capture, then rings out
  before the intro. Start wasn't pressed in that run.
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

  That takes AICAflow from dfchil/AICAflow#51 on, which keys a stream's
  channels on together. Before it, the right channel came 0.72 ms late, and
  the sum lost up to 3 dB above 500 Hz.

The PC check's stand-in moves DMA data at once and knows nothing of the G2
bus's FIFO, so only a console shows timing.
