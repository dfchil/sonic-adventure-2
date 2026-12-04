<div align="center">
  <a href="https://github.com/reshaped/sonic-adventure-2">
    <img src=".github/logo.png" alt="sonic-adventure-2" width="180">
  </a>
  <h1 align="center">sonic-adventure-2</h1>
  <p align="center">
    Complete matching decompilation of <em>Sonic Adventure 2</em> with enhanced ports
    <br />
    <a href="#contributing-and-guides"><strong>Explore the docs »</strong></a>
    <br />
    <br />
    100% Matching
    ·
    Universal 60 fps &amp; 16:9
    ·
    SH4ZAM
  </p>
  <p align="center">
    <a href="https://github.com/reshaped/sonic-adventure-2/releases"><img src="https://img.shields.io/github/v/release/reshaped/sonic-adventure-2?include_prereleases&amp;color=brightgreen" alt="Release"></a>
    <a href="TOOLCHAIN.md#accounting"><img src="https://img.shields.io/badge/matching-100%25-brightgreen" alt="100% Matching"></a>
    <a href="https://github.com/reshaped/sonic-adventure-2/actions/workflows/check.yml"><img src="https://img.shields.io/github/actions/workflow/status/reshaped/sonic-adventure-2/check.yml?label=CI" alt="CI"></a>
    <a href="#license"><img src="https://img.shields.io/badge/tools%20%26%20engine-MIT-blue" alt="Tools &amp; engine: MIT"></a>
    <a href="https://github.com/reshaped/sonic-adventure-2/stargazers"><img src="https://img.shields.io/github/stars/reshaped/sonic-adventure-2?style=flat" alt="Stars"></a>
    <br />
    <img src="https://img.shields.io/badge/C-89%20%7C%2017-informational" alt="C89 | C17">
    <img src="https://img.shields.io/badge/ISA-SH--4-informational" alt="ISA: SH-4">
    <img src="https://img.shields.io/badge/platform-Dreamcast-orange" alt="Platform: Dreamcast">
  </p>
</div>

