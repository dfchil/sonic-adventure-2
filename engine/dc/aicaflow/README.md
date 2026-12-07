# AICAflow on Shinobi

The platform layer that runs [AICAflow](https://github.com/dfchil/AICAflow)'s
SH4 library over the SDK in this tree. Nothing in the game uses it yet:
`make dc` doesn't build it, and no image links it.

## Building

From the tree's root, with an AICAflow checkout that has `AFX_NO_FILE_IO` and
`aicaflow/stream.h`, and with SH4ZAM fetched (`make dc-check` fetches it):

```sh
make -f engine/dc/aicaflow/aicaflow.mk AICAFLOW=/path/to/AICAflow
make -f engine/dc/aicaflow/aicaflow.mk check AICAFLOW=/path/to/AICAflow
```

The first writes `build/aicaflow/libaicaflow.a` with the port's compiler
flags. The second runs the layer on the PC, against a stand-in for the SDK
(`test/`) over AICAflow's software sound chip, and runs AICAflow's console
checks through it.

## Using it

Link the archive ahead of the SDK's objects and libgcc, embed AICAflow's
`firmware/aicaflow.drv`, and then:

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

## Not checked

Nothing here has run on a Dreamcast. The stand-in moves DMA data at once and
knows nothing of the G2 bus's FIFO, so these wait for a console:

- the sound interrupt, masked in the handler and handled later by the poll
- DMA transfers chained from their end interrupt, while `syG2Read` and
  `syG2Write` suspend the channel
- how long uploads of the firmware and of banks mask interrupts
