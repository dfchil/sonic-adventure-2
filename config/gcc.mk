# make dc's compiler: GCC's and GNU as's flags for the tree's C, its
# assembly and SH4ZAM's library. make reads it through dc.mk, make dc's
# rules, for DC_GOALS alone, and no SHC object depends on it. Of SHC's flags
# for a source, config/compilers.mk's, GCC reads -define= alone

# GAS_CHECKS, which GNU as takes wherever it assembles: the .src files,
# SH4ZAM's assembly, and through GCC's -Wa, GCC's code and the inline
# bodies' text. GNU as takes SH-4's instructions alone, as asmsh does,
# where GCC's driver would ask it for SH-4A's, and fails on a warning, as
# the matching build fails asmsh on one
GAS_CHECKS := --isa=sh4 --fatal-warnings
# GNU as assembles the .src files little-endian, with no padding after a
# section's last byte, which asmsh doesn't write
GASFLAGS := $(GAS_CHECKS) --little --no-pad-sections
# SH4ZAM_INCLUDE, SH4ZAM's include directory, whose headers GCC reads as
# system headers
SH4ZAM_INCLUDE := tools/sh4zam/include

# GCC_TARGET, the target and the toolchain, which every compile takes. GCC
# writes code for little-endian SH-4 under one FPU model: a float passes in
# FR4 on, where SHC's code and the assembly take it, and a double is a
# float, as -fpu=single makes it for SHC on every route but runtime64. That
# route's five members work on a double of 8 bytes, which they spell long
# double, 8 bytes under GCC too (PORTS.md#flags-and-warnings). SH4ZAM's
# headers take its SH-4 back end, SHZ_SH4, under either single-precision
# model, and sdk/include/zam.h fails the compile under any but this one.
# No -D pins SHZ_BACKEND: a pin would take that back end under any model
GCC_TARGET := -ml -m4-single-only
# GCC may compute a sine or cosine by FSCA and a reciprocal square root by
# FSRRA, the SH-4's approximations, in a compile that takes unsafe math
# (-ffast-math, which both game C and SH4ZAM's archive take).
GCC_TARGET += -mfsca -mfsrra
# GCC reads the C as C17 with GNU's extensions. C23 reads a declaration
# with an empty list as one of no parameters: sdk/include/gdci.h's
# gdCiStopTr(), which gdci.c defines with one
GCC_TARGET += -std=gnu17
# GCC's own headers need no C library's, and GCC takes no library function's
# name for a builtin of its own, so a call by such a name alone stays a call.
# A header may still name a builtin, as sdk/include/mathf.h's sqrtf does,
# and the link-time compile may fold a body it sees. GCC's code may still
# call memcpy, memmove, memset or memcmp where the C doesn't: GCC requires
# those of a freestanding environment. SH4ZAM's headers include no
# threads.h, which neither the SDK nor GCC's own headers hold, and its one
# thread-local, the software back end's XMTRX, isn't built
GCC_TARGET += -ffreestanding
# GCC reads no host header: the route's include directories come first, as
# SHC searches them, then SH4ZAM's, which the non-matching code includes,
# and GCC's own. GCC's version is part of its own's path, so the shell
# expands a glob, as for dc.mk's LIBGCC. The glob names one directory:
# dc.mk stops make dc where SH_ELF holds more than one version of GCC
GCC_TARGET += -nostdinc -isystem $(SH4ZAM_INCLUDE) -idirafter $(SH_ELF)/lib/gcc/sh-elf/*/include
GCC_TARGET += $(GAS_CHECKS:%=-Wa,%)
# Each object keeps GCC's debugging information, DWARF, for a debugger. It
# writes no byte of the code or data
GCC_TARGET += -g
# DWARF names the checkout's directory as ., and a toolchain outside the
# checkout names its own include directory. The intermediate code GCC_LTO
# writes holds the working directory of the compile all the same, which no
# prefix map takes out, so make dc-check sums each object without it (dc.mk)
GCC_TARGET += $(call quoted,-fdebug-prefix-map=$(CURDIR)=.) -fno-working-directory
# make dc builds the non-matching code for the Dreamcast: it defines both
# switches a guard tests (PORTS.md#switches)
GCC_TARGET += -DNONMATCHING -DDREAMCAST
# The shipping build defines NDEBUG, so assert checks nothing, as SH4ZAM's
# documentation asks of a release build: its copies assert their arguments'
# alignment and size, and sdk/include/ninja_zam.h asserts that a matrix a
# caller hands SH4ZAM lies on 8. sdk/include/assert.h alone reads it
GCC_TARGET += -DNDEBUG
# GCC_ZEROS_IN_DATA, which each C object make dc compiles takes, keeps a
# datum the C initializes to zero among the data, as SHC keeps
# src/enemy/enemy.c's enemy_switch_bits in D
GCC_ZEROS_IN_DATA := -fno-zero-initialized-in-bss
# GCC_AS_SHC, the tree's C as SHC compiles it. An access may reach an object
# through another type, as sdk/runtime/_i_flors.c reads a float's sign
# through an int, and GCC, like SHC, doesn't assume that accesses of two
# types reach two objects
GCC_AS_SHC := -fno-strict-aliasing
# GCC takes no dereference as proof that its pointer isn't null, so it
# deletes no null test on the strength of one
GCC_AS_SHC += -fno-delete-null-pointer-checks
# Signed addition, subtraction and multiplication wrap, as SHC's do
GCC_AS_SHC += -fwrapv
# The float flags below, in their order. The port's floats may differ from
# the console's (PORTS.md#floats), and SH4ZAM's inline routines and archive
# are written for -ffast-math.
#
# -ffast-math enables -fno-math-errno (so sqrtf compiles to FSQRT alone),
# -fno-trapping-math (FPSCR enables no FPU exceptions), -fno-rounding-math
# (constant folding in round-to-nearest), -fno-signed-zeros, -freciprocal-math,
# -fassociative-math and -ffinite-math-only (no libgcc __unordsf2 calls on
# negated float compares with stock GCC). -ffp-contract=fast fuses products
# into sums by FMAC across expressions and statements; engine/dc/unfused.c
# overrides both with GCC_UNFUSED_FLAGS where exact rounding is required.
# -mno-ieee keeps target <= and >= compares to a single negated FCMP/GT.
GCC_AS_SHC += -ffast-math -ffp-contract=fast -mno-ieee
# GCC_LAYOUT, how the tree's objects lay out what they hold. A structure's
# member aligns to at most 4, as under SHC. NJS_MATRIX aligns to 8 under
# GCC, as SH4ZAM's matrix does, so a structure that holds one keeps it on 8
# only where #pragma pack(8) wraps it (PORTS.md#shcs-c-under-gcc)
GCC_LAYOUT := -fpack-struct=4
# GCC_WARNINGS, which every compile takes. Each warning fails the compile.
# GCC warns, but not of these
# classes, which flag well-defined C, whose meaning is the same under either
# compiler: an unused name, braces left out, an address tested as true, a
# product's or a shift's truth, an enumerator no case names. Nor of a pragma
# GCC doesn't know: GCC may ignore SHC's #pragma inline, which steers SHC's
# inlining alone. #pragma section names the sections of the modem library's
# tables of constructors and destructors (TOOLCHAIN.md#the-modem-library),
# which GCC leaves in .data. test_make_dc.Pragmas holds that no other pragma
# GCC doesn't know reaches it
GCC_WARNINGS := -Wall -Wno-unused -Wno-missing-braces -Wno-address -Wno-int-in-bool-context -Wno-switch \
	-Wno-unknown-pragmas -Werror
# GCC_HOT, the sources GCC compiles at -O2: those whose loops run each frame
# for each vertex, polygon, particle, object or collision, and the math they
# call. No profile of a frame ranks them yet. At -O3 they grew 1ST_READ.BIN
# to 791 sectors, past the 771 retail's disc leaves it, and the per-call
# code of the motion, turn and collision routines measured the same at -O2.
# jiggle_step, util.c's, calls njSin for each vertex of a jiggle's wave
GCC_HOT := src/system/util.c src/system/math.c src/system/matrix.c src/system/vector.c
GCC_HOT += src/system/task.c src/object/set.c src/camera/camera.c
GCC_HOT += src/draw/motion.c src/draw/helpers.c src/draw/light.c src/draw/texture_anim.c src/draw/lines.c
# particle_draw_all divides once for each particle, twice where its depth
# moves, and calls njCalcPoint, and runs FSCA up to twice, for the sine and
# cosine of each of its two turns
GCC_HOT += src/effect/particle.c
GCC_HOT += src/player/player.c
GCC_HOT += $(filter-out src/collision/dat_8c0d1c48.c,$(wildcard src/collision/*.c))
GCC_HOT += engine/dc/turn.c engine/dc/xmtrx.c engine/dc/line.c engine/dc/unfused.c engine/dc/direct_points.c
GCC_HOT += engine/dc/pace.c
GCC_HOT += $(filter-out sdk/ninja/njCnkCompile.c sdk/ninja/njCnkCompileSize.c sdk/ninja/njCnkTableS.c \
	sdk/ninja/njCnkEasyBumpLight.c sdk/ninja/njCnkSimpleBumpLight.c,$(wildcard sdk/ninja/njCnk*.c))
GCC_HOT += $(wildcard sdk/ninja/njCalc*.c) $(wildcard sdk/ninja/njDraw*.c)
GCC_HOT += sdk/ninja/njDirectClipLit.c sdk/ninja/njDirectClipD8.c
GCC_HOT += sdk/ninja/kmvertex_kamui_lib.c sdk/ninja/njkm.c sdk/ninja/njTexture.c sdk/ninja/njMotSrc.c
GCC_HOT += sdk/ninja/njLtSrcs3.c sdk/ninja/njProjectScreen.c sdk/ninja/njCheckBBox.c sdk/ninja/njClipZ.c
GCC_HOT += sdk/ninja/njControl.c sdk/ninja/njMultiMatrix.c sdk/ninja/njInvertMatrix.c
GCC_HOT += sdk/ninja/njPushMatrix.c sdk/ninja/njPushMatrixEx.c sdk/ninja/njPopMatrix.c sdk/ninja/njPopMatrixEx.c
GCC_HOT += sdk/ninja/njRotateX.c sdk/ninja/njRotateY.c sdk/ninja/njRotateZ.c
GCC_HOT += sdk/ninja/njRotateXYZ.c sdk/ninja/njRotateZXY.c
GCC_HOT += sdk/ninja/njTranslate.c sdk/ninja/njTranslateV.c sdk/ninja/njTranslateEx.c
GCC_HOT += sdk/ninja/njScale.c sdk/ninja/njScaleV.c sdk/ninja/njScaleEx.c
GCC_HOT += sdk/runtime/memcpy.c sdk/runtime/memset.c
GCC_HOT += sdk/sofdec/adx_dcd3.c
# GCC_NOOPT, the sources GCC compiles at -O0: sdk/backup/rfiber.c holds
# non-volatile locals across setjmp/longjmp, which an optimizing compile may
# keep in registers. Other sources SHC builds at -optimize=0 (the rest of
# sdk/backup/, sdk/middleware/rnv2*, src/camera/mode_leave.c, debug_draw.c,
# model_burst.c) are safe at -Os
GCC_NOOPT := sdk/backup/rfiber.c
# $(call gcc_optimize,SOURCE) is SOURCE's level: -O0 for GCC_NOOPT's, -O2 for
# GCC_HOT's, and -Os for the rest, whose smaller code leaves the images the
# most room in retail's memory map
gcc_optimize = $(if $(filter $(GCC_NOOPT),$1),-O0,$(if $(filter $(GCC_HOT),$1),-O2,-Os))
# GCCFLAGS, GCC's flags for the tree's C, which dc.mk's gcc_flags follows
# with a source's level. Two kinds of object take them: game C, whose
# objects join each image's link-time compile, and the sources of GCC_DATA
# below, whose objects stay out of it. SH4ZAM's archive is a third, under
# flags of its own
GCCFLAGS = $(GCC_TARGET) $(GCC_ZEROS_IN_DATA) $(GCC_AS_SHC) $(GCC_LAYOUT) $(GCC_WARNINGS)
# GCC_SH4ZAM_FLAGS, SH4ZAM's archive's flags, which take neither of the
# tree's sets: SHC never compiled the library, and its types keep the layout
# their headers declare. A warning on its sources' lines fails as on a
# game source's. Its C, complex and matrix math, compiles at -O2, as the hot
# set's does, under -ffast-math -ffp-contract=fast -mno-ieee: GCC takes its
# floats as finite, fuses products into sums by FMAC, keeps negated compares
# to a single FCMP/GT, and places each function and datum in its own section
# so linkers can place its sections independently. The link-time compile takes the archive's
# members as they are, and compiles none of them. The inline functions of
# SH4ZAM's headers compile in game C, under game C's flags. Its C takes assert,
# memmove, INFINITY and isinf from the SDK's headers, which define each for GCC
# alone (PORTS.md#sh4zam-and-the-runtime)
GCC_SH4ZAM_FLAGS = $(GCC_TARGET) -O2 -ffunction-sections -fdata-sections -ffast-math -ffp-contract=fast -mno-ieee \
	$(GCC_ZEROS_IN_DATA) $(GCC_WARNINGS) -Isdk/include
# GCC_LTO, which each C object make dc compiles takes, unless GCC_DATA or
# GCC_UNFUSED lists its source, or dc.mk passes -fno-lto for a C translation
# unit whose split assembly file is nonempty (which also stays outside LTO
# type-mismatch diagnostics): the object holds GCC's intermediate code
# beside its own code. Each image's census compiles that code whole
# (PORTS.md#link-time-optimization), and make dc-check sums the object
# without it. A split source's file-scope asm includes its bodies' text by
# a path from the root, where make runs every compile and link. GCC names
# the intermediate code's sections by a random seed, which dc.mk's
# gcc_flags gives as the source's path, so two builds in one checkout
# write one object
GCC_LTO := -flto -ffat-lto-objects
# GCC_DATA, the sources that hold a run of the disc's data alone, and the
# bank sources that a run joins, which hold data and no function: each in
# the disc's order. GCC compiles each outside the link-time compile, under
# GCC_DATA_FLAGS, so that an image keeps every datum of them, in the
# source's order within each section. Each datum still lies at its own
# alignment: a read past one's end meets the next only where GCC places no
# fill between them. The whole-program compile would drop each static that
# nothing names, and place the rest in an order of its own. A list names each
# source, a path a line: config/IMAGE/data_sources.txt where IMAGE alone
# places it, and config/data_sources.txt where several images do
GCC_DATA := $(foreach list,$(wildcard config/data_sources.txt config/*/data_sources.txt),$(file <$(list)))
# GCC_DATA_FLAGS, which a source of GCC_DATA takes in GCC_LTO's place.
# -fno-toplevel-reorder keeps each static that nothing names, which an
# optimizing compile drops otherwise, and emits each datum at its first
# definition, which each such source puts in the disc's order. Without
# -fdata-sections, the object keeps its data in one .data and its const
# data in one .rodata, and no link splits a section. That flag would give
# each datum a section named for it, and the census's relocatable link
# joins the sections of one name: STG12's static textures would lie with
# two other objects' data of that name
GCC_DATA_FLAGS := -fno-toplevel-reorder
# GCC_UNFUSED, the sources whose floats GCC rounds as the C writes them:
# each product and each sum on its own, under GCC_UNFUSED_FLAGS, which
# follow GCC_AS_SHC's contraction. Each holds a producer whose result
# decides something only where its products round apart, out of line, with
# the arithmetic it does. Its object stays out of the link-time compile,
# which would inline the producer into its callers and take their
# contraction (GCC_LTO_LINK). engine/dc/unfused.c holds polygon_normal,
# whose z is exactly 0 on a face that holds the z axis's direction, as the
# console's is, only where its two products round alike
GCC_UNFUSED := engine/dc/unfused.c
GCC_UNFUSED_FLAGS := -ffunction-sections -fdata-sections -fno-fast-math -ffp-contract=off
# $(call gcc_link_time,SOURCE) is SOURCE's flags for the link-time compile:
# GCC_LTO, which takes its object in, or for a source of GCC_DATA,
# GCC_DATA_FLAGS, and for one of GCC_UNFUSED, GCC_UNFUSED_FLAGS, which keep
# it out
gcc_link_time = $(if $(filter $(GCC_DATA),$1),$(GCC_DATA_FLAGS),$(if $(filter \
	$(GCC_UNFUSED),$1),$(GCC_UNFUSED_FLAGS),$(GCC_LTO)))
