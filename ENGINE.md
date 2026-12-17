# Engine

This document describes what the GCC Dreamcast port adds and changes relative to the shipped game: its replacements for shipped assembly, matrix kernels, checked loaders, play features, diagnostics, and tests. The matching build doesn't compile [`engine/dc/`](engine/dc). [Build model](PORTS.md#build-model) explains how the GCC build selects objects for each image.

## Replacements

If the matching build uses one of these four assembly files in an image, the port links the corresponding C file instead.

| Shipped assembly | Port C | Functions |
|---|---|---|
| `sdk/ninja/njDirectPointLoops.src` | [`direct_points.c`](engine/dc/direct_points.c) | `njDirectCalcPointLoop` and `njDirectCalcPointLoopD8` |
| `sdk/ninja/njLine3DKernels.src` | [`line.c`](engine/dc/line.c) | `njCalcPoint3DLine`, `njCalcLine3D` and `njCalcLine3DClip` |
| `sdk/runtime/__strcmp.src` | [`strcmp.c`](engine/dc/strcmp.c) | `_slow_strcmp1` and `_quick_strcmp1` |
| `sdk/ninja/njTexMemCopy.src` | [`texture_copy.c`](engine/dc/texture_copy.c) | `njTexMemCopy` and its 32-, 16- and 8-byte copies |

**Point and line drawers.** The shipped assembly calls a near clipper via `BSR`, which GCC can place beyond `BSR`'s roughly 4 KB reach; the shipped D8 loop also overwrites `R8` without saving it. Both C point loops skip strips of fewer than three records and use one `FTRV` per corner (`w` set to 1 or read from the D8 record). The line drawer uses SH4ZAM for `FTRV` and `FSRRA`. Because GCC may fuse other float operations into `FMAC` ([Floats](PORTS.md#floats)), float results are not bit-identical to the shipped assembly.

**String routines.** Both C routines compare bytes as signed `char` and read one byte at a time, so `_quick_strcmp1` stops at the null terminator rather than reading ahead by words.

**Texture copy.** The shipped `njTexMemCopy` falls through directly into a branch at the start of SHC's `njTexScalar.c`. The C replacement calls its selected 32-, 16- or 8-byte copy explicitly, and each copy returns without writing when given a size below its width.

## Kernels

The main executable adds two files of SH-4 matrix kernels: [`xmtrx.c`](engine/dc/xmtrx.c) for paired point transforms (with its C model) and [`turn.c`](engine/dc/turn.c) for SH4ZAM one-off vector rotations.

**Paired point transforms (`xmtrx.c`).** When `XMTRX` holds the current matrix, [`njCalcPoints`](sdk/ninja/njCalcPoints.c) calls `xmtrx.c` to transform points in pairs, pipelining two `FTRV`s and reading only the requested count. Like the shipped body, it loads each point before storing the previous result, preserving behavior when input and output overlap. With an explicit matrix, `njCalcPoints` transforms forward one point at a time, storing each result before loading the next.

**One-off rotations (`turn.c`).** Many call sites run an uninterrupted push-to-pop sequence ("window"): push the unit matrix, optionally translate, rotate, transform one vector or point, and pop, with no intervening statement, second read, or branch. `turn.c` replaces each supported window shape with SH4ZAM's `shz_vec3_rotate_*_u16`, leaving `XMTRX` and the matrix stack untouched. Because SH4ZAM rotates one axis at a time via `FMUL` and `FMAC` instead of forming a matrix and running `FTRV`, results are not bit-identical and vectors near float overflow (`10^38`) can overflow between axes where the matrix product does not.

To use a rotation kernel, include `"engine/dc/turn.h"` after the other includes, inside `#ifdef NONMATCHING`. At the call site, put the kernel call in the `NONMATCHING` branch and keep the full push-to-pop sequence in `#else`. Pass the move vector if there is one, the angles in `x, y, z` order, and pointers to the first floats of the input and output vectors. [`turn_to_world`](src/player/player.c) is an example; [`tools/windows.py`](tools/windows.py) lists supported shapes. Chunk nodes still use Ninja's fused `njRotateEx` ([SH4ZAM and the runtime](PORTS.md#sh4zam-and-the-runtime)).

## Checked loading

