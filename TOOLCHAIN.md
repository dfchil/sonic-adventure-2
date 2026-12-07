# Toolchain

The matching build reconstructs every binary of the Dreamcast release, as any of its three [regions](#regions) shipped it, from C, assembly, and disc-derived data, verifies it byte for byte against the original disc, and accounts for every byte. Two paths bring disc bytes into an image: linked objects whose initializers were extracted from the disc, and direct `disc` rows copied straight from the original—including ranges of code where needed. Every verification step below tracks that distinction.

[README.md](README.md#build) gives commands and host requirements; [CONTRIBUTING.md](CONTRIBUTING.md) covers editing matching sources; [PORTS.md](PORTS.md) describes the separate GCC Dreamcast build.

## Build and verification

### Build model

An **image** is a binary as it links—decompressed if the disc stores it as `.PRS`—and **image bytes** are the bytes of that linked binary (distinct from the compressed `.PRS` stream hashed at the end). Each image has a directory under `config/` for its [tables](#image-tables), and originals live in `orig/` (make verifies files extracted from a `.gdi` against the selected [region's](#regions) sums before installing them in `orig/`).

1. Each source builds to `build/obj/PATH.obj` (or under `build/stub/` for a stub build). A C source's **route** in [`config/compilers.mk`](config/compilers.mk) selects its compiler, flags and headers; ordinary C compiles directly to an object, while sources with [assembly](#assembly) or a [patch](#patched-sources) go through `asmsh`.
2. [`tools/link.py`](tools/link.py) links each object once per placing image: `src/system/task.c` links to `build/link/1st_read/src/system/task.bin`, while `modules/shared/motions.c` compiles once and links at 35 different overlay addresses (`build/link/stg03/modules/shared/motions.bin`, etc.).
3. For `.PRS` files, `build/prskit` decompresses the original.
4. [`tools/splice.py`](tools/splice.py) builds the image from zeros, places linked sources, copies `disc` ranges from the original, and verifies every range against the original.
5. For `.PRS` files, `build/prskit` compresses the rebuilt image. Finally, `make` checks every rebuilt file against its original's hash in the selected region's sums.

Sources with disc-derived initializers build twice: a disc-free stub link fixes their layout, and the full link supplies values from the disc ([Stub and full links](#stub-and-full-links)).

### What writes each byte

Every stored byte of an image has exactly one writer:

| Writer | Bytes |
|---|---|
| Source | The linked object's code and data (including objects with disc-derived initializers), except where a `disc` row overrides it. |
| Disc | Original bytes copied directly from a `disc` row, whether code or data. |
| Storage | Bss stored inside the file as zeros. |
| Fill | Zeros in a gap justified by the [fill rules](#fill). |

A `disc` row can mask part of a source: the object still links whole, but the disc writes those bytes in the final image. If the linked object already matches throughout a `disc` row, the splice rejects the row as unnecessary.

Any missing writer or overlapping writer fails the splice. Without the disc, `make check` runs `tools/splice.py --check` to verify coverage outside bss and check each linked source's size against its placements.

### Whole link

`make relink` links each image's objects together with R32's `lnk`. Unlike per-source links (which take external addresses from `symbols.txt`), the whole link resolves cross-object references from exports and lays out sections by size and alignment. [`tools/relink.py`](tools/relink.py) applies the same `disc` rows and compares the result byte for byte with the splice, catching misplaced objects, bad fill assumptions, or wrong section bounds (agreement on masked `disc` bytes is not independent reproduction).

Because `lnk` places inputs of one section name in input order, `relink.py` must split reversed section runs: in `STG03`, `modules/shared/messenger.c` precedes `modules/shared/messenger_art.c` in `C` but follows it in `D`, and `modules/shared/upgrade.c`'s `CUPGRADE` sits between two runs of `C`. `relink.py` gives later runs distinct section names; `make relink V=1` lists these substitutions.

### Shift test

`make shift` links every matching whole link twice more at two different 32-byte-aligned base shifts. In overlays, references to main-executable symbols stay fixed (including `stage_slot` in a stage's table). Every aligned 32-bit word not touched by a `disc` row must either shift by both offsets or remain invariant under both.

A fixed word is a candidate address if it falls between the image base and the first 32-byte boundary at or past the end of its last section, inclusive of both endpoints and including bss (a stage's workspace and four Chao areas' land buffers start right on that boundary), in any of RAM's three views (`0x0c…`, `0x8c…`, `0xac…`).

Addresses that should move take a `symbols.txt` entry and `extern` (or `.IMPORT` in `.src`). Any other candidate (including integers that happen to look like addresses) needs an entry in [`config/kept.txt`](config/kept.txt); unexplained candidates and stale reasons both fail. `build/relink/fixed.txt` lists all checked fixed words.

### Accounting

All counts are of stored bytes per image (an object placed in 35 overlays counts 35 times; bss past file end counts nowhere). `make V=1 -W tools/splice.py` prints each image's code and data by writer, summing to the image's size. `make progress` updates the table in `README.md` (grouped by `AREAS` in [`tools/progress.py`](tools/progress.py)); `make check` verifies it is current.

**Code bytes** are stored bytes in sections starting with `P`, minus linker fill (the main executable's 48-byte entry sits in `DSGLH` and counts as data):

- **Assembly:** `.src` files, SHC-emitted functions and expansions for inline bodies, and `#pragma asm` instructions plus the pool data they load (located via `asmsh` listings).
- **C:** All remaining C-compiled code, including patched sources.
- **From the disc:** Code covered by `disc` rows (taking precedence over any masked source).

Shares in each row round down to a tenth of a percent, with the last nonzero share in table order (C, assembly, disc) taking the remainder; any other nonzero share below 0.1% prints `<0.1%`. The headline is the **All** row's C and assembly combined.

**Assembly-basis share** (the line below the table) is the share of the **All** row's assembly bytes covered by a non-`open` [`@asm` tag](TAGS.md#assembly), counted per placement and rounded down to a tenth of a percent. A `.src` function runs from its label to the next function label or section end (including its pool and padding); a C pool word counts when every instruction loading it belongs to non-`open` assembly.

**Initialized data** excludes stored bss. `make progress` breaks it down across source-owned C/assembly, disc-derived initializers (`offsets/` entries excluding bss and `disc` rows), direct disc copies (runs of data and unaligned section-edge bytes), and linker fill.

## Images and placement

### Images

| Load | Link | Binary |
|---|---|---|
| `0x8c010000` | `0x8c010000` | `1ST_READ.BIN`, stored as it loads |
| `0x8c500000` | `0x8c500000` | Stages, bosses and the 8 other programs |
| `0x8c500000` | `0x0c500000` | `CHAO.PRS`, in the stage slot |
| `0x8c9c0000` | `0x0c9c0000` | A Chao area, beside `CHAO.PRS` |

All overlays are stored as `.PRS`. `0x0c000000` and `0x8c000000` alias the same RAM; `config/` tables use linked addresses. Overlays also carry SDK members that `1ST_READ.BIN` lacks (such as `sdk/runtime/logf.c`).

- **Main executable:** `sdk/shinobi/strt1.src` writes two section-bound tables—one at the start of `C` (`0x8c0cd860`) and one at the start of `CSG` (`0x8c179e8c`)—giving the layout of game sections, SDK sections, and the three nonempty `PSGSFD` sections after `DSG32`.
- **Usual overlay layout:** Each overlay's `head.c` places its header ([`loader.h`](src/system/loader.h)) in `DHEAD` via `#pragma section HEAD`; code starts on a 32-byte boundary after it (32 bytes in, or 64 in `STG05`), with any zeros between them accounted for in `fill.txt`. Constants (`C`) and initialized data (`D`) normally follow code in that order and may end with trailing linker fill.
- **Named exceptions:** `OTHERPRINT` puts `D` before `C`; `CHAOSTGRACE` puts `B` between code and `C`. `CHAOSTGKINDER`, `STG13`, `STG25`, `STG26` and `STG28` have an extra section between `C` and `D` that tables name `DATA` (the binary stores no section names; `#pragma section ATA` places data there and `-section=c=DATA` places constants there). `CHAOSTGKINDER` also carries Katana R10 `ppp.lib` and R11b `modem.lib` (`PSG`), records `DSG_INIT_`/`DSG_END_` bounds at `0x0c9fb670`, and clears two bss ranges (`B` then `BSG` after file end) from `0x0c9fb690`.

### Image tables

`tools/config.py` reads `splits.txt`, `symbols.txt` and optional `bounds.txt` in each image's `config/` directory. Ranges are half-open `[START, END)`, addresses are `0x` plus eight lowercase hex digits, and `#` starts a comment.

`fill.txt` accounts for inter-section gaps. [`data.txt`](PORTS.md#data-tables) declares direct-disc data (consumed by [`tools/names.py`](tools/names.py), by the splicer for filename-pool [fill](#fill), and in full by the GCC build); `data_sources.txt` lists data sources for the [GCC link](PORTS.md#link-time-optimization).

#### `splits.txt`

```text
file PATH
SECTION START END
SOURCE SECTION START END
disc SECTION START END
```

One `file` row gives the uppercase disc path. Section rows don't overlap; names starting with `P` mark code and names starting with `B` mark bss. Source and `disc` placements run in address order inside their output sections (use `INPUT:OUTPUT` when input and output section names differ; each input section maps to one output section, and every nonempty object section needs a placement). Source rows don't overlap; a `disc` row lies wholly inside one source row or outside all of them, and never in bss.

#### `symbols.txt`

`ADDRESS NAME` binds a C name (without the leading underscore the linker adds) in address order. Names are unique; multiple names may share an address (put a primary name before any second name, since `tools/words.py` uses the first row). Overlays inherit `1ST_READ.BIN`'s names unless overridden, and a symbol may lie outside the image (e.g. `stage_slot` at `0x8c500000` in `config/chao/symbols.txt`). Every row names an object import/export, a `data.txt` name, or a function measured by `tools/words.py`.

#### `bounds.txt`

`SECTION START END` gives the bounds the binary itself records for a section, in address order (ties in link order). Empty sections such as `D32` have equal bounds. A nonempty section begins at its `splits.txt` start and may end before trailing fill or a final `disc` range—for example, `PSGSFD00` ends with `sdk/sofdec/mpvabdec.src`, two bytes before its `splits.txt` row ends. `tools/link.py` uses `bounds.txt` to satisfy `STARTOF`/`SIZEOF` queries and reserve space up to the recorded end.

### Fill

The linker rounds one object's section end (including reserved space) up to the next object's section alignment. Between two sources in the same section—or at a section boundary where the first ends its section and the second starts the next (stored data sections start on at least 4-byte alignment)—zeros matching that rounding count as fill. Gaps at bss edges never count as fill.

A `disc` row normally exposes no alignment, except for complete `texture_filename` pools in `C` declared by `data.txt` (SHC 4-byte-aligns each string); the splicer checks fill on both sides and rejects any `disc` row covering only justified zero fill (non-zero bytes at the same alignment remain disc bytes).

Each `fill.txt` row establishes both edges of an inter-section gap (rows using `inputs` carry a `SHA256` pinning the ordered input list; the splice verifies gap bytes against the disc):

| Row | What sets the edges |
|---|---|
| `SECTION NEXT END_WORD START_WORD` | Linked-source words give the end and start in `bounds.txt`, which placements meet. |
| `SECTION NEXT inputs SHA256 TARGET WORD` | The inventory accounts for every input of `SECTION` at its size and alignment; a relocated word points to the first input of `NEXT`. |
| Same row with `TARGET` set to `C32` or `CSG32` | Startup declares an empty 32-byte-aligned intervening section whose relocated `STARTOF NEXT` word sets the next section's start. |
| `DHEAD P inputs SHA256 EXPORT WORD` | The head (with any trailing object lists) is one input; its relocated function pointer and export offset set the first code object's start. |

On R13's `game` route, padding also signals object seams: after an interior literal pool R13 pads to the next function with `NOP`s, whereas after the final pool it rounds the object size up (linking as zeros). A section ending on an instruction ends right there (`src/draw/fade.c` ends at `0x8c056f50`, with fill to `0x8c056f60`). Where padding doesn't decide a seam, record the evidence beside the row.

## Compiling the sources

### Releases

Five Hitachi SHC releases run under wibo (Katana release numbers name the Dreamcast SDK, not SHC):

| Release | SHC version | Builds |
|---|---|---|
| R08 | 5.1 Release 8 | Kindergarten's PPP Link Control Protocol member |
| R11 | 5.1 Release 11 | Ninja's C members, except Kamui's |
| R13 | 5.1 Release 13 | The game, C runtime, and remaining SDK sources |
| R26 | 5.0 Release 26 | Modem library C members |
| R32 | 5.0 Release 32 | All assembly and links (`asmsh`, `lnk`, and `cnvs` for S-records) |

### Flags

[`config/compilers.mk`](config/compilers.mk) assigns every C source under `src/`, `sdk/` or `modules/` to a route (unassigned sources fail the build). Common flags are `-cpu=sh4 -endian=little -fpu=single -round=nearest -define=DREAMCAST`:

- `-fpu=single` makes `double` behave as `float`; `-round=nearest` rounds float constants to nearest instead of toward zero; `-aggressive=2` replaces constant divides with reciprocal multiplies.
- `-noinline` restricts inlining to `#pragma inline`; `-noloop` prevents loop unrolling; `-macsave=0` omits saving `MACL`/`MACH`.
- `-extra` bit `0x800` aligns code to 32 bytes; `-extra=a=400` inserts the SH-4 `NOP` workaround after a copy into `R0` outside a delay slot.
- `vertex_colors` uses the SH-3E scheduler for its 22-byte D8 color setter while `asmsh` assembles the three adjacent functions for SH-4.
- `asmsh` always takes `-cpu=sh4 -endian=little -sjis -private` (`-private` enables `FSCA` and `FSRRA`).

### Running SHC

SHC, `asmsh`, `lnk` and `cnvs` are 32-bit Windows binaries. `WIBO` selects wibo (1.2.0 by default); `R08`, `R11`, `R13`, `R26` and `R32` point to directories containing `shc.exe` and its support files (`R32` also holds lowercase `asmsh.exe`, `lnk.exe` and `cnvs.exe`). Keep hyphens out of source paths and use a single dot in source filenames. Any error or unlisted warning fails compilation; any error or warning fails linking.

### C for SHC

SHC compiles C89. Variables in bss follow **first-declaration order** (including `extern` declarations in headers), while initialized variables follow definition order—moving an `#include` can move a variable.

SDK sources match their members' export lists (external linkage for exports, `static` otherwise); SHC may fold `static const` into uses and expands `static` `#pragma inline` helpers without emitting a standalone function. SHC emits strings used by code before strings used only in initializers (in `modules/shared/grind_rail.c`, an unreachable block references SET editor captions to keep them in the code-string pool). Folded float constants also obey the route's rounding (`1.0F / LIFE_STEPS` in `modules/shared/dirt.c` folds to `0x3c888889`).

### Second names

A second name has its own C declaration and `symbols.txt` row at the same address (placed after the primary name):

- **Function address held in a register:** `modules/shared/enemy_chaos.c` declares second names for four of its own exported functions; `tools/link.py` allows self-object external code references. Before adding one, verify the caller matches with the callee external and differs when defined locally.
- **Call with an extra argument:** `modules/shared/enemy_kyoko.c` calls `draw_control_set` as `draw_control_set_float` to pass an extra `Float` at the same address.
- **Data accessed through another type:** `modules/shared/parked_car.c` accesses `modifier_volume_box_model` via the array alias `modifier_volume_box_model_array` in `modules/shared/modifier_volume.h`.

### Variants

Unlike a shared source (one object linked into many images), a **variant** compiles the same source text into a second object with renamed exports and overridden parameters before `#include` (`modules/shared/wood_box.c` and `modules/shared/wood_box_e.c` in `STG23`/`STG25`/`STG26`/`STG28`). Variants have their own placements, exports, offsets and bindings (`modules/stg18/lagoon_lens_flare.c`).

### Assembly

R32's `asmsh` assembles standalone **`.src` files**, plus the assembly SHC emits for C **inline bodies** (`#pragma inline_asm`, expanded at direct C calls and also emitted standalone with 4-byte alignment and `RTS`/`NOP` when non-`static`) and **`#pragma asm` blocks** placed among or inside C functions.

Ordinary C compiles directly with `-code=machinecode`; sources with inline assembly compile to `build/obj/PATH.src` (or under `build/stub/obj/`) with `-code=asmcode` and assemble through `asmsh`. [Accounting](#accounting) reads the `build/obj/PATH.lis` listing to locate emitted assembly (excluding alignment/reservation directives). See [TAGS.md](TAGS.md#assembly) for `@asm` rules.

### Patched sources

`PATCHED` in `config/compilers.mk` lists C sources whose SHC assembly text (`build/obj/PATH.src`) is patched by `build/shckit` into `build/obj/PATH_patched.src` before assembly:

- **`sdk/ninja/njControl.c`** takes [align-pool](https://github.com/reshaped/shckit/blob/02d9f1191426d38fb9c230a2293a36f8ed3e3996/docs/patches.md#align-pool). R11 emits the member's instructions but starts the first long of its pool at `0x8c1188fc`, whereas the image has a `NOP` at `0x8c1188fa`, four zero bytes, and the long at `0x8c118900`. The patch adjusts pool layout in the assembly text and reads no bytes from the original image.

### Warned sources

`WARNED` in `config/compilers.mk` lists sources with exact accepted SHC warning numbers in `.warnings` (any unlisted warning or missing listed warning fails the build). `sdk/ninja/njQuaternionEx.c` accepts warning 1016 ("Argument mismatch") for passing `NJS_MATRIX cur` to `st_ext`/`ld_ext`: passing four rows changes 108 of 223 words, casting or using `void *` changes 211, and a union changes 43.

### The modem library

`sdk/modem/` reconstructs Kindergarten's C++ modem library members in C. Mangled suffixes open with `__`, an optional length-prefixed class name, and `F` followed by parameter codes (`v` void, `c` char, `s` short, `i` int, `l` long, `U` unsigned, `P` pointer); return types are recovered from code and callers. In C, free functions take their unmangled name, methods take `CLASS_NAME` with `struct CLASS *` first, constructors are `CLASS_ct` returning their first argument, and destructors are `CLASS_dt`, with SDK types for the remaining parameters. Five members place constructor pointers in `DSG_INIT_` and two place destructor pointers in `DSG_END_` via `#pragma section`. [`network.c`](modules/chaostgkinder/network.c) calls both tables.

## Imported data

### What a source declares

Rule constants (time limits in `src/hud/hud.c`, flags, stage lists) stay beside the code; asset tables (including index-only kart courses in `modules/cart/layout.c`) come from the disc. The source declares the datum's full type, linkage and extent and includes its generated initializer (**body**) as `PATH/NAME.inc` (or `PATH/text.inc` for numbered texts):

```c
static Sint16 gold_beetle_node_5_polygons[411] = {
#include "shared/gold_beetle/gold_beetle_node_5_polygons.inc"
};
```

Chunk lists are normally flat `Sint16`/`Sint32` arrays, or structs when code names individual chunks. Five stages also leave data in direct `disc` rows without defining an object—Versus land in `STG19`, flag supports in `STG21`/`STG23`, and paintings/filenames in `STG25`/`STG26`—referenced via `extern` declarations.

#### Runs of data

A data-only source can hold a **run** of consecutive data placed in the same order by the same images (one run may span multiple original objects). A run ends at code, a change of images, a fill gap, or a change of target pointer bank; a `C` string run can join the run naming it when both share the same images and neither points outside. Each datum takes its declared type or [`tools/kinds.py`](tools/kinds.py) type (external linkage if used elsewhere). Unknown interior bytes form an array of the widest integer type whose alignment skips only leading zeros (counted as linker [fill](#fill)). Identical runs across stages can share a source in `modules/shared/` (such as [`dat_effect_object_0.c`](modules/shared/dat_effect_object_0.c)).

### Data initializers

#### Stub and full links

The pipeline separates layout measurement from disc values:

1. **Authored declarations and bindings** generate stub includes under `build/stub/` with no disc required (zeros for numbers except selectors and stop records, real pointer targets, and distinct fixed-width placeholders for named strings). The stub is generated from the bindings—**not** from the measured offsets table.
2. **Stub listings** measure each item's offset and size. `make offsets` updates the tracked tables under `offsets/`; `make check` independently re-measures into `build/offsets/` and verifies exact agreement with the tracked files.
3. **The full build** compiles the same source on the same route using disc values generated under `build/gen/`. At every placing image, `make` compares the stub and full links: outside declared items every byte (code and padding included) must match identically; inside declared items every stub value must hold its prescribed form and every pointer word must match (`python3 tools/body_links.py IMAGE SOURCE` checks one pair).

#### Bodies, pointers and texts

- **Pointers:** [`tools/body_data.py`](tools/body_data.py) emits function pointers by function name and data pointers by object/member/element expression. The full build verifies every pointer word against target address plus offset, requires unbound pointer fields to be zero, and rejects integer fields containing a named 32-bit address.
- **Named texts:** One string literal per macro via `text.inc` (such as `MAIN_MENU_ARCHIVE` in `modules/advertise/main_menu.c`); `offsets/` records its location, `.bindings` gives its width, and equal-width stub placeholders differ so SHC won't pool them.
- **Numbered texts (`TEXT_1`, `TEXT_2`, …):** Strings inside a file-scope `char` array or struct of `char` arrays; each entry before the last includes its null and padding up to the next string, the last ends with null plus zeros, and the stub defines them as `""`.
- **Floats:** Normal binary32 fields emit the shortest decimal in significant digits that rounds to the stored value without a tie, keeping the sign of `-0.0`; subnormals, infinities and NaNs require a bit-preserving placement rather than float literals.
- **Chunk lists:** A chunk model's `plist` or `vlist` binding to the start of a same-source flat array identifies a polygon or vertex list; the full build walks chunks through `NJD_CE` (which must be last) and verifies vertex counts and widths.

### Offsets tables

Each body source has a machine-measured offsets table and an optional authored bindings file under `offsets/`.

#### The offsets table

`offsets/PATH.txt` records items by section offset (`0x` + 8 lowercase hex digits) and decimal byte size without overlap:

```text
datum NAME SECTION OFFSET SIZE
text MACRO SECTION OFFSET SIZE
entry NAME SECTION OFFSET SIZE
```

A `datum` is a variable or SHC's constant template for an automatic array; `text` size includes the terminating null; `entry` marks the first two bytes of a `static` function targeted by a binding. Private uninitialized pointer targets also appear here (other targets live in `symbols.txt`). Never edit `offsets/*.txt` by hand—run `make offsets`.

#### The bindings file

`offsets/PATH.bindings` supplies information listings do not carry:

| Row | Meaning |
|---|---|
| `pointer DATUM OFFSET TARGET` | Relocates the word at `OFFSET` in `DATUM` to `TARGET` (name in scope or text macro, plus optional `+0x<hex>` byte offset without leading zeros; unbound pointer fields are null). |
| `text MACRO SIZE` | Named string occupies `SIZE` bytes including its terminating null. |
| `selector SUBOBJECT CONSTANT` | Keeps integer field `SUBOBJECT` (e.g. `buttons[1].box.id`) at `CONSTANT` in the stub and verifies it in the full build. |
| `stop TABLE [FIELD] CONSTANT` | Ends a signed integer or record array with a negative constant (`FIELD` names the field in the final record); the stub puts the stop first. |
| `include NAME` | Includes `layouts/NAME.bindings` (which may include other shared files). |

Example from `offsets/modules/shared/dirt.bindings`:

```text
text     DIRT_MATERIAL_01  12
pointer  dirt_texname      0x00000000  DIRT_MATERIAL_01
```

Write `pointer` targets as `NAME[+0xOFFSET]`, never as C expressions like `&NAME` or `NAME[0].member`.

## Regions

All three retail discs are version 1.008, dated 2001-05-29 in the bootstrap.

| `REGION` | Release | Product | `game_state.region` |
|---|---|---|---:|
| `jp` | Japan | HDR-0165 | 0 |
| `us` | US | MK-51117 | 1 |
| `eu` | Europe | MK-51117-50 | 2 |

The only byte that differs in `1ST_READ.BIN` is `game_state.region` at file offset `0xcb255` (address `0x8c0db255`). The title and opening logos use the Japanese SEGA logo for value 0 and the same Western logo for values 1 and 2. The console supplies the default language. All 2,484 files in `SONIC2/` match across releases. The bootstrap, browser files and low-density tracks vary by disc.

Both compilers set the region in `src/main.c`. [`SHA256SUMS`](SHA256SUMS) records the Japanese build. For US and Europe, [`tools/regions.py`](tools/regions.py) writes a copy under `build/sums/`. It takes the executable hash from the disc inventory and the hash of the `src/main.c` link from [`config/regions.txt`](config/regions.txt).

Changing `REGION` recompiles only `src/main.c` under `make check`, while a full matching build also recompiles sources whose initializers come from the executable. When switching discs, keep `orig/SONIC2/` and replace `orig/1ST_READ.BIN` or move it aside so `make` can extract the new copy.

## Hashes

`tools/SHA256SUMS` pins external inputs (wibo, SHC archives, lint wheels, GCC toolchain sources, SH4ZAM, and vendored tools). Refresh a vendored tool with `python3 tools/vendor.py TOOL COMMIT` and check with `make test`.

`SHA256SUMS` at the root records originals and linked sources in `LC_ALL=C sort -k 2` order (rebuilt binaries such as `build/SONIC2/STG13.PRS` are verified against their original's line):

| Line | What it covers | Checked by |
|---|---|---|
| Original in `orig/` | File as stored on the [selected disc](#regions) | Every build goal that reads it. `make` also checks the rebuilt file. |
| `build/link/`, source without bodies | Complete linked source, including bytes masked by `disc` rows | `make check`, `make source` |
| `build/link/`, body source | Full link with disc-derived values | `make`, `make source` (when every placing image places some of its code) |
| `build/stub/link/` | Stub link at every placing image's addresses | `make check`, `make` |

[`tools/sums.py`](tools/sums.py) verifies manifest contents and sort order. See [Adding a source](CONTRIBUTING.md#adding-a-source) for adding lines and [What passing means](CONTRIBUTING.md#what-passing-means) for changing recorded hashes.

## Lint

`make lint` checks formatting with pinned x86-64 Linux and macOS clang-format wheels across `src/`, `modules/`, `sdk/`, `engine/` and `tests/kernels/` (excluding upstream `tests/kernels/sh4_fpu_approx.h`). Run `make format` to format in place, keeping `/* clang-format off */` blocks intact.

clang-tidy analyzes C sources in `src/`, `modules/` and `sdk/` using stub initializers with neither `DREAMCAST` nor `NONMATCHING` defined. `shckit` checks `.src` files, [`tools/decls.py`](tools/decls.py) checks cross-file declarations, [`tools/asms.py`](tools/asms.py) checks port [`asm` statements](PORTS.md#extended-assembly), and [`tools/tags.py`](tools/tags.py) runs the [tag checks](TAGS.md#what-lint-checks).

## Tools

The host C compiler builds three native tools from vendored sources: `build/gdi` (disc extraction and rebuild), `build/prskit` (PRS decompression and compression), and `build/shckit` (assembly inspection, linting, translation, and SHC patching).