# GCC_LTO_LINK, that compile's flags. The intermediate code carries options
# of each object's compile, which GCC merges by its own rules where objects
# differ, and which a flag on this line may override. Inlining across
# objects puts one object's code in another's function. So the image's code
# is promised no object's own flags, its float contraction among them: an
# expression that must keep its own flags lies in an object this compile
# doesn't take, as GCC_UNFUSED's do. GCC takes these from the command line
# alone: balanced LTO partitions for cross-TU register allocation (-fipa-ra)
# and constant-pool sharing, each function and each datum in a section of its
# own, which a link places by name, and the zeros in data, as GCC_ZEROS_IN_DATA
# keeps them. The level gives the whole program's passes, as inlining across
# objects, and the code holds no DWARF.
#
# GCC also runs passes over the whole program, and one of them folds
# arithmetic: where a function passes on an argument times a constant and
# every caller gives it a constant, GCC computes the product as it
# compiles. The line takes GCC_AS_SHC, so that those passes run under the
# flags each game object's compile takes. The line's -m options are
# GCC_TARGET's, so the code is for the target each object's is, and
# GCC_AS_SHC's -mno-ieee. GNU as assembles the code under GAS_CHECKS, as it
# assembles each object's. -fuse-linker-plugin fails the compile in a
# toolchain that holds no plugin for the linker, through which the linker
# tells GCC which names the other inputs take. -Werror fails it on a warning
# of GCC's, as GCC_WARNINGS fails each object's compile, a declaration of a
# name with another type than its definition's among them
# (-Wlto-type-mismatch)
# DC_LTO_JOBS is jobserver, the default, or a count of the link's LTO
# workers. Under jobserver, dc.mk runs the link as a recursive recipe, and
# GCC 16 takes its workers from make's jobserver even with -flto=1. One
# worker is the fallback where make runs serially or has no jobserver. A
# count is the link's own: dc.mk clears MAKEFLAGS, so GCC sees no jobserver,
# and DC_LTO_JOBS=1 links with one worker under any -j
DC_LTO_JOBS ?= jobserver
GCC_LTO_WORKERS = $(if $(filter jobserver,$(DC_LTO_JOBS)),1,$(DC_LTO_JOBS))
GCC_LTO_LINK = $(filter -m%,$(GCC_TARGET)) -O2 -flto=$(GCC_LTO_WORKERS) -flto-partition=balanced -fuse-linker-plugin \
	-ffunction-sections -fdata-sections $(GCC_ZEROS_IN_DATA) $(GCC_AS_SHC) $(GAS_CHECKS:%=-Wa,%) -Werror -g0