**Common loader rules.** A bounded load fails if the file won't fit its destination buffer. The loader waits for the full GD request to finish and copies retained data before reusing the scratch buffer. Before jumping into a decoded overlay, it writes back the data cache and invalidates the instruction cache.

**PRS.** [`prs_decompress_checked`](engine/dc/prs_checked.c) validates the whole stream before writing: the end marker must lie within the input, no back-reference may precede the output buffer, decoded bytes must fit, and output must not overlap input. Downloaded karts use this decoder.

[`loader_read_prs_buffer`](src/system/loader.c) reads a file into the end of its destination buffer and calls `prs_decompress_in_place`. `PRS_INVALID` fails the load; `PRS_OVERRUN` means the stream is valid but decoding in place would overwrite unread input. On either return, the decoder leaves the buffer as it found it; only on `PRS_OVERRUN` does the loader retry from a heap copy.

**Textures.** The [PVM loader](engine/dc/pvm.c) validates the directory, chunk bounds, texture count, formats, dimensions and palettes before handing an archive to Ninja. Some retail mipmaps end 4 or 10 bytes short of the surface Ninja copies; `texture_load_pvm_memory` zero-pads those chunks in a heap copy, and `texture_load_pvm_buffer` pads them in place when the load buffer has room.

Ninja loads into a temporary list, and the destination list receives its handles only after every texture succeeds. The loader tracks acquired handles by destination list address: [`njReleaseTexture`](sdk/ninja/njReleaseTexture.c) releases those recorded handles (not whatever the list currently holds) and clears the list, so the list's overlay must still be loaded at release time. Resetting texture memory drops all records without reading any list. A failed load releases any recorded handles and clears the destination list.