A complete matching decompilation of *Sonic Adventure 2* for the Dreamcast (the original Japanese release, HDR-0165, version 1.008), together with a [GCC Dreamcast port](#gcc-port) built from the same sources with GCC 16.2 and SH4ZAM.

<!-- progress -->
**100% of the game's code builds from source, byte for byte.**

| | Binaries | Code bytes | C | Assembly |
|---|---:|---:|---:|---:|
| Main executable | 1 | 1,306,485 | 94.9% | 5.1% |
| Stages | 43 | 11,471,114 | 99.8% | 0.2% |
| Bosses | 8 | 2,254,272 | 99.8% | 0.2% |
| Chao | 8 | 910,120 | 99.9% | 0.1% |
| Other programs | 8 | 553,742 | 99.7% | 0.3% |
| **All** | **68** | **16,495,733** | **99.4%** | **0.6%** |

*[Accounting](TOOLCHAIN.md#accounting) explains the percentages.*

Most of the remaining assembly is handwritten, not compiled from C. Compiler analysis and original symbol names provide [evidence](TAGS.md#assembly) of handwritten origins for much of its instructions and data.
<!-- /progress -->

## Build

The matching build runs on x86-64 Linux with GNU make 4.3 or later, Python 3.8 or later, a C compiler, `sha256sum` and `timeout`. The first build downloads [wibo](https://github.com/decompals/wibo) and five releases of Hitachi's SHC, so it also needs `curl`, `tar` and `gzip`. Each download is verified against [`tools/SHA256SUMS`](tools/SHA256SUMS) before installation.

Bring your own disc: the Japanese release, HDR-0165, version 1.008. None of the disc's files are in this repository. Put `1ST_READ.BIN` and `SONIC2/` in `orig/`, named as on the disc, or put the disc's `.gdi` and its tracks there. For a `.gdi` elsewhere, set `GDI=/path/to/disc.gdi`. Then:

```sh
make          # rebuild every binary and check it against your disc
make check    # check the linked sources without the disc
```

`make` checks `1ST_READ.BIN` and each file it uses from `SONIC2/` against [`SHA256SUMS`](SHA256SUMS) before using them in the build. It compiles every binary's code, reads the data its sources declare from your disc, and checks each rebuilt binary against the original, PRS compression and all. Rebuilt binaries land under `build/` at their disc paths. Any byte difference fails the build.

`make check` doesn't require the disc. It uses placeholders for disc-derived data and checks each linked source it builds against its recorded hash. It doesn't rebuild complete binaries. `make help` lists goals and variables; [Checks](CONTRIBUTING.md#checks) lists what a change needs.

Run one `make` invocation at a time per checkout (`-j` within it is fine). SHC is a Windows program and sometimes hangs under wibo. If a tool times out after ten minutes, run `make` again to retry the failed step. To supply local SHC or wibo binaries instead of downloading them, see [Running SHC](TOOLCHAIN.md#running-shc).

## GCC port

The GCC port compiles the same sources for the Dreamcast with GCC 16.2 and SH4ZAM on x86-64 Linux or macOS. On macOS, install GNU make with `brew install make` and use `gmake dc-disc` for the build below (tested on Apple silicon with macOS 26.6, GNU make 4.4.1 and Python 3.12). The `test`, `lint` and `format` goals also work with `gmake`.

Use the Japanese `.gdi` and tracks as above, or set `DISC_FILES=/path/to/files` to a complete extraction including `IP.BIN`. The first build fetches SH4ZAM and builds the [cross-toolchain](PORTS.md#toolchain), requiring `c++` and, if `tar` can't unpack `.xz` directly, `xz`.

```sh
make dc-disc    # build the port's GDI in build/dc/disc/
```

The port adds a performance [readout](ENGINE.md#the-readout), a [16:9](ENGINE.md#169) view, and a [universal 60 fps](ENGINE.md#universal-60-fps) toggle that targets 60 fps in two-player games and half-rate cutscenes ([controls](ENGINE.md#features)). Knuckles' and Rouge's [radar](ENGINE.md#the-radar) tracks all three pieces at once, more cutscenes can be [skipped](ENGINE.md#skips) including stage openings, and a [crash screen](ENGINE.md#crash-screen) reports exceptions and hangs. The port also repairs specific shipped bugs, such as 16-bit score-record truncation and unchecked texture loads ([Switches](PORTS.md#switches)).

## How the build works

Under `config/`, each binary's `splits.txt` places source sections and its `symbols.txt` names addresses. Each C source builds with an [SHC release and flags](TOOLCHAIN.md#releases) chosen to reproduce its bytes. One source uses a [documented assembly patch](TOOLCHAIN.md#patched-sources). Shared sources compile once and link at each binary's original addresses.

Every byte of every rebuilt image must be accounted for by compiled source, explicitly declared disc data, stored bss or linker fill. **Any unaccounted-for byte fails the build.** Matching binaries establish identical output bytes, not the original source text or build settings.

## Layout

```text
src/       the main executable
modules/   stages, bosses, the Chao world and the other overlays
sdk/       the SDK libraries the binaries link
engine/    C added by the GCC port
config/    each binary's tables, compiler settings, and the GCC port's composition and link scripts
offsets/   offsets of generated data in each object and the targets of its pointers
layouts/   typed data layouts and shared pointer bindings
tools/     the build's tools: its own, vendored and downloaded
tests/     tests for the tools, and for game and engine code on the host and SH-4
```

## Contributing and guides

Contributions are welcome. The first `make lint` or `make format` installs clang-format and clang-tidy into a Python venv (needing `curl` and Python's `ensurepip`, shipped on Debian/Ubuntu as `python3-venv`).

- [CONTRIBUTING.md](CONTRIBUTING.md) — checks, style, and a walkthrough following one source from its placement table to the checked binary.
- [TOOLCHAIN.md](TOOLCHAIN.md) — matching build internals, SHC releases, disc data, and byte accounting.
- [TAGS.md](TAGS.md) — `@asm`, `@hack`, and `@bug` source annotations and their evidence rules.
- [PORTS.md](PORTS.md) — GCC toolchain, compiler flags, memory layout, and disc publication.
- [ENGINE.md](ENGINE.md) — runtime behavior, replacements, kernels, features, and diagnostics added by the GCC port.

Related projects: [prskit](https://github.com/reshaped/prskit), [gdi](https://github.com/reshaped/gdi) and [shckit](https://github.com/reshaped/shckit) are companion tools for PRS compression, disc extraction, and SHC assembly analysis and patching. The matching build follows [sonic-adventure](https://github.com/reshaped/sonic-adventure), the decompilation of the first game.

## Acknowledgements

- [Falco Girgis](https://github.com/gyrovorbis/sh4zam), creator of SH4ZAM, wrote and upstreamed hand-tuned SH-4 assembly for the Dreamcast port, tested and profiled on hardware, and supported this project every step of the way.
- [wibo](https://github.com/decompals/wibo), by decompals, runs Hitachi's Windows toolchain on Linux.
- The five SHC releases come from [decomp.me](https://decomp.me)'s [compiler archive](https://github.com/decompme/compilers).
- Stefanos Kornilios Mitsis Poiitidis wrote [`sh4_fpu_approx.h`](https://gist.github.com/skmp/4bd7b38149fc455978b5104201573236), the bit-exact model of the SH-4's `FIPR`, `FTRV`, `FSCA` and `FSRRA` instructions used by the engine tests ([local copy](tests/kernels/sh4_fpu_approx.h)).

## License

The Makefile, `dc.mk`, the make and link scripts in `config/` (`config/**/*.mk` and `config/**/*.ld*`) and the files committed to `.github/`, `engine/`, `tools/` and `tests/` are under the [MIT license](tools/LICENSE), except where a file carries its own notice. This project grants no license for the rest of the repository.

This project isn't affiliated with or endorsed by SEGA.