# GCC_WRAPPED, the routines of libgcc.a whose calls that compile's link
# binds to a wrapper, by ld's --wrap: GCC's code divides a 32-bit integer
# by a call of __sdivsi3_i4i or __udivsi3_i4i, and engine/dc/divide.s's
# wrapper of each gives 0 for a divisor of 0, as SHC's runtime does, where
# libgcc's routine takes an address error (PORTS.md#shcs-c-under-gcc). A
# link that takes libgcc.a takes the wrappers' archive, dc.mk's
# DC_DIVIDE_LIB, ahead of it, and one that takes neither leaves each call
# to the link that does
GCC_WRAPPED := __sdivsi3_i4i __udivsi3_i4i
GCC_LTO_LINK += $(GCC_WRAPPED:%=-Wl,--wrap=%)

# CONTRACTS, the findings of tools/tags.py --abi that a contract answers,
# each as SOURCE:NAME:KEY: the source, the function as C spells it, and the
# finding's key, the register it reads or changes, FPSCR's bit, or abi for
# a .src function whose @asm tag is abi. --abi fails on each finding no row
# names. The reason beside each says how the function's GCC callers meet
# its contract, or that no GCC code calls it (PORTS.md#inline-assembly).
# $(call contracts,SOURCE) is SOURCE's NAME:KEY pairs, which dc.mk hands
# --abi.
#
# longjmp returns to no caller. It goes on past the setjmp that filled env,
# on that setjmp's stack, or in a new fiber's entry on the fiber's own
# stack, as buFbrCreateFiber writes its context. Its GCC callers, rfiber.c's,
# take setjmp as returning twice, so they keep what lives across it in
# their frames
CONTRACTS := sdk/runtime/longjmp.src:longjmp:abi
# quick_strcpy1 pops the R3 and R4 its two ways in pushed: __quick_strcpy,
# which SHC's code alone calls, and _slow_strcpy's jump. machine.h's strcpy
# calls _slow_strcpy by an asm that passes s1 in R0 and s2 in R1, and takes
# R0, R1, PR and T as changed. quick_strcpy1 keeps every other register
CONTRACTS += sdk/runtime/__q_scpy.src:quick_strcpy1:abi
# No GCC code calls these. syIntInit and syChainDeleteHandler store
# syIntBrkRteRte's address in the vector table, through which the masters
# call it with an event's code in R4, and it leaves the event itself.
# syIntInit stores the masters' addresses for the stubs it copies to VBR,
# which the processor enters
CONTRACTS += sdk/shinobi/syIntChkIsr.src:syIntBrkRteRte:abi sdk/shinobi/syIntIsr.src:syIntMasterISR:abi \
	sdk/shinobi/syIntIsr.src:syIntMasterISR_2:abi
