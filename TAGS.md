# Tags

Tags document three things in the matching build's sources: assembly, choices kept only to match SHC's output, and bugs preserved from the shipped game. A tag outside a `#ifdef NONMATCHING` guard always describes the matching side ([Switches](PORTS.md#switches)).

| Tag | Marks | Its text gives |
|---|---|---|
| `@asm` | Each piece of **assembly**: an inline body, a `.src` function or a `#pragma asm` block holding more than comments | Evidence that the original was written in assembly, or for `open`, what that evidence lacks |
| `@hack` | A **hack**: a choice in the source kept only because SHC's output needs it | What is kept, and the plain form it stands for (or that it can be removed) |
| `@bug` | A **bug**: a defect of the shipped game that the source keeps | What fails, and the addresses or offsets that show it |

`make lint` checks tag syntax, `@asm` placement, and citation ranges ([What lint checks](#what-lint-checks)); human reviewers verify each tag's argument ([Reviewing a tag](#reviewing-a-tag)).

## Writing a tag

Write a tag as `@<tag> <kind>: <text>` in a plain comment directly above what it tags (see [Where the tag goes](#where-the-tag-goes) for exact `@asm` placement).

```text
/* @<tag> <kind>: <text> */     in C: a plain comment of its own, not a /** */ one
; @<tag> <kind>: <text>         in a .src file: from the start of a comment line to the comment's end
```

This example from `src/system/task.c` spans two lines of one comment:

```c
/* @hack spelling: the assignment inside the test, where a statement of
 * its own would do */
if ((task = syMalloc(sizeof(struct task))) == NULL) {
```

Record one finding per tag; stack tags directly above the construct only for separate findings. `@bug` tags cite evidence of the defect, non-`open` `@asm` tags cite evidence for their basis, and `@hack` tags cite nothing ([Hacks](#hacks)).

| A tag cites | As |
|---|---|
| Code or data of a source placed by one image | Its address: `0x` and eight lowercase hex digits (`0x8c05ce18`) |
| An instruction of a source placed by several images | In `@bug`, its offset (`0x36e of the object's code`); in `@asm`, its address in one placing image |
| A datum of such a source | Its offset in the source's initialized data (`0xcc of the object's data`) |

Lint treats any word matching the address form above as a citation; write a 32-bit constant another way, such as `H'FF000000`.

## Hacks

An `@hack` tag marks a choice kept only for SHC's output where plainer C (the **plain form**) expresses the same behavior under any preconditions the tag names. A construct required for the behavior itself is not a hack, however unusual it looks.

Always test the plain form first: write the plain C and run `make source SOURCE=PATH` ([Adding a source](CONTRIBUTING.md#adding-a-source)). If every link still matches `SHA256SUMS`, keep the plain form with no tag.

When the plain form changes the bytes, write what is kept and name the plain form ("where X would do"), or simply describe what is kept if it could be deleted outright:

```text
entry stepped ahead of left, not in world_build_land's order
the reads of the pad's r and l, which nothing uses
```

Leave experiment notes out of the source: do not record differing word counts, registers, instructions, or addresses in `@hack` text.

| Kind | Hack |
|---|---|
| `implicit` | The source relies on SHC's machine behavior—omitting a value, return value, or evaluation order that C does not guarantee, or leaving a local non-`volatile` across `longjmp` where SHC happens to keep it in the stack frame. |
| `type` | A type, conversion, representation, or type qualifier chosen for SHC's output (such as an integer width/sign, cast, one-element array, pointer punning like `*(int *)&magnitude`, or a datum's [second name](TOOLCHAIN.md#second-names)). |
| `redundant` | A construct the behavior doesn't need (unreachable code like `if (0)`, dead stores, or redundant tests). |
| `spelling` | Equivalent C written in another shape for SHC's output (an assignment inside a test, a local kept or omitted, variable reuse, pointer stepping, reordered statements, alternative loop/branch shape, or calling through a second name). |

When multiple kinds fit, the first of `implicit`, `type`, `redundant`, and `spelling` wins. Specific boundary cases:

- `register` is a storage class, not a qualifier, so it is `redundant` rather than `type`.
- `volatile` on a datum that code reads is `type`; an unread local is `redundant` whether `volatile` or not.
- A local that only sizes the stack frame is `redundant`; a local holding a computed value its use could inline is `spelling`.
- An unread datum defined for image layout takes a plain comment, not a tag; a statement that exists only to place a datum (such as `(void)"ROTSPD";` under `if (0)` in `modules/shared/spin_solid.c`) or a local initializer whose value is never read is code and takes a tag.

An `if` or `while` with a literal `0` or `FALSE` condition (or an `&&` chain headed by one) requires its own `@hack redundant` tag directly above it (or inside the macro above the test, as in `src/system/vector.c`). Code on a guard's non-matching side is never compiled by SHC and takes no `@hack` tag.

## Bugs

An `@bug` tag documents an evidenced defect of the shipped game that the matching source preserves because fixing it would change the bytes. State what fails in plain words in the first clause, then give the conditions and citations showing it, as in `src/system/task.c`:

```c
/* @bug memory: reads task's child after its step may have freed it.
 * a killed task's step is task_destroy, which JSR @R13 at 0x8c05fee8
 * calls, and MOV.L @(12,R14),R2 at 0x8c05fef4 then reads the freed
 * task */
if (task->child != NULL) {
```

| Kind | Bug |
|---|---|
| `memory` | An invalid read, write or free, or a leak: null dereference, out-of-bounds access, use-after-free, or invalid pointer dereference. |
| `uninitialized` | A value read before its path sets it (local, unwritten out-parameter, uninitialized heap field, or missing return value in `R0`). |
| `logic` | Well-defined code doing the wrong thing: wrong operand/field/unit, broken condition, or missing/repeated/misordered state update. |
| `arithmetic` | A numeric result departing from its expression's ordinary meaning: overflow, oversize shift, divide-by-zero, or out-of-range float conversion. |
| `mismatched-call` | A call whose arguments, return value, or ABI disagree with the callee's independently established interface (name what the callee expects). |

Classify the failure the evidence actually establishes, not a downstream consequence; once an invalid access is established, the kind is `memory` and the text names its cause.

A caller's routine assumption that an allocator succeeds takes no tag; tag only failure paths that continue, leak earlier allocations, or corrupt state after checking failure. A null test elsewhere supports a `memory` tag only when a connected path carries that null to an untested access of the **same pointer for the same subject**. Tag the code letting the null through (or the first untested access), citing both the test and each dereferencing function.

Under an `@bug` tag, a `#ifdef NONMATCHING` branch may repair the bug or keep its result; its comment states which ([Switches](PORTS.md#switches)).

## Assembly

Every inline body, `#pragma asm` block containing more than comments (even a single `.ALIGN`), and `.src` function carries one `@asm` tag ([Assembly](TOOLCHAIN.md#assembly)). If matching C is found, it replaces the assembly.

A **basis** is evidence that the original was written in assembly; it is not proof that no C could match. If multiple bases hold, the first in table order wins:

| Kind | Basis |
|---|---|
| `opcode` | An instruction no Dreamcast SHC release is known to emit from C. |
| `operand` | An instruction SHC emits, but with operands, registers, or placement it is not known to produce from C. |
| `abi` | A use of `SP` or `FPSCR` no SHC-compiled C function is known to make. |
| `epilogue` | SHC's own lines after an inline body (`RTS`/`NOP` after a body that already returned, or alignment before them). |
| `name` | The SDK library names the member as assembly. |
| `open` | No basis established yet (marks remaining investigation or matching C work; `make review` lists every `open` tag). |

The `opcode`, `operand` and `abi` kinds correspond to `shckit inspect`'s [rules](https://github.com/reshaped/shckit/blob/02d9f1191426d38fb9c230a2293a36f8ed3e3996/docs/inspect.md#the-rules) (see its [evidence](https://github.com/reshaped/shckit/blob/02d9f1191426d38fb9c230a2293a36f8ed3e3996/docs/inspect.md#evidence) page; `RULES` in [`tools/tags.py`](tools/tags.py) lists them by kind).

After the colon, every non-`open` tag starts with a rule or member name and a comma:

- `opcode`, `operand`, `abi`: rule name, what the witness does, and its address.
- `epilogue`: `dead-return` (citing SHC's `RTS` and the body's own return) or `fill` (citing the padding).
- `name`: library member name, library, and the function's first address.
- `open`: one short sentence stating what is missing (e.g., `no inspect rule reads any of its instructions`).

None of these establishes a basis: failed C attempts, inter-function padding, inline data, sharing an object with assembly, byte matches, or the `A_SH` producer in SYSROF record `0x86` (since `asmsh` also assembles SHC's compiler output).

### Where the tag goes

- **Inline body:** Directly above `#pragma inline_asm`, under any function comment (`sdk/ninja/njPushMatrix.c`):

```c
/* @asm opcode: movca, MOVCA.L R0,@R5 at 0x8c1197c6 takes the current slot's
 * first cache line */
#pragma inline_asm(njPushMatrix)
Bool njPushMatrix(NJS_MATRIX *m)
```

- **`#pragma asm` block:** In C directly above `#pragma asm`, never inside the block's assembly comments (`modules/shared/vertex_colors.c`). A block exporting multiple functions takes one tag whose kind and rule hold for all of them, citing a witness in each; split out any function with a different kind or rule (`point_midpoint` in `vertex_colors.c`, `UTY_Dmuls` in `sdk/sofdec/sh_dmul.c`).
- **`.src` function:** Ending the comment above one label of the function's opening label run (a run of labels in a code section with at least one exported label; `sdk/shinobi/vmsasm.src`):

```text
; Uint16 vmsfs_getword_big(void *buffer, Sint32 offset)
; @asm opcode: swap, SWAP.B at 0x8c15ced8 swaps the field's bytes
_vmsfs_getword_big:
```

Labels in one run share one tag; data labels in code sections take none.

### Checking a basis

Run `shckit inspect` on the text `asmsh` assembled (`build/obj/PATH.src` for inline bodies and blocks, or the `.src` file directly):

```sh
make build/shckit build/obj/sdk/ninja/njPushMatrix.obj
build/shckit inspect --entry _njPushMatrix --all build/obj/sdk/ninja/njPushMatrix.src
```

```text
build/obj/sdk/ninja/njPushMatrix.src:22: _njPushMatrix: opcode: movca
build/obj/sdk/ninja/njPushMatrix.src:24: _njPushMatrix: opcode: movca
build/obj/sdk/ninja/njPushMatrix.src:39: _njPushMatrix: opcode: movca
build/obj/sdk/ninja/njPushMatrix.src:41: _njPushMatrix: opcode: movca
```

`--entry` names the function's label and `--end` the next function's (omitting `--end` reads to the section block's end). Look up the reported line's section offset in `build/obj/PATH.lis` and add it to the source's placement start: line 22 is at offset `0x22`, and `njPushMatrix.c` starts at `0x8c1197a4`, giving `0x8c1197c6`. Check `epilogue` tags in the same listing and `name` tags against the named SDK library.

## What lint checks

`make lint` runs [`tools/tags.py`](tools/tags.py) over all checked C sources ([Lint](TOOLCHAIN.md#lint)) and `.src` files under `src/`, `sdk/` and `modules/` (it does not scan `.inc` files such as `modules/shared/flag_task.inc`). See the script's docstring for the full diagnostic list; authors mainly need to know what lint enforces:

- **Syntax and placement:** Valid `@<tag> <kind>: <text>` form, no `@hack` in `.src` or `#pragma asm`, required `@asm` placement and openings, `#pragma inline_asm` form ([`tools/inline.py`](tools/inline.py)), and required `@hack redundant` tags on literal-false `if` statements and braced `while` loops.
- **Hack hygiene:** Rejects word-diff counts (`N of M words differ`), register names listed in `tools/tags.py`, and addresses or offsets in `@hack` text.
- **Citation bounds:** `@bug` addresses must fall inside some image's sections, object offsets within their source's code or initialized data, and `@asm` addresses within the permitted scope of at least one placing image:

| Tag on | May cite |
|---|---|
| A `.src` function | The function (under any label of its run) and each function of its source named in the text |
| An inline body | The body's function, its SHC-compiled hosts, and each function of its source named in the text |
| A `#pragma asm` block | Anywhere in its source's code |
| Any of them, where no image names the function or a host | Anywhere in its source's code |

For this range check, lint treats a function as running from its `symbols.txt` address to the next higher symbol or its row's end. Inline-body hosts are SHC-compiled callers invoking the body directly or through a macro body (a call through a macro argument, like `UNCACHED(walk)(...)` in `sdk/shinobi/syCache.c`, does not create a host). Lint does not constrain where other `@hack`/`@bug` comments sit, nor can it verify whether a tag's claim is true.

## Reviewing a tag

Reviewers verify what lint cannot:

- **`@asm`:** The basis holds at every cited address ([Checking a basis](#checking-a-basis)); if not, revert the tag to `open`.
- **`@hack`:** The named plain form preserves behavior under its preconditions and changes the linked bytes ([Hacks](#hacks)).
- **`@bug`:** The cited code fails as stated under the stated conditions, and any multi-citation roles (such as a test, a trigger, and an access) actually connect along a reachable path.
