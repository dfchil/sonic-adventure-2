# Ports

The GCC build compiles the game for the Dreamcast separately from the [matching build](TOOLCHAIN.md). [README.md](README.md#gcc-port) gives commands and disc inputs; [ENGINE.md](ENGINE.md) describes the code and runtime features the port adds.

## Build model

GCC compiles the same [disc-supplied initializers](TOOLCHAIN.md#data-initializers) as SHC. For stage data outside those sources, [`tools/content.py`](tools/content.py) builds relocatable data from the stage's [`data.txt`](#data-tables).

| Goal | Product |
|---|---|
| `make dc-check` | Builds with stub initializers instead of disc data and produces no executable. Writes a census of unresolved names per image and a receipt in `build/dc/check.txt`. |
| `make dc` | Builds objects under `build/dc/` with disc data and writes censuses in `build/dc/census/`. |
| `make dc-images` | Links all 68 programs at their load addresses as SH-4 ELFs in `build/dc/images/`. |
| `make dc-files` | Packs each ELF into its program file at the disc path under `build/dc/` and writes `build/dc/manifest.txt`. |
| `make dc-disc` | Replaces the program files and writes the GDI and its receipt in `build/dc/disc/`. |

The image, file and disc goals build their prerequisites, but two checks run only under `make dc`: the full-data [address check](#addresses) and the [Chao archive check](#image-layout) (which runs only when the archives are present in `orig/`, `DISC_FILES` or the `.gdi`).

GCC uses the include directories from each source's route in [`config/compilers.mk`](config/compilers.mk). [`config/dreamcast.mk`](config/dreamcast.mk) selects the `engine/dc/` sources that replace shipped objects (`DC_REPLACED`) or join an image (`DC_ADDED`). Incremental rebuilds key on command text rather than makefile timestamps: each object's `.cmd` file records its flags and recipe text, and link rules depend on comment-stripped makefile text, so changing a flag in [`config/gcc.mk`](config/gcc.mk) rebuilds only the affected objects.

## Switches

Both SHC and GCC define `DREAMCAST` for SH-4 instructions and console-specific C; only the GCC port defines `NONMATCHING`. In shared sources, put port-specific changes under `#ifdef NONMATCHING` with the matching code in `#else`, keeping the guard tight around the differing declarations or statements.

Inline assembly bodies sit under `#ifdef DREAMCAST`. When the port supplies C instead, the inline body stays on the matching side.

A port branch can also repair a [shipped bug](TAGS.md#bugs): for example, the shipped game compares a new score against a stage's second and third records using only the low 16 bits, letting a record of 65,536 or more lose to a lower score, whereas the port compares full 32-bit scores.

## Toolchain

With the default `SH_ELF=tools/sh-elf`, make downloads stock GCC 16.2.0, binutils 2.47, GMP, MPFR and MPC, verifies them against [`tools/SHA256SUMS`](tools/SHA256SUMS), and builds an unpatched little-endian, single-precision SH-4 compiler and libgcc with LTO and GCC's linker plugin.

`tools/sh-elf/request.txt` records the sources, hashes, host and configure flags; if a built toolchain's receipt is missing or disagrees with the current request, make refuses it rather than silently reusing it—remove the directory to rebuild. Set `SH_ELF` to use an external toolchain with one GCC version and LTO support. The port is tested only with the default GCC 16.2.0 toolchain, so build playtest discs with the default `SH_ELF`.

## Flags and warnings

[`config/gcc.mk`](config/gcc.mk) builds most C at `-Os` to fit the retail memory map. `GCC_HOT` selects `-O2` for hot per-frame loops (vertices, polygons, particles, objects, collisions and their math); `-O3` previously grew `1ST_READ.BIN` past the sectors the retail disc allocates it. Only sources in `GCC_NOOPT` (`sdk/backup/rfiber.c`, which keeps non-volatile locals across `setjmp`/`longjmp`) compile at `-O0`.

GCC compiles the port's C as GNU C17 with `NDEBUG` defined and ignores SHC's `#pragma inline` and `#pragma section` (so modem constructor and destructor tables stay in `.data`). Warnings from GNU as or GCC fail the build, including LTO-time diagnostics. Where inlining makes GCC warn about a local that every reachable game path sets, the non-matching branch initializes the local first.

## SHC's C under GCC

With `-fno-strict-aliasing`, GCC treats accesses through different types as possible aliases; `-fno-delete-null-pointer-checks` keeps null checks even after a pointer has been dereferenced; `-fwrapv` makes signed addition, subtraction and multiplication wrap.

With `-m4-single-only`, `double` is 4 bytes (matching SHC's `-fpu=single`); the five `runtime64` members use `long double` for 8-byte floats. `-fpack-struct=4` preserves SHC's member alignment except where `NJS_MATRIX` requires 8-byte alignment for paired `FMOV`s: structures containing one use `#pragma pack(8)` and open with `HELD_ON_8` so GCC warns if another structure misaligns them.

[`machine.h`](sdk/include/machine.h) provides SHC's intrinsics as SH-4 instructions; assembly touching `XMTRX` is `volatile` because the back FPU bank lies outside GCC's model.

**Integer division.** For non-constant 32-bit integer divisions, GCC emits calls to libgcc's `__sdivsi3_i4i` or `__udivsi3_i4i` and computes remainders as `x - x / y * y`. On a zero divisor, libgcc's routines perform a misaligned table load and trigger an SH-4 address error (whereas SHC's helpers return zero). Each image links with `ld --wrap` (`GCC_WRAPPED` in [`config/gcc.mk`](config/gcc.mk)), routing emitted calls through 40-byte wrappers in [`divide.s`](engine/dc/divide.s) that preserve GCC's register contract (clobbering only `R0`, `R1` and `T`), returning zero for a zero divisor and jumping to libgcc otherwise. Emitted helper calls therefore yield `0` for `x / 0` and `x` for `x % 0`, but integer division or remainder by zero remains undefined behavior in C—GCC may fold or eliminate an expression before any call is emitted. Guard both `/` and `%` in C whenever a zero divisor can occur and its result matters.

## Floats

Every game C object and the LTO link compile with `-ffast-math -ffp-contract=fast -mno-ieee` ([`config/gcc.mk`](config/gcc.mk)), matching SH4ZAM's archive. GCC assumes finite floats, drops signed-zero guarantees, allows reciprocal and associative transforms, folds constants in round-to-nearest (`-fno-rounding-math`), omits `errno` updates on `sqrtf`, and may fuse products into sums across statements via `FMAC`. Because of these flags, SH4ZAM's approximations and hand-scheduled assembly, float results can differ from the retail build in both gameplay and rendering; [`pad.c`](src/system/pad.c) replays recorded step inputs, so demo replays can drift from retail.

Under `-ffast-math -mno-ieee`, stock GCC compiles relational float inequalities and negated comparisons such as `!(a > b)` to a single `FCMP/GT` without calling libgcc's `__unordsf2` (equality uses `FCMP/EQ`), so a NaN takes the equal-operands branch just as it did on retail. Inherited sites (`vector_angle`, `point_near`, `land_clip_step`) still rely on that hardware lowering, while the port also guards zero divisors and zero vectors on the non-matching side where a NaN should not be produced in the first place.

Where a difference of products must round each product separately, the producer lives in `GCC_UNFUSED` and compiles with `-fno-fast-math -ffp-contract=off` outside LTO—currently [`polygon_normal`](engine/dc/unfused.c), keeping `z == 0` exact on faces aligned with the Z axis. Dividing via `FSRRA` discards the divisor's sign, so the divisor must be positive. Any test for NaN, infinity or a sign bit that must hold under `-ffast-math` inspects the float's integer bits, as in [`float_bits.h`](sdk/include/float_bits.h), [`math.h`](sdk/include/math.h)'s `isinf`, [`njInvertMatrix.c`](sdk/ninja/njInvertMatrix.c) and [`atan2.c`](sdk/runtime/atan2.c).

### What keeps the console's bits

For literal normal binary32 fields in disc-derived initializers, the generator emits the shortest decimal that rounds to the retail value without a tie ([Bodies, pointers and texts](TOOLCHAIN.md#bodies-pointers-and-texts)), which GCC parses back to the same float; pointer fields relocate to GCC-linked addresses. Every SHC route except `runtime64` uses `-round=nearest`, matching GCC's default constant folding (`-fno-rounding-math` allows GCC to assume round-to-nearest for expressions in code too); `runtime64`'s `0.301L` has the same binary64 bits either way.

### The entry mode

The retail bootstrap starts the game with `FPSCR = 0x00040000` (single precision, round-to-nearest-even, denormals flushed to zero, 32-bit transfers, bank 0). GCC constant folding, including across `static const` values, does not flush denormals.

## Inline assembly

### Translated SHC assembly

[`tools/split.py`](tools/split.py) separates SHC inline assembly bodies from C (omitting bodies hidden by a port guard), `build/shckit` translates them for GNU as, and the split C includes the translation via file-scope `asm`. File-scope `#pragma asm` blocks and standalone `.src` files go through `shckit` to GNU as the same way.

Because SHC expands inline bodies in their callers while GCC calls them as separate functions, their registers, stack use and returns must match GCC's ABI. `tools/tags.py --abi` checks them before translation; exceptions require a `CONTRACTS` entry in [`config/gcc.mk`](config/gcc.mk) explaining how GCC callers meet the contract (or that none exist). For example, the shipped `enter_p2` returns to its caller through the uncached P2 alias—something a separate function cannot do—so the port calls the cache walks directly at their P2 addresses.

### Extended assembly

Port-written GNU `asm` statements must disclose exactly what they read, write and clobber so GCC can schedule around them. [`tools/asms.py`](tools/asms.py) audits every statement the port adds, with exceptions documented in [`config/asms.txt`](config/asms.txt) (unused rows fail lint):

- **`volatile`:** Statements with outputs must be `volatile` when touching hidden state (`XMTRX`, `FPSCR`/FPU mode, system registers, cache/store-queue ops, `TAS.B`, or calls) and non-`volatile` otherwise. `MOVCA.L` and branchless paired `FSCHG`s allow either; `PREF` requires `volatile` (at a store-queue address it flushes the queue, and GCC can drop a dead non-`volatile` statement even with `"memory"`). Outputless `asm` and `asm goto` are implicitly `volatile`.
- **Registers and operands:** Every named register must be an operand or clobber; clobbers must be written before any read. Templates may not write untied inputs, read `=` outputs before writing them, leave `=` outputs unwritten before a branch, or write a non-`&` output before finishing input/memory reads. Implicit instruction effects are tracked (`MUL.L`/`MULS.W`/`MULU.W` write `MACL`; `DMULS.L`/`DMULU.L` write `MACH` and `MACL`; compares/tests write `T`; calls clobber `PR`, `T`, `R0`–`R7`, `FR0`–`FR11`, `FPUL`, `MACH` and `MACL` unless an exception row justifies a narrower callee contract). `FSCHG` must pair on straight-line paths; `LDS` to `FPSCR` needs an exception row; an unpaired `FRCHG` flips the FPU banks and must account for all 16 front registers.
- **Memory:** Use `"memory"` for memory no operand can name (callees, traps, `TAS.B`, `LDC` to `SR`, `SLEEP`, store-queue `PREF`, cache lines, or computed/GBR addresses). Otherwise name memory operands directly (pure memory constraints, not `rm`), as [`xmtrx.c`](engine/dc/xmtrx.c) does for point arrays. An empty `asm` with `"memory"` is allowed as a compiler memory barrier.
- **Structure and notes:** Macro-supplied template/constraint parts and unresolved `#if` directives inside an `asm` fail the check (no row overrides an unresolved conditional inside a statement). Clobbering more than 8 float registers or using more than 4 moves per non-move instruction around `FIPR` emits a note rather than an error.

## SH4ZAM and the runtime

The port pins [SH4ZAM at `1707a39`](https://github.com/gyrovorbis/sh4zam/tree/1707a39701429066c6eb5787d2dbe6670be27cb6) (v0.11.0 plus YZX Euler rotations, `shz_fipr()`, `shz_vec3_dot3` stale-`FR3` fix, and scalar/complex FMA optimizations). Make stages files under `tools/sh4zam/` from `SH4ZAM=dir` when hashes match or downloads them otherwise, preserving timestamps on unchanged files so repinning only rebuilds affected objects. GCC and GNU as compile the SH-4 backend unchanged, outside LTO, into `build/dc/sh4zam/libsh4zam.a`.

Prefer SH4ZAM routines over custom inline assembly unless a hardware benchmark justifies an exception, and retain a precise routine only where a call site provably requires it.

**Integration contracts:**

- **Ninja helpers and `XMTRX`:** [`ninja_zam.h`](sdk/include/ninja_zam.h) provides inline SH4ZAM helpers for Ninja's matrix stack, transforms, vectors and trigonometry (each backed by a callable definition for assembly and function pointers). Memory-matrix routines save and restore `XMTRX` around work in the back bank (`shz_mat4x4_inverse` operates in memory and leaves `XMTRX` untouched). Fused turns (`njRotateEx`, `njRotateXYZ`, `njRotateZXY`), `njRotate`, `njQuaternionEx`, `njMultiMatrix(NULL, ...)`, and `matrix_multiply_before` build the result in the front bank and execute `FRCHG` to swap it into `XMTRX`, clobbering all 16 front registers so GCC saves any live callee-saved `FR12`–`FR15` across the swap (GCC never reads `FPSCR.FR`). `njRotate` and `njQuaternionEx` expect unit inputs; `njInvertMatrix` still fills with `3.4e38` and returns `FALSE` on singular matrices; `njDetMatrix` keeps its shipped assembly. For multi-call matrix sequences replaced as a group, see [Kernels](ENGINE.md#kernels).
- **Matrix stack alignment:** Matrix pushes claim each 64-byte slot's two cache lines with `MOVCA.L`, so [`matrix_stack`](src/main.c) must be 32-byte aligned and each slot must own both cache lines.
- **Memory routines:** In system RAM, [`memcpy`](sdk/runtime/memcpy.c) dispatches non-overlapping, 4-byte-source-aligned copies of at least 32 bytes to `shz_memcpy` (which uses `MOVCA.L`); other copies and hardware-memory transfers fall back to `memmove`. [`memset`](sdk/runtime/memset.c) uses `shz_memset8` for blocks of at least 12 bytes in system RAM.

## Link-time optimization

Each C object carries LTO bytecode beside machine code (`-flto -ffat-lto-objects`), except `GCC_DATA` and `GCC_UNFUSED` objects ([Floats](#floats)). At link time GCC compiles each image's bytecode together with needed members of `libsh4zam.a`, the [division wrappers](#shcs-c-under-gcc) and `libgcc.a`. For the census it produces one relocatable object (`-r -flinker-output=nolto-rel`).

With the default `DC_LTO_JOBS=jobserver`, links share make's job slots (`make -j2 dc-images` runs at most two workers across all links); a numeric count sets workers per link (`make -j1 DC_LTO_JOBS=2 dc-images`).

Disc data must stay in disc order. `GCC_DATA` compiles shared data sources from [`config/data_sources.txt`](config/data_sources.txt) and per-image `data_sources.txt` outside LTO with `-fno-toplevel-reorder` (retaining unreferenced statics). Because GCC places each datum at its first file-scope definition, forward pointer references need tentative definitions in disc order; `.data` and `.rodata` then preserve source neighbors and the linker places each section whole.

### Keeps

In code-defining sources, GCC may drop unused data or fold them into instructions. Add a non-matching `__attribute__((used))` to keep storage—or use [`KEPT`](src/system/port.h) for tables indexed via computed offsets (such as `groups` in [`main_menu.c`](modules/advertise/main_menu.c)). Place section attributes in a guard above the declaration or via a macro such as [`HEAD_SECTION`](src/system/loader.h). Declarations compiled only by GCC take attributes directly.

## The census

[`tools/census.py`](tools/census.py) lists symbols left undefined after LTO and image-specific layout, omitting names defined by the main executable's objects or [`config/1st_read/symbols.txt`](config/1st_read/symbols.txt) (and, for disc-content stages, public symbols supplied by `data.txt`). `make dc-check` requires each image's census to match its rows in [`config/imports.txt`](config/imports.txt) exactly; new rows need an explanation.

At final link, `make dc-images` binds each image's imported symbols to linked addresses: the main executable's census must be empty, overlays bind against the linked main executable, and Chao areas also bind against the Chao parent and its two archives.

## Image layout

- **Main executable (`0x8c010000`):** Initialized data and BSS must fit below the decompression workspace. Its [startup records](config/1st_read/startup.ld) give the initialized program and SDK data (running in place), two cache-aligned BSS ranges to clear, and constructor/destructor tables. [Sofdec's linker script](config/1st_read/sofdec.ld.S) keeps decoder instruction groups contiguous, recording exact bounds excluding inter-group alignment and reserving 1,582 bytes of work space in Group 01.
- **Overlays and terrain:** Campaign stages, bosses, gardens and Race Entrance build land models past the overlay end; [terrain.ld](config/terrain.ld) places the loader header first and `end` after the last section (the land compiler aligns its cursor to 32 bytes). [Kindergarten](config/chaostgkinder/bss.ld) keeps separate BSS ranges for the game and network SDK.
- **Chao parent and areas:** `CHAO` loads at `0x8c500000` and stays resident while loading one of seven areas at `0x8c9c0000`. The [area link](config/chao/areas.mk) type-checks across area and parent with LTO before binding parent addresses (data crossing `GCC_DATA` keep their types via shared headers). Before loading `CHAO`, the loader reads `Chao_model.PRS` to `0x8c698700` and `Chao_motion.PRS` to `0x8c8ba800` via RAM's P1 alias while internal pointers use P0; writable `NOLOAD` sections reserve the decoded P0 extents without enlarging the file, preserving model roots, costume table and motion-header offsets. `make dc` validates the archives whenever they are present and notes if skipped.
- **Relocated pointers and polygon alignment:** Pointers in disc-derived C initializers relocate with their targets (kart course pointers into polygon lists keep intra-model offsets; Chao Race's prize table binds to toys in `CHAO`). Because `njCnkSetMaterial` reads polygon colors with 32-bit loads while GCC can 2-byte-align `Sint16` arrays, [`polygon_lists.py`](tools/polygon_lists.py) forces 4-byte alignment on `plist` targets and [`chunk_colors.py`](tools/chunk_colors.py) verifies color alignment after linking before packing.

### Data tables

Five stages (`STG19`, `STG21`, `STG23`, `STG25` and `STG26`) hold data defined by no C source; each has a `data.txt` declaring its `disc` rows in three forms:

```text
ADDRESS NAME KIND [ARGUMENT...]
ADDRESS layout NAME
import IMAGE NAME
```

From `config/stg19/data.txt`:

```text
0x8c52d880  .draw_20_model  chunk_model  .draw_20_vertices .draw_20_polygons
0x8c52d898  .draw_20  chunk_object  .draw_20_model - -
```

- Addressed rows run in address order, start on their kind's alignment, and lie inside one `disc` row of `C`, `D` or `DATA`.
- Declarations cover each `disc` row they start in with only alignment gaps between them (except filename/text banks lying in their compiling source's `C` row).
- Names starting with `.` are table-private; public names must match `symbols.txt` at that address and are exported to the GCC link.
- `ADDRESS layout NAME` instantiates `layouts/NAME.txt` (unaddressed `NAME KIND [ARGUMENT...]` rows) across its `disc` row with fresh copies of private names.
- `import IMAGE NAME` imports a public datum from `1st_read` (or `chao` for a Chao area) at the matching `symbols.txt` address.

Array kinds take counts; record kinds take pointer targets in field order (`-` for null); see [`tools/content.py`](tools/content.py) and [`tools/kinds.py`](tools/kinds.py). Support every row or layout with original bytes and the code that reads them. `make dc-check` validates complete tables and import providers without the disc; with originals in `orig/`, `make test` checks pointer targets and zero padding against retail bytes.

## Addresses

[`config/addresses.txt`](config/addresses.txt) classifies numeric literals in RAM's `0x0c`, `0x8c` and `0xac` views as `anchor` (fixed address such as `WORK_AREA`), `placed` (becomes a symbol such as `end`), or `data` (a plain integer, not a pointer).

[`tools/addresses.py`](tools/addresses.py) checks both sides of source guards, cross-image symbol addresses, and generated initializers (`make dc-check` checks stub initializers; `make dc` checks full initializers and bytes copied unchanged by `content.py`). Known numeric formats such as chunk polygons need no row.

## SH-4 memory ownership

[`tools/dc_memory.py`](tools/dc_memory.py) collects workspace addresses from the game and SDK, groups owners by modeled loader state, and fails `make dc-images` on any overlap within a state, writing each image's map to `build/dc/memory/IMAGE.txt`.

Bytes can change owners across states: boot releases `CONFIG_WORK` at `0x8c900000` after reading language and sound settings, allowing the garden to reuse that RAM for the Chao motion archive.

The land builders compare both RAM views in P1 and return the next address in the caller's view. Stages, bosses, the Chao Race and the lobby stop before a model would reach `DEMO_AREA`. The Neutral and Hero Gardens, race entrance and kindergarten can use that space up to `MESSAGE_AREA`. Their maps show the buffer from the first 32-byte boundary after the overlay through the byte before the messages.

### Drivers' buffers

Disc read buffers reserve whole 2,048-byte sectors, and asynchronous GD reads require 32-byte-aligned destinations. [`tools/dc_loads.py`](tools/dc_loads.py) validates `config/loads.txt` bounds (`make test` checks the tree; `make dc-disc` checks the rebuilt disc's files and refuses publication if any file outgrows its room). To check an extraction without building a disc, run `make build/prskit` and `python3 tools/dc_loads.py DIRECTORY`. [Checked loading](ENGINE.md#checked-loading) covers runtime buffer reuse and overlay hand-off.

## Program files and the disc

[`tools/dc_publish.py`](tools/dc_publish.py) packs each ELF's loaded segments at their SH-4 addresses. The main executable ends after initialized data (startup clears its BSS), while overlays include BSS as zeros inside their PRS streams. Each PRS must fit `WORK_AREA` in whole sectors and decode back to the packed image.

`build/dc/manifest.txt` records every program's disc path and the SHA-256 hashes of its ELF, decoded image and program file; the disc builder verifies these before replacing programs.

Set [`REGION`](TOOLCHAIN.md#regions) to match the source disc. Both disc builders check its bootstrap against the selected inventory.

- **From a retail GDI:** [`tools/disc.py`](tools/disc.py) preserves the boot program's original last sector so it finishes at the same LBA, keeps overlays at their original first sectors whenever they fit, and copies untouched tracks verbatim.
- **From a complete extraction (`DISC_FILES`):** `make` copies missing build inputs into `orig/`. [`tools/dc_extracted.py`](tools/dc_extracted.py) keeps the original bootstrap and all files except the rebuilt programs. It writes new ISO directories and a silent low-density audio track.

Both builders read back the bootstrap and every file on the finished disc. They check the programs against the manifest and the rest against the retail inventory. The GDI builder also verifies the copied tracks and checks that the source disc stayed unchanged during the build.

The receipt in `build/dc/disc/` records the release, program hashes and sector locations. For GDI input it includes the descriptor and track hashes. For an extraction it includes the inventory hash, file count and bootstrap hash.