# Each multi-light vertex body's FIPR of a directional light's direction
# and the normal takes FR7 times the 0 FLDI0 has put in FR11. No caller
# passes an argument there, under SHC's convention or GCC's. Where a
# directional light is a vertex's first light that is on, its FIPR takes
# the FR7 the vertex before left: 0 or a squared distance to a point light
# in the four easy bodies without D8, and that vertex's screen y in the
# other eight. A call's first vertex takes the FR7 the call before left,
# and a list's first call what the drawing before the list left, since
# njCnkEasyMultiVlist and njCnkSimpleMultiVlist compute no float. Every
# other such FIPR takes the body's own 0 or squared distance. A finite FR7
# adds nothing. The screen y of a vertex at a z of 0 is infinite or a NaN,
# as an FR7 the drawing left may be, and then the dot product is a NaN,
# which fails the FCMP/GT that tests it for less than 0: the vertex takes
# no light from that light, as on the console
CONTRACTS += $(foreach f,EasyMultiVertexVN EasyMultiVertexVND8 EasyMultiVertexVND8DepthQueue \
	EasyMultiVertexVNDepthQueue EasyMultiVertexVNNF EasyMultiVertexVNNFDepthQueue SimpleMultiVertexVN \
	SimpleMultiVertexVND8 SimpleMultiVertexVND8DepthQueue SimpleMultiVertexVNDepthQueue SimpleMultiVertexVNNF \
	SimpleMultiVertexVNNFDepthQueue,sdk/ninja/njCnk$f.c:njCnk$f:FR7)