**Downloaded karts.** [`cart_chunk_streams_valid`](engine/dc/cart_chunk.c) validates vertex and polygon lists before [`CART.PRS` relocates the model's offsets](modules/cart/model_archive.c). It accepts only chunks drawable by `njCnkSimpleVlist` and `njCnkSimplePlist`, keeping every read inside the model and every strip vertex within the written vertex list.

**Archives and cameras.** A Chao area's callbacks expire when the next area replaces it; the model and motion archives stay live with the Chao parent and must fill their reserved extents. The [camera loader](src/system/loader.c) validates camera parts before copying them into the 64 KiB common bank and four 16 KiB player banks.

## Features

[`port.c`](engine/dc/port.c) handles the port's controls. At boot, the readout is off, and 16:9 and universal 60 fps default to off until a save loads; both toggles persist in previously unused bits of `save_data.status` (`0x10` and `0x20`). The treasure radar and extra cutscene skips are always on.

| Press, on the first pad | Does |
|---|---|
| Hold L and R, then up | Steps the [readout](#the-readout) |
| Hold L and R, then right | Turns [16:9](#169) on or off |
| Hold L and R, then down | Turns [universal 60 fps](#universal-60-fps) on or off |
| Start, in a story event or a stage's opening scene | Skips it, with the [exceptions below](#skips) |

A chord displays its effect on screen for two seconds and suppresses L, R and d-pad input from the game until all are released.

`OTHERPRINT.PRS` also inserts a SH4ZAM splash ([`sh4zam_splash.c`](engine/dc/sh4zam_splash.c), [`logos.c`](modules/otherprint/logos.c)) after the Sonic Team logo (fade in, 120-step hold, fade out; Start ends the fade-in or hold early). If allocating or loading the splash fails, the logo sequence continues without it.

### Universal 60 fps

A [simulation step](src/system/frame.h) advances play by one vertical blank's time. The game sets a frame interval in blanks (`frame_interval`) and a step count (`frame_step_count`). On a 60 Hz display, the shipped rates are:

| Where | Interval | Steps | Pictures per second |
|---|---:|---:|---:|
| Title, menus, kart menus, emblem and ending | 1 | 1 | 60 |
| One-player stage, boss, Chao world or story kart | 1 | 1 to 4 | 60, 30, 20 or 15 |
| Two-player stage or kart race | 2 | 2 to 4 | 30 or less |
| Event whose first sound cue asks for half rate | 2 | 2 | 30 |
| Other events | 1 | 1 | 60 |

`stage_run` chooses the step count from the previous frame's timings so a stage taking two blanks to draw can take two steps next frame and keep its speed.

**When a frame splits.** With universal 60 fps on, [`pace.c`](engine/dc/pace.c) can split a two-blank, two-step frame into two pictures—drawing and flipping after step 1 as well as after step 2—while fades and saved play time still advance at the shipped rate. Stage frames split only during `STAGE_PLAY` outside demos. Splitting starts after three consecutive held frames with enough CPU and PVR headroom for two pictures. If three split frames run late within a 30-frame window, the port goes back to one picture. The wait before a retry grows exponentially, up to 480 frames. With the toggle on, the readout shows `HELD` when a held frame draws once.

**What the extra draw suppresses.** After the first picture, the port restores state the following steps read: Ninja's view and matrix stack, `rand()` state, player records and held-object positions, and the half-rate event culling center. It freezes the game's frame timer across the middle blank so the extra picture doesn't make `stage_run` raise the step count. During the first picture, draws also skip known side effects: writing visibility/target state back to actors, allocating/freeing or mutating live draw batches (lines and points draw immediately without modifying batches), and advancing per-frame trails, HUD counters, or event sprite slots.

**What still changes.** The second step samples pads one blank later. A draw-side counter the port doesn't suppress can advance once per picture, or once per camera per picture in split screen. The fog task, which runs inside Ninja's end-of-render callback, runs twice per split frame.

### 16:9

The Dreamcast still outputs 640 by 480 pixels; [`wide.c`](engine/dc/wide.c) renders a view one-third wider (`_nj_scr_aspect_x_` from `1` to `3/4`, height unchanged) so a 16:9 display stretches it back to shape. Positions the game projects for itself remain in 4:3 screen coordinates.

During play, objects in the wider view count as on screen, and land and sphere culling follow the wider width. Demos keep the 4:3 window (with black side bands) when playing or recording: changing which objects are on screen can change `rand()` calls and desynchronize a replay.

2D draws squeeze horizontally around their view center (each player has a separate center in split screen), one-player counters stay anchored to the left edge, fades cover the full screen, movies play between black bands, and full-screen textured pictures stay centered over the scene. Debug text and the readout stretch with the display.

### The radar

The [treasure radar](src/player/knuckles.c) tracks all three remaining pieces at once instead of one at a time, giving each piece its own distance gauge (per screen in two-player hunts).

The nearest piece sets the beep rate: every 64 steps within 500, 32 within 300, and 16 within 100. The hunter speaks once for each piece within 100, and collecting a piece resets voice cues. Hints still follow the shipped piece order, and time and hints still determine the bonus.

### Skips

Start skips movies and most story events, even on first viewing. The hero story's finale and the three staff-roll events can't be skipped. In a skippable event, Start works even during the opening typed line.

[Fifteen story stages](src/system/sequence.c), including boss fights, open with a mini event. Start advances the scene and camera to the step before their last, plays the last passed music cue, closes the text window, stops voices, and lets the game run the final step to place the players and begin play.

## Diagnostics

### Display timing

The readout counts the last picture of a frame before [`frame_wait`](src/system/frame.c) requests it. A split can submit two pictures and still leave the old one on screen. Use `make dc-pictures` to record which ones reach the display. The normal disc omits the recorder.

1. Run `python3 tools/pictures.py --locate build/dc/images/1st_read.elf` on the build you booted. It prints a debugger command to dump the 2,076 bytes of `port_pictures`. Use the CPU's cached view.
2. Dump the range between interrupts at two checkpoints on the same run. Run `python3 tools/pictures.py --since start.bin end.bin`. A request from before the interval can reach the display inside it.
3. Run `python3 tools/pictures.py end.bin` for the longest hold run since boot and the last 32 foreground and 64 interrupt events. If a writer stopped mid-update, let it finish and dump again.

To stop recording automatically, write **1** to the first 32-bit word for a late frame, **2** for a hold with a busy tile accelerator or renderer, or **3** for either. Between interrupts, write **4** to freeze until the next boot. Leave recording on between checkpoints.

Follow a picture by its request number. A slot can hold several pictures in one trace.

| Event | Meaning |
|---|---|
| `step`, `result` | [The presenter](engine/dc/pace.c) counts presentation steps, then records a split or the first reason it kept the frame together. A split can finish late. |
| `request`, `flip` | Kamui assigns a number at `kmRender`. A flip ends the first or last picture of a frame. |
| `lists`, `start`, `finish` | The last list arrives, rendering starts and the picture that was rendering at interrupt entry finishes. |
| `blank`, `hold`, `select` | After field and countdown skips, each check either holds the old picture or selects a slot. Count only selections with a fresh render end. The report separates overflows and recoveries. |

The [interrupt test](tests/port/pictures.c) delivers a blank and render end together. Kamui checks the slot first. Even on the eleventh check, the port waits for the pending end and selects the picture on the next blank. A stalled render still times out.

Age counts ticks from request to selection, about 13,034 per blank at 60 Hz. Keep events within half a timer period of each other. Equal timestamps across histories leave their order unknown. Compare completed selections per blank on the same route with one camera and two. Repeat with the recorder and task page off to check their cost.

### The readout

The readout chord cycles through four states: pictures per second (top right), the times page, the tasks page, and off; AICAflow builds add a sound page before off ([`readout.c`](engine/dc/readout.c)). The rate averages pictures over at least the last half second (a split frame counts as two pictures; 50 Hz PAL reads 50 at one picture per blank, non-PAL reads 60). A frame running at least a second late restarts the window; shorter stalls count against the rate. The readout stays off during movies and doesn't count their pictures.

The times page displays active modes, frame time (color-coded by peak against available budget), steps per frame, draw time, render time, and frames that exhausted their blanks before `frame_wait`.

The tasks page times [tasks](src/system/task.c) with Shinobi's free-running timer. For the half-second sample it lists the four costliest draws and three costliest steps, with task names (or function addresses for unnamed tasks) and mean milliseconds per frame. Tasks sharing a name string share a line; both cameras in split screen and both pictures of a split frame add their draws. Each table holds 64 entries and rolls overflow into `OTHER`. Timing every task adds per-call overhead that can prevent frames from splitting while the page is visible. Level 6 tasks (such as fog) step inside Ninja's end-of-render callback, so their time can be billed to whichever task they interrupted.

The sound page of AICAflow builds ([AICAflow](engine/dc/aicaflow/README.md)) shows, since boot, the streams' underruns, skips and refused calls (`UND`, `SKP`, `REF`), and AICAflow's start-up time with its bank uploads and failures (`AFX`, `BANKS`, `FAIL`).

## Crash screen

[`crash.c`](engine/dc/crash.c) draws straight into the displayed frame buffer without Kamui, Ninja, or the game's drawing code. **Stop reports** halt the game; **hang watch reports** draw over the current picture without halting the game.

The reporter uses fixed storage and a private stack. It draws only if the report fits in VRAM at the 640-pixel scanout layout. If the reporter itself faults and a second exception reaches it, it adds `REPORT FAULTED` and the second exception's code and PC below what remains of the first report.

### Stops

Exceptions dispatched through the installed general-exception and TLB-miss vectors halt the game with a report: address errors, TLB misses and protection faults, FPU exceptions, FPU-disabled faults, `TRAPA`, illegal instructions, and user breaks. (Exceptions that bypass those vectors—such as a TLB multiple-hit or a fault taken with `SR.BL` set—reset the console.) `port_stop` uses the same screen when the game cannot continue, such as a missing required file or an unrecoverable GD read.

An [exception report](engine/dc/crash_report.h) shows the exception or interrupt code, its cause name, `PC`, `PR`, `SR`, `SP`, and `R0`–`R14` (`port_stop` omits `PR` and `R0`–`R14`). Address and TLB faults show the fault address, `TRAPA` shows the trap number, and FPU exceptions show `FPSCR`. An IRL interrupt code gives level `15 − (code − 0x200) / 0x20` (Dreamcast levels 6, 4 and 2 are `0x320`, `0x360` and `0x3a0`). The screen also prints the game mode, stage, stage-slot name (`?` if unrecognized), and up to 24 **possible** return addresses scanned from the first 512 stack words in main RAM (stale return addresses can remain on the stack).

**Installation and interrupt ownership.** `crash_install` writes a five-word vector over Shinobi's general-exception and TLB-miss stubs. The exception entry switches to a private stack without using the interrupted stack. Interrupts still enter Shinobi's stub; if a stack access there faults with `SR.BL` set, the console resets. `crash_install` claims NMI and only those interrupt slots still holding Shinobi's `syIntBrkRteRte`, leaving Kamui (level 6), the chains (level 4), and game-installed timer/serial handlers untouched; a pending level-triggered source left at `syIntBrkRteRte` would otherwise re-trigger indefinitely. The resident executable and `MCWARN.PRS` each install their own handlers, so the memory-card warning can report faults even under a retail resident. On exit, each restores the handlers it replaced.

### Hangs

Two independent watches in [`crash_watch.c`](engine/dc/crash_watch.c) detect stalled output without halting the game:

| Watch | Trigger | Delay | Reported PC & callers | What it does not prove |
|---|---|---|---|---|
| **Vblank scanout watch** | Consecutive vblank callbacks with unchanged `FB_R_SOF1` | 1,800 callbacks (30 s at 60 Hz, 36 s at 50 Hz); redraws every 30 | Outermost Shinobi interrupt frame (or pending fiber-switch PC/SR). `CODE UNDER A HANDLER WHOSE PC IS NOT KNOWN` means vblank preempted another handler; `PC SR AND SP NOT KNOWN` means no separate interrupt stack | Cannot see hangs that block the vblank chain; an unchanged scanout address alone does not prove the CPU is wedged |
| **Timer 1 stall watch** | Priority-15 TMU1 1 Hz tick sees no vblank callback | 10 seconds (`HANG … SECONDS WITH NO VBLANK`); redraws every tick | Interrupted code's own PC, SR, registers, and stack frame (covers game code and level 4/6 handlers running below mask 15) | Cannot run under interrupt mask 15 or `SR.BL` |

### What no watch sees

- **Code looping at interrupt mask 15 or with `SR.BL` set** (for example while `set_imask(IMASK_ALL)` is in effect or inside a handler that keeps Shinobi's entry mask 15, such as Kamui outside the vblank chain). Neither watch can interrupt the loop; only NMI (with `SR.BL` clear) or a reset can break out.
- **The sound CPU.** Neither watch monitors the AICA program. A sound already looping can continue when the SH-4 stalls, so looping audio does not rule out an SH-4 hang.
- **A soft lock**, where the game keeps flipping frames normally while waiting on an event or load that never completes.

## Tests

The automated engine tests fall into three groups (see [Checks](CONTRIBUTING.md#checks) for commands):

- **Guarded source patterns:** [`test_windows.py`](tests/test_windows.py) verifies guarded `turn.c` calls against their matching push-to-pop windows.
- **SH-4 instruction model:** [`test_kernels.py`](tests/test_kernels.py) compares windows with listings and compiled kernels with C models; [`test_zam.py`](tests/test_zam.py) runs Ninja helpers, `memset` (including `MOVCA.L` cache lines) and `memcpy` in the SH-4 model, verifying `XMTRX`, callee-saved registers, and stores; [`test_divide.py`](tests/test_divide.py) tests the [division wrappers](PORTS.md#shcs-c-under-gcc) beside SHC and libgcc helpers; [`test_adx_decode.py`](tests/test_adx_decode.py), given `AICAFLOW`, runs AICAflow's ADX decoding in assembly beside GCC's code of the C it replaces, for the same samples and predictor state; [`test_crash.py`](tests/test_crash.py) runs crash vectors and entries in the SH-4 model and tests both hang watches.
- **Host C harnesses:** [`test_loader.py`](tests/test_loader.py), [`test_system.py`](tests/test_system.py), [`test_cart.py`](tests/test_cart.py), [`test_port.py`](tests/test_port.py), [`test_hunt_radar.py`](tests/test_hunt_radar.py), [`test_event_typing.py`](tests/test_event_typing.py), and [`test_sh4zam_splash.py`](tests/test_sh4zam_splash.py) test checked loaders, toggles, save bits, split frames, readout, 16:9, radar, skips, and the splash.

The SH-4 model tests compare floating-point results within stated tolerances, not bit for bit against the retail game. Timing and display behavior still need to be checked on a Dreamcast.