# Each 3D drawer's pair store writes a register that its calls may change,
# under SHC's convention as under GCC's: FR5 as the last word of a polygon's
# vertex, and FR7 as a textured vertex's offset color. The shipped code
# writes either as its callees leave it, and each colors the picture alone
CONTRACTS += $(foreach f,njDrawPolygon3DEx njDrawPolygon3DExSetData,sdk/ninja/njDrawPolygon3.c:$f:FR5) \
	$(foreach f,njDrawTexture3DEx njDrawTexture3DExSetData,sdk/ninja/njDrawTexture3.c:$f:FR7)
# cmSwitchContext saves and restores no FPU register. Its three contexts,
# network_vblank's and the PPP and TCP/IP daemons', all run inside the
# vertical-blank interrupt, whose master saves the interrupted code's FPU
# registers, FPSCR and FPUL (syIntIsr.src). No frame of the three holds a
# float at a switch. network_vblank, syChain.c's chain that calls it, and
# the daemons' loops hold integers. The network, ACCESS and modem libraries
# compute floats only in
# uart_set_baud and scif_set_baud, and neither reaches a switch
CONTRACTS += sdk/network/cmswitch.src:cmSwitchContext:abi
contracts = $(patsubst $1:%,%,$(filter $1:%,$(CONTRACTS)))
