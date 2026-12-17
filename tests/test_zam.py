"""SH4ZAM as the game and its SDK take it. The port's floats may differ from the console's
(PORTS.md#floats), so each test holds a float near a reference, never to its bits, and holds exactly what
must not change: XMTRX where Ninja leaves it, the registers GCC's calls keep, FPSCR.SZ, the words a call may not store
to, and integers. A body that hands SH4ZAM a caller's matrix as its own type, which aligns to 8, traps in a build
without NDEBUG on one that lies off 8, and GCC warns of a structure that would hold a matrix off 8.

With an SH-4 toolchain, the tests compile Ninja's sources as make dc does, link each object with SH4ZAM's SH-4 back end
where it calls it out of line, and run GCC's code in tests/sh4.py beside references written from the image's
instructions. Both use round toward zero and tests/kernels/console.c's model of the SH-4 vector instructions. CalcPoints
exercises the linked batch, which a null matrix takes, and the walk of a matrix in memory, and the batch that GCC's
link-time compile inlines, each with points that overlap their results. Helpers runs njInnerProduct's and njRotateZXY's
non-matching sides. CalcVector runs njCalcVector's for a matrix in memory. Order runs the motion interpolators, the
blends, njAng2Quat and njCollisionCheckBC near the image's sums, each callee a stub that runs its shipped arithmetic,
but njCheckBBox, which passes, and the bounds it would test. ImageCode runs no reference: with orig/1ST_READ.BIN, it
runs the image's own njQuaternionEx, njUnitMatrix and each function HELPERS lists beside GCC's code of them, which it
compiles as make dc does. RuntimeCopies runs the C runtime's memset and memcpy, and checks each byte they leave, each
line memset claims, and which copy memcpy takes. ScalarCopies runs njMemCopy, njMemCopy2 and njMemCopy4, and checks
which copy each takes, and the stores of one outside system RAM. Headers compiles zam.h under another FPU model, and
runs math.h's isinf. Compare runs C's negated float compares, as !(a > b), each run within its own code, and a test of
order alone, which calls libgcc. Unfused runs engine/dc/unfused.c's polygon_normal on a face whose normal's z is 0, on
two faces tilted a little either way from it and on White Jungle's ground, and reads GCC_UNFUSED as make does and
polygon_normal in make dc-images' link."""

import ctypes
from itertools import product
import math
import random
import re
import struct
import subprocess
import tempfile
import typing
import unittest
from fractions import Fraction
from pathlib import Path

import sh4
import split
from support import ROOT, SH4ZAM, SH_ELF, compile_host, gcc_flags, original_image

# functions that hand SH4ZAM a matrix a caller passes, as an shz_mat4x4_t, which aligns to 8, and assert that it lies
# on 8: ninja_zam.h's helpers of njCalcPoint and njTranslate, which BOUNDARIES compiles into a function each, and
# MATRIX's matrix_get
BOUNDARIES = '''\
#include <ninja.h>

void calc_point(NJS_MATRIX *m, NJS_POINT3 *p)
{
    njCalcPoint(m, p, p);
}

void translate(NJS_MATRIX *m, NJS_VECTOR *v)
{
    njTranslateV(m, v);
}
'''
# declarations that hold an NJS_MATRIX, each with what GCC says of it under -fpack-struct=4, which aligns a member to
# 4 at most, or None where GCC says nothing: a matrix 4 past a boundary, one that starts a structure of 4's
# alignment, an array of them, a union's, one that #pragma pack(8) wraps, and a pointer to one. Then NJS_LIGHT, which
# holds a matrix under pack(8), 4 past a boundary, and at the start of a structure of 4's alignment
HOLDERS = (
    ('struct off {\n    int word;\n    NJS_MATRIX matrix;\n};\n',
     "'matrix' offset 4 in 'struct off' isn't aligned to 8"),
    ('struct under {\n    NJS_MATRIX matrix;\n    int word;\n};\n', "alignment 4 of 'struct under' is less than 8"),
    ('struct rows {\n    int word;\n    NJS_MATRIX matrices[2];\n};\n',
     "'matrices' offset 4 in 'struct rows' isn't aligned to 8"),
    ('union either {\n    NJS_MATRIX matrix;\n    int word;\n};\n', "alignment 4 of 'union either' is less than 8"),
    ('#pragma pack(push, 8)\nstruct wrapped {\n    int word;\n    NJS_MATRIX matrix;\n};\n#pragma pack(pop)\n', None),
    ('struct points {\n    int word;\n    NJS_MATRIX *matrix;\n};\n', None),
    ('struct lit {\n    int word;\n    NJS_LIGHT light;\n};\n', "'light' offset 4 in 'struct lit' isn't aligned to 8"),
    ('struct first {\n    NJS_LIGHT light;\n    int word;\n};\n', "alignment 4 of 'struct first' is less than 8"),
)
# the flag of make dc's that the compile tests leave out: their build holds the assertions, which traps
SHIPPING = '-DNDEBUG'
# the split source whose matrix_get hands SH4ZAM a caller's matrix
MATRIX = 'src/system/matrix.c'
# the levels make dc compiles a source at
LEVELS = ('-Os', '-O2')
# the motion sources Order runs, and the keyed interpolators and blends of each it checks against the shipped sums
MOTION = {
    'sdk/ninja/njCameraMotion.c': ('linear_angle', 'linear_vector', 'overhauser_vector'),
    'sdk/ninja/njCnkMotSrc.c': (
        'njCnkLinearMotionQ', 'njCnkLinearMotionF', 'njCnkLinearMotionA', 'njCnkOverhauserMotionF',
        'njCnkOverhauserMotionA', 'njCnkBezierMotionF', 'njCnkBezierMotionA', 'njCnkLinearMotionAOld',
        'njCnkBezierMotionAOld'),
    'sdk/ninja/njCnkMotLinkSrc.c': (
        'njCnkLinearMotLinkF', 'njCnkLinearMotLinkA', 'njAng2Quat', 'njCnkOverhauserMotLinkF',
        'njCnkOverhauserMotLinkA', 'njCnkBezierMotLinkF', 'njCnkBezierMotLinkA', 'njCnkLinearMotLinkQ',
        'njCnkLinearIntF', 'njCnkLinearIntQ', 'njCnkLinearIntA', 'njCnkHermiteIntF', 'njCnkHermiteIntA',
        'njCnkLinearMotLinkAOld', 'njCnkLinearIntAOld', 'njCnkBezierMotLinkAOld'),
}
# how far a motion interpolator's float may land from the shipped sum's, as a fraction of the largest magnitude it
# reads, and how many units an angle may
MOTION_NEAR = 2 ** -12
ANGLE_NEAR = 2
# where a helper's run puts its vectors, the stack R15 starts at, and the bytes below it a call may store to
V1, V2, STACK = 0x1000, 0x2000, 0x8000
CALL_STACK = range(STACK - 1024, STACK)
# a v1 and a v2 whose FIPR gives another sum where the operands swap places, as bits. The shipped FIPR FV4,FV0 takes v2
# as FVm and v1 as FVn, for 0x462e10ea, where v1 first gives 0x462e10e9. Either is near
ORDERED = ((0x4204181a, 0x42372e1b, 0x428a12b9), (0x41d48132, 0x4299cd20, 0x42c34c50))
# njRotateZXY's turns, in the shipped body's order: for each, the index of its angle in (angx, angy, angz), and the
# two rows of XMTRX it replaces, each with the turn's row that FTRV multiplies by XMTRX, from FSCA's sine and cosine
# as bits. A turn's FNEG of a sine of 0 gives -0
TURNS = (
    (1, ((0, lambda sin, cos: [cos, 0, sin ^ sh4.SIGN, 0]), (2, lambda sin, cos: [sin, 0, cos, 0]))),
    (0, ((1, lambda sin, cos: [0, cos, sin, 0]), (2, lambda sin, cos: [0, sin ^ sh4.SIGN, cos, 0]))),
    (2, ((0, lambda sin, cos: [cos, sin, 0, 0]), (1, lambda sin, cos: [sin ^ sh4.SIGN, cos, 0, 0]))),
)
# the angles whose FSCA results are exact, or that the turns' tests of 0 tell apart
ANGLES = (0, 0x4000, 0x8000, 0xc000, 0x10000, 1, 0xffff, 0xffffffff)
# the random cases each helper runs at each level
CASES = 300
# floats as bits that a FIPR treats apart from an ordinary one: an infinity, the SH-4's one NaN, and a float whose
# product with itself lies below the least normal, which DN flushes to a zero of the product's sign
INFINITE, NAN, TINY = 0x7f800000, 0x7fbfffff, 0x19000000
# where Order links a source's object, puts the names a stub stands for, 16 bytes apart, and the other names the
# object takes, 256 bytes apart. A call returns to RETURN, and a run stops past STEPS instructions
TEXT, STUBS, DATA, RETURN, STEPS = 0x0c800000, 0x0c900000, 0x0ca00000, 0xfffffff0, 200000
# where Order puts a call's keys or values, its output, and njCollisionCheckBC's box and capsule
KEYS, OUT, BOX, CAPSULE = 0x10000, 0x11000, 0x12000, 0x13000
# the words OUT holds before a call, which a word the call leaves keeps
UNSET = 0xdeadbeef
# the random cases each fused function runs at each level, and njCollisionCheckBC, which runs longer, at -Os
SUMS, COLLISIONS = 100, 60
# floats as bits: the constants the fused functions take, and 0.025F, njDistanceP2P's and njCollisionCheckBC's
# tolerance
ZERO, ONE, HALF, QUARTER, TWO, THREE = 0, 0x3f800000, 0x3f000000, 0x3e800000, 0x40000000, 0x40400000
ONE_AND_HALF, TWO_AND_HALF, THIRD, TOLERANCE = 0x3fc00000, 0x40200000, 0x3eaaaa3b, 0x3ccccccd
# half a turn and a turn of Ninja's angles, as floats' bits and as integers
HALF_TURN_F, TURN_F, HALF_TURN, TURN = 0x47000000, 0x47800000, 0x8000, 0x10000
# the size of a struct nj_motion_info, and the offset of its frame
MOTION_INFO, FRAME = 28, 12
# njCollisionCheckBC's box faces, each by its corners in turn, and the face across each face's edge from its corner
# k to the next
CORNERS = ((0, 1, 2, 3), (4, 7, 6, 5), (0, 3, 7, 4), (2, 1, 5, 6), (0, 4, 5, 1), (3, 2, 6, 7))
ACROSS = ((4, 3, 5, 2), (2, 5, 3, 4), (0, 5, 1, 4), (0, 4, 1, 5), (2, 1, 3, 0), (0, 3, 1, 2))
# sdk/runtime's memset and memcpy, the bytes from which memset sets by shz_memset8, the fills RuntimeCopies sets,
# and the byte it puts around each block. none of them is CLAIMED
SET, COPY, SET_PAIRS_FROM = 'sdk/runtime/memset.c', 'sdk/runtime/memcpy.c', 12
FILLS, SENTINEL = (0, 0x5a, 0xff), 0xc3
# where RuntimeCopies sets and copies: a block in system RAM, on 32 bytes, which nothing of a link takes, one in
# area 1, outside system RAM, and the store queues', in P4
BLOCK, VIDEO, STORE_QUEUES = 0x0cb00000, 0x05000000, 0xe0000000
# sdk/ninja/njMemScalar.c's copies, each with its element's width in bytes, and Holly's palette, in area 0: through
# P2, where njSetPaletteData has njMemCopy4 write it, and through P0, where njGetPaletteData has it read
SCALAR, SCALAR_WIDTHS = 'sdk/ninja/njMemScalar.c', {'njMemCopy': 1, 'njMemCopy2': 2, 'njMemCopy4': 4}
PALETTE_P2, PALETTE_P0 = 0xa05f9000, 0x005f9000
# the console's executable, where it loads, the table that places each source's code and data there, and the one
# that names the addresses of its functions and data
SHIPPED, LOADED, SPLITS = 'orig/1ST_READ.BIN', 0x8c010000, 'config/1st_read/splits.txt'
SYMBOLS = 'config/1st_read/symbols.txt'
# the rows of SPLITS whose bytes the image's njQuaternionEx and njUnitMatrix run or read: their code, the runtime's
# block move, which njQuaternionEx's initializer calls, the constant matrix that it copies, and _nj_unit_matrix_
PLACED = (('sdk/ninja/njQuaternionEx.c', 'PSG'), ('sdk/runtime/__q_fmvn.src', 'P'),
          ('sdk/ninja/njUnitMatrix.c', 'PSG'), ('sdk/ninja/njQuaternionEx.c', 'CSG'),
          ('sdk/ninja/njGlobalMatrix.c', 'DSG32'))
QUATERNION, UNIT_MATRIX = 'sdk/ninja/njQuaternionEx.c', 'sdk/ninja/njUnitMatrix.c'
# the rows of SPLITS that hold the globals of Ninja's that the helpers' image code reads: the matrix stack's, and
# _nj_matrix_flag_
GLOBALS = (('sdk/ninja/njGlobal.c', 'BSG'), ('sdk/ninja/njGlobalMotion.c', 'BSG'))
# the random quaternions ImageCode runs at each level, beside its edges
QUATERNIONS = 200
# the matrix stack njPushMatrix's cases take: where its slots start, on 32 bytes as njInitMatrix asks, and its room
SLOTS, STACK_ROOM = 0x4000, 4
# the cases of finite floats ImageCode runs of each helper's function, beside its edges, and the words of UNSET on either side
# of each run of words a case puts in memory, which a call that keeps the image's bits leaves as the image's code does
HELPER_CASES, GUARD = 32, 2
# floats as bits at the edges of the helpers' arithmetic: either zero, a denormal, which DN reads as 0, 1, and 2^125,
# whose square overflows. NONFINITE adds each infinity and the SH-4's one NaN
FLOAT_EDGES = (0, sh4.SIGN, 0x00000001, ONE, 0x7e000000)
NONFINITE = (INFINITE, INFINITE | sh4.SIGN, NAN)
# quaternions' real parts at the edges of njQuaternionEx's tests: 0 and -0; 1, -1 and their neighbours, whose
# squares lie at, under and over 1; denormals, which DN reads as 0; 2^-64, whose square flushes to 0, and 2^-63,
# whose square is the least normal; and 2^64 and the largest float, whose squares round down to the largest
EDGES = (0, sh4.SIGN, ONE, ONE | sh4.SIGN, 0x3f7fffff, 0x3f800001, 0xbf7fffff, 0xbf800001, 0x00000001, 0x807fffff,
         0x1f800000, 0x9f800000, 0x20000000, 0x5f800000, sh4.LARGEST, 0x3f3504f3, HALF)


class Trapped(Exception):
    """A run's TRAPA, which a false assertion runs in a build without NDEBUG, as sdk/include/assert.h spells it."""


class AddressError(Exception):
    """A run's FMOV of a pair of floats to or from memory off 8, which takes the SH-4's address error."""


def misjudged(code, image, names, functions, console=None):
    """What to do for each of functions, C names, each of a matrix and another pointer, whose run in tests/sh4.py
    traps other than where its matrix lies off 8, or that names, as linked() gives them with code and image, lacks.
    Each runs with the matrix at V2 and the other pointer at V1, then with either 4 past it: it must trap with the
    matrix off 8 alone. console gives the runs FSCA, FIPR and FTRV."""
    found = []
    for name in functions:
        if name not in names:
            found.append(f'no {name} is defined: name in tests/test_zam.py the function that hands SH4ZAM the matrix '
                         'now')
            continue
        for matrix, other in ((V2, V1), (V2 + 4, V1), (V2, V1 + 4)):
            machine = Machine(console)
            machine.code, machine.memory = code, dict(image)
            machine.r[15] = STACK
            try:
                machine.run(names[name], (matrix, other))
                trapped = False
            except Trapped:
                trapped = True
            if trapped and not matrix % 8:
                found.append(f'{name} traps with its matrix at {matrix:#x}, on 8, and the other pointer at '
                             f'{other:#x}: assert((uintptr_t)m % 8 == 0) of the matrix alone')
            elif matrix % 8 and not trapped:
                found.append(f"{name} hands SH4ZAM a caller's matrix as an shz_mat4x4_t, which aligns to 8, and runs "
                             f'no trap with it at {matrix:#x}, off 8: assert((uintptr_t)m % 8 == 0) ahead of the cast')
    return found


def gcc(*argv, archive=False):
    """GCC's run of argv from the root, as the completed process: under the flags make dc gives a source of the SDK at
    -Os, config/gcc.mk's but SHIPPING, with SH4ZAM's headers where SH4ZAM names them. With archive, under those it
    gives SH4ZAM's archive instead, GCC_SH4ZAM_FLAGS, SHIPPING among them."""
    if archive:
        flags = gcc_flags(SH_ELF, 'GCC_SH4ZAM_FLAGS')
    else:
        flags = [*(flag for flag in gcc_flags(SH_ELF) if flag != SHIPPING), '-Os', '-Isdk/include']
    return subprocess.run([str(SH_ELF / 'bin/sh-elf-gcc'), *flags, '-isystem', str(SH4ZAM / 'include'), *argv],
                          cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)


class Alignment(unittest.TestCase):
    def setUp(self):
        toolchain()

    @staticmethod
    def console(scratch):
        """console.c's model, built in scratch."""
        library = Path(scratch) / 'console.so'
        compile_console(library)
        return Console(library)

    def test_a_build_without_ndebug_traps_where_a_caller_hands_sh4zam_a_matrix_off_8(self):
        # an NJS_MATRIX aligns to 8 in a build of the non-matching code, as an shz_mat4x4_t does, and ninja.h says
        # what keeps one there. each function that casts a caller's matrix to SH4ZAM's type asserts it
        with tempfile.TemporaryDirectory() as scratch:
            boundaries = Path(scratch) / 'boundaries.c'
            boundaries.write_text(BOUNDARIES)
            obj = boundaries.with_suffix('.o')
            compiled = gcc('-c', '-o', str(obj), str(boundaries))
            self.assertEqual(compiled.returncode, 0, compiled.stdout)
            self.assertEqual(misjudged(*linked(obj, {}), ['calc_point', 'translate'], self.console(scratch)), [])

    def test_matrix_get_traps_where_its_matrix_lies_off_8(self):
        # src/system/matrix.c hands its caller's matrix to SH4ZAM's store of XMTRX by pairs. make dc compiles the C
        # that tools/split.py splits from its inline bodies, at its route's include directories
        with tempfile.TemporaryDirectory() as scratch:
            split_c = Path(scratch) / 'matrix.c'
            c, _ = split.split(MATRIX, (ROOT / MATRIX).read_text('latin-1'), str(split_c.with_name('matrix_inline.s')))
            split_c.write_text('\n'.join(c), 'latin-1')
            obj = split_c.with_suffix('.o')
            compiled = gcc('-c', '-Isrc', '-Imodules', '-I.', '-o', str(obj), str(split_c))
            self.assertEqual(compiled.returncode, 0, compiled.stdout)
            self.assertEqual(misjudged(*linked(obj, {}), ['matrix_get'], self.console(scratch)), [])

    def test_gcc_warns_of_a_structure_that_holds_a_matrix_off_8(self):
        # -fpack-struct=4 would put a structure's matrix on 4, and a body handed its address would give SH4ZAM a
        # matrix off 8. ninja.h has GCC warn of the structure, and a build that takes -Werror fails on the warning
        with tempfile.TemporaryDirectory() as scratch:
            holder = Path(scratch) / 'holder.c'
            for text, said in HOLDERS:
                holder.write_text(f'#include <ninja.h>\n\n{text}')
                compiled = gcc('-fsyntax-only', str(holder))
                if said is None:
                    self.assertEqual(compiled.returncode, 0, compiled.stdout)
                else:
                    self.assertIn(f'error: {said} [-Werror=if-not-aligned]', compiled.stdout, text)


class Headers(unittest.TestCase):
    """sdk/include's headers for SH4ZAM under make dc's flags: zam.h's check of GCC's FPU model, and math.h's isinf,
    which SH4ZAM's complex math reads, under game C's flags and under the archive's -ffast-math."""

    def setUp(self):
        toolchain()

    def test_zam_h_fails_a_compile_whose_double_is_not_a_float(self):
        # -m4-single takes SH4ZAM's SH-4 back end too, but with a double of 8 bytes, where SHC's -fpu=single and the
        # runtime's declarations take one of 4
        with tempfile.TemporaryDirectory() as scratch:
            probe = Path(scratch) / 'probe.c'
            probe.write_text('#include <zam.h>\n')
            compiled = gcc('-fsyntax-only', str(probe))
            self.assertEqual((compiled.returncode, compiled.stdout), (0, ''))
            compiled = gcc('-m4-single', '-fsyntax-only', str(probe))
            self.assertNotEqual(compiled.returncode, 0)
            self.assertIn('-m4-single-only', compiled.stdout)

    def test_isinf_holds_for_each_infinity_alone(self):
        # SH4ZAM's archive compiles its complex math under -ffast-math, which folds GCC's __builtin_isinf to 0, so
        # isinf must read the float's bits. Game C's inline copies of it compile under game C's flags
        with tempfile.TemporaryDirectory() as scratch:
            probe = Path(scratch) / 'probe.c'
            probe.write_text('#include <math.h>\n\nint probe(float x)\n{\n    return isinf(x);\n}\n')
            obj = probe.with_suffix('.o')
            for archive in (False, True):
                compiled = gcc('-c', '-o', str(obj), str(probe), archive=archive)
                self.assertEqual(compiled.returncode, 0, compiled.stdout)
                code, image, names = linked(obj, {})
                for word in (INFINITE, INFINITE | sh4.SIGN, sh4.LARGEST, sh4.LARGEST | sh4.SIGN, ZERO, sh4.SIGN, ONE,
                             NAN, NAN | sh4.SIGN):
                    with self.subTest(archive=archive, word=f'{word:#010x}'):
                        machine = Machine(None)
                        machine.code, machine.memory = code, dict(image)
                        machine.r[15] = STACK
                        self.assertEqual(machine.run(names['probe'], floats=(word,)),
                                         int(word & sh4.MAGNITUDE == INFINITE))


# C's negated compares of two floats under make dc's -ffast-math -mno-ieee:
# by name, the C, the FCMP/GTs and FCMP/EQs stock GCC compiles each to, and
# C's result for finite host floats a and b. Under -ffinite-math-only and
# -mno-ieee every negated order compare compiles to a single FCMP/GT and calls
# no libgcc __unordsf2.
NEGATED = {
    'not_greater': ('!(a > b)', 1, 0, lambda a, b: not a > b),
    'not_less': ('!(a < b)', 1, 0, lambda a, b: not a < b),
    'not_at_least': ('!(a >= b)', 1, 0, lambda a, b: not a >= b),
    'not_at_most': ('!(a <= b)', 1, 0, lambda a, b: not a <= b),
    'not_positive': ('!(a > 0.0F)', 1, 0, lambda a, b: not a > 0.0),
    'not_below_one': ('!(a < 1.0F)', 1, 0, lambda a, b: not a < 1.0),
}
# each form as a value, a branch and a select of one of two integers
SHAPES = """int value_{name}(Float a, Float b)
{{
    return {c};
}}

int branch_{name}(Float a, Float b)
{{
    if ({c}) {{
        return 7;
    }}
    return 3;
}}

int select_{name}(Float a, Float b, int x, int y)
{{
    return {c} ? x : y;
}}
"""
# what a shape returns where its form holds, and where it doesn't, and the two integers a select takes
HELD, FAILED, CHOICES = {'value': 1, 'branch': 7, 'select': 5}, {'value': 0, 'branch': 3, 'select': 9}, (5, 9)
# a function that passes C's !(a > b) on to another, which GCC compiles as a jump to it: the first holds no JSR, and
# its runs reach the second's code
PASSED_ON = """int value_not_greater(Float a, Float b) __attribute__((noinline));

int passed_on(Float a, Float b)
{
    return value_not_greater(a, b);
}

int value_not_greater(Float a, Float b)
{
    return !(a > b);
}
"""
# under -fno-fast-math, a test of two floats' order alone compiles to a call of libgcc's __unordsf2, and C's quiet
# less compiles to FCMP/GT under -fno-trapping-math and to __unordsf2 under -ftrapping-math (where FCMP/GT would raise
# invalid on a quiet NaN)
UNORDERED = """int unordered(Float a, Float b)
{
    return __builtin_isunordered(a, b);
}

int quiet_less(Float a, Float b)
{
    return __builtin_isless(a, b);
}
"""
# the SH-4's signaling NaN, whose fraction's top bit is set
SIGNALING = 0x7fc00000
# make dc-images' link of 1ST_READ, whose polygon_normal Unfused reads, and a definition of polygon_normal in a source
LINKED = 'build/dc/images/1st_read.elf'
NORMAL_DEFINED = re.compile(r'^void polygon_normal\([^;{]*\)\s*\{', re.M)
# the source that holds make dc's polygon_normal. src/collision/polygon.c holds the matching build's, in the #else
# of its guard, so a list that named that file would leave make dc's producer fused
PRODUCER = 'engine/dc/unfused.c'
# two faces of White Jungle's ground, each a side of the prism polygon_sweep sweeps, as the sweep hands its corners to
# the producer, the same words to retail's triangle_normal and make dc's polygon_normal. A face's z products,
# uy * vx and ux * vy, are one value, which no float holds
WHITE_JUNGLE = {
    90: ((ZERO, ZERO, ZERO), (0x4140770e, 0xc08debc0, 0x42c80000), (0x4140770e, 0xc08debc0, ZERO)),
    148: ((ZERO, ZERO, ZERO), (0x410530a2, 0x414fdde0, 0x42c80000), (0x410530a2, 0x414fdde0, ZERO)),
}
# finite operands Compare runs under -ffast-math: largest floats, 1, zeros of either sign, and smallest denormals
FINITE_COMPARED_WORDS = (ZERO, sh4.SIGN, ONE, ONE | sh4.SIGN, sh4.LARGEST, sh4.LARGEST | sh4.SIGN, 0x00000001,
                         0x80000001)
# all operands including infinities and NaNs, for -fno-fast-math unordered checks
COMPARED_WORDS = (*FINITE_COMPARED_WORDS, INFINITE, INFINITE | sh4.SIGN, NAN, NAN | sh4.SIGN, SIGNALING,
                  SIGNALING | sh4.SIGN)


def own_code(code, names, name):
    """The addresses of name's own code in a linked object: from its name to the next name in the code."""
    start = names[name]
    return range(start, min((address for address in names.values() if address in code and address > start),
                            default=max(code) + 2))


class Compare(unittest.TestCase):
    """C's negated float compares, as !(a > b), under make dc's -ffast-math -mno-ieee flags, at -Os, -O2 and the hot
    set's level, as a value, a branch and a select, in Visiting's machine. Under stock GCC with -ffast-math -mno-ieee
    each compiles to a single FCMP/GT and calls nothing: each run stays in its function's own code until it returns
    and gives C's result on finite floats. Under -fno-fast-math, __builtin_isunordered and -ftrapping-math quiet less
    still call libgcc's __unordsf2."""

    def setUp(self):
        toolchain()

    def probe(self, scratch, source, level, *flags):
        """source's object at level, under make dc's flags and flags, linked as linked() links it."""
        probe = Path(scratch) / 'probe.c'
        probe.write_text('#include <sg_xpt.h>\n\n' + source)
        obj = probe.with_suffix('.o')
        compiled = gcc(level, *flags, '-c', '-o', str(obj), str(probe))
        self.assertEqual(compiled.returncode, 0, compiled.stdout)
        return linked(obj, {})

    @staticmethod
    def levels():
        """-Os, -O2 and the level make dc compiles the hot set at, as config/gcc.mk gives it for polygon.c, whose
        polygon_sweep runs a frame's most negated compares."""
        return sorted({'-Os', '-O2', *gcc_flags(SH_ELF, 'call gcc_optimize,src/collision/polygon.c')})

    @staticmethod
    def run_on(code, image, names, name, a, b, arguments=()):
        """The function at name's result for floats a and b, and each address its run reaches outside its own code."""
        machine = Visiting(None)
        machine.code, machine.memory = code, dict(image)
        machine.r[15] = STACK
        result = machine.run(names[name], arguments, floats=(a, b))
        own = own_code(code, names, name)
        return result, [pc for pc in machine.visited if pc not in own]

    @staticmethod
    def instructions(code, names, name, mnemonic):
        """The count of mnemonic in name's own code."""
        return sum(code.get(pc, ('',))[0] == mnemonic for pc in own_code(code, names, name))

    def test_gccs_negated_compares_call_nothing_and_hold_where_cs_do(self):
        source = '\n'.join(SHAPES.format(name=name, c=c) for name, (c, *_) in NEGATED.items())
        with tempfile.TemporaryDirectory() as scratch:
            for level in self.levels():
                code, image, names = self.probe(scratch, source, level)
                self.assertNotIn('__unordsf2', names)
                for (name, (_, greater, equal, holds)), shape in product(NEGATED.items(), HELD):
                    function = f'{shape}_{name}'
                    with self.subTest(level=level, function=function):
                        self.assertEqual([self.instructions(code, names, function, mnemonic)
                                          for mnemonic in ('fcmp/gt', 'fcmp/eq', 'jsr')], [greater, equal, 0])
                    for a, b in product(FINITE_COMPARED_WORDS, repeat=2):
                        with self.subTest(level=level, function=function, a=f'{a:#010x}', b=f'{b:#010x}'):
                            result, strays = self.run_on(code, image, names, function, a, b,
                                                         CHOICES if shape == 'select' else ())
                            self.assertEqual(strays, [])
                            self.assertEqual(result, (HELD if holds(host(a), host(b)) else FAILED)[shape])

    def test_a_function_that_jumps_to_another_runs_outside_its_own_code(self):
        # passed_on gives C's result, and holds no JSR: a count of the calls in its code passes it
        with tempfile.TemporaryDirectory() as scratch:
            for level in self.levels():
                with self.subTest(level=level):
                    code, image, names = self.probe(scratch, PASSED_ON, level)
                    self.assertEqual(self.instructions(code, names, 'passed_on', 'jsr'), 0)
                    result, strays = self.run_on(code, image, names, 'passed_on', ZERO, ONE)
                    self.assertEqual(result, 1)
                    self.assertIn(names['value_not_greater'], strays)

    def test_a_test_of_order_alone_calls_libgccs_unordered_compare(self):
        # under -fno-fast-math, __builtin_isunordered and -ftrapping-math quiet less run __unordsf2 in libgcc
        for flags, calling in ((('-fno-fast-math', '-fno-trapping-math'), ('unordered',)),
                               (('-fno-fast-math', '-ftrapping-math'), ('unordered', 'quiet_less'))):
            with tempfile.TemporaryDirectory() as scratch:
                for level in self.levels():
                    code, image, names = self.probe(scratch, UNORDERED, level, *flags)
                    for name, holds in (('unordered', lambda a, b: math.isnan(a) or math.isnan(b)),
                                        ('quiet_less', lambda a, b: a < b)):
                        for a, b in product(COMPARED_WORDS, repeat=2):
                            with self.subTest(flags=flags, level=level, name=name, a=f'{a:#010x}', b=f'{b:#010x}'):
                                result, strays = self.run_on(code, image, names, name, a, b)
                                self.assertEqual(result, int(holds(host(a), host(b))))
                                if name in calling:
                                    self.assertIn(names['__unordsf2'], strays)
                                else:
                                    self.assertEqual(strays, [])


class Unfused(unittest.TestCase):
    """engine/dc/unfused.c's polygon_normal as make dc compiles it, under GCC_UNFUSED_FLAGS, in tests/sh4.py: its two
    FMULs and FSUB give the normal's z as the model rounds each, exactly 0 on a face that holds the z axis's direction,
    as White Jungle's ground does, and of the tilt's sign on a face tilted a little either way from it. The same
    source under game C's flags alone fuses one product of each component, and leaves the other's rounding error in
    the z. make dc builds it so only where GCC_UNFUSED, as make reads config/gcc.mk, names the source that defines
    polygon_normal, and make dc-images' link of 1ST_READ holds the function's FMULs and FSUBs and no FMAC."""

    def setUp(self):
        toolchain()

    @staticmethod
    def face(uy):
        """A face whose corners are 0, v1 = (3, uy, 1) and v2 = (-6, -0.2, 0), so that v1 - v0 is v1 and v0 - v2 is
        (6, 0.2, 0), each exactly, and the normal's z is uy * 6 - 3 * 0.2."""
        return ((ZERO, ZERO, ZERO), (THREE, uy, ONE), (bits(-6.0), bits(-0.2), ZERO))

    def normals(self, faces):
        """polygon_normal's normal of each face, as make dc compiles it and fused, under game C's flags alone:
        {build: (its FMACs, its FMULs, [each face's normal, as words])}."""
        unfused = gcc_flags(SH_ELF, 'GCC_UNFUSED_FLAGS')
        found = {}
        with tempfile.TemporaryDirectory() as scratch:
            obj = Path(scratch) / 'unfused.o'
            for name, flags in (('unfused', unfused), ('fused', [])):
                compiled = gcc('-O2', *flags, '-Isrc', '-Imodules', '-I.', '-c', '-o', str(obj), 'engine/dc/unfused.c')
                self.assertEqual(compiled.returncode, 0, compiled.stdout)
                kinds = [mnemonic for _, mnemonic, _ in sh4.functions(SH_ELF / 'bin/sh-elf-objdump',
                                                                      obj)['polygon_normal']]
                code, image, names = linked(obj, {})
                normals = []
                for corners in faces:
                    machine = Machine(None)
                    machine.code, machine.memory = code, dict(image)
                    machine.r[15] = STACK
                    for i, corner in enumerate(corners):
                        for j, word in enumerate(corner):
                            machine.store(V1 + 16 * i + 4 * j, word)
                    machine.run(names['polygon_normal'], arguments=(V1, V1 + 16, V1 + 32, V2))
                    normals.append(machine.words(V2, 3))
                found[name] = (kinds.count('fmac'), kinds.count('fmul'), normals)
        return found

    def test_a_face_that_holds_the_z_axis_gets_a_normal_whose_z_is_0(self):
        # the z products 0.1 * 6 and 3 * 0.2 are one value, which no float holds
        found = self.normals([self.face(bits(0.1))])
        self.assertEqual(found['unfused'][:2], (0, 6))
        # x is 1 * 0.2 - 0.1 * 0, y 3 * 0 - 1 * 6, and z 0
        self.assertEqual(found['unfused'][2], [[bits(0.2), bits(-6.0), ZERO]])
        self.assertGreater(found['fused'][0], 0)
        self.assertNotEqual(found['fused'][2][0][2] & sh4.MAGNITUDE, ZERO)

    def test_a_face_tilted_a_little_either_way_gets_the_sign_of_its_rounded_products(self):
        # uy 4 floats above 0.1 or below it, so that the z products uy * 6 and 3 * 0.2 lie 3 floats of 0.6 apart, one
        # way or the other. make dc's z is the model's FMUL of each and FSUB, of the tilt's sign. the fused build
        # takes one product unrounded, and its z differs
        tilts = [(bits(0.1) + 4, 0), (bits(0.1) - 4, sh4.SIGN)]
        found = self.normals([self.face(uy) for uy, _ in tilts])
        for (uy, sign), normal in zip(tilts, found['unfused'][2]):
            z = sh4.fadd(sh4.fmul(uy, bits(6.0)), sh4.fmul(THREE, bits(0.2)) ^ sh4.SIGN)
            with self.subTest(uy=hex(uy)):
                self.assertEqual(normal[2], z)
                self.assertEqual(z & sh4.SIGN, sign)
                self.assertNotEqual(z & sh4.MAGNITUDE, ZERO)
        self.assertNotEqual([normal[2] for normal in found['fused'][2]],
                            [normal[2] for normal in found['unfused'][2]])

    def test_white_jungles_ground_gets_a_normal_whose_z_is_0_as_on_the_console(self):
        # the console's z is exactly 0 at both steps. fused, the z keeps the rounding error of ux * vy, on the console
        # -1.16e-6 at step 90 and -2.63e-7 at step 148, and over the normal's length the ground normal's -9.03e-10 and
        # -1.70e-10. the model rounds toward zero, so its residue is its own, and no 0
        found = self.normals(list(WHITE_JUNGLE.values()))
        for step, unfused, fused in zip(WHITE_JUNGLE, found['unfused'][2], found['fused'][2]):
            with self.subTest(step=step):
                self.assertEqual(unfused[2], ZERO)
                self.assertNotEqual(fused[2] & sh4.MAGNITUDE, ZERO)

    def test_white_jungle_sweep_keeps_the_cross_product_through_the_link(self):
        # The sweep inlines its own cross product. Give it the two prism faces above and move one vertex four
        # floats either way. Two faces touch the ball. The second is the one whose tilt should reach the player.
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            source = 'src/collision/polygon.c'
            # Only polygon_distance2 uses the inline assembly. Leave its definition out of this link.
            assembly = root / 'polygon_inline.s'
            assembly.touch()
            c, _ = split.split(source, (ROOT / source).read_text('latin-1'), str(assembly))
            (root / 'collision').mkdir()
            (root / 'collision/polygon.c').write_text('\n'.join(c), 'latin-1')
            code, image, names = link_game_test(root, 'sweep_prism', 'tests/collision/prism.c',
                                                'src/collision/sweep_statistics.c')
            console = Alignment.console(root)
            for step, (origin, a, b) in WHITE_JUNGLE.items():
                for tilt in (0, -4, 4):
                    with self.subTest(step=step, tilt=tilt):
                        machine = Machine(console)
                        machine.code, machine.memory = code, dict(image)
                        machine.r[15] = STACK
                        corner = (b[0], b[1] + tilt, b[2])
                        for i, word in enumerate(origin + a + corner):
                            machine.store(V1 + 4 * i, word)
                        selected = machine.run(names['sweep_prism'], arguments=(V1, V2))
                        self.assertEqual(selected, 1)
                        z = sh4.fadd(sh4.fmul(a[0], corner[1]), sh4.fmul(a[1], corner[0]) ^ sh4.SIGN)
                        normal, cross, hit = machine.words(V2 + 8, 3)
                        self.assertEqual((normal, cross), (z, z))
                        if tilt:
                            self.assertNotEqual(hit & sh4.MAGNITUDE, ZERO)
                            self.assertEqual(hit & sh4.SIGN, z & sh4.SIGN)
                        else:
                            self.assertEqual(hit, ZERO)

    def test_gcc_unfused_names_the_source_that_defines_polygon_normal(self):
        # as config/gcc.mk gives it to make: a source it doesn't name joins the link-time compile, and its products
        # may fuse
        unfused = gcc_flags(SH_ELF, 'GCC_UNFUSED')
        self.assertIn(PRODUCER, unfused, f'GCC_UNFUSED is {unfused}, without make dc\'s polygon_normal')
        self.assertTrue(NORMAL_DEFINED.search((ROOT / PRODUCER).read_text()), f'{PRODUCER} defines no polygon_normal')

    def test_the_linked_polygon_normal_rounds_each_product_apart(self):
        # make dc-images' link of 1ST_READ: six FMULs and no FMAC, and three FSUBs of the products beside the six of
        # the corners
        if not (ROOT / LINKED).is_file():
            self.skipTest(f'no {LINKED}: make dc-images links it')
        listing = subprocess.run([str(SH_ELF / 'bin/sh-elf-objdump'), '-d', '--disassemble=_polygon_normal',
                                  str(ROOT / LINKED)], stdout=subprocess.PIPE, text=True, check=True).stdout
        kinds = [row[4] for row in map(sh4.LINE.match, listing.splitlines()) if row]
        self.assertTrue(kinds, f'{LINKED} holds no polygon_normal')
        self.assertEqual((kinds.count('fmac'), kinds.count('fmul'), kinds.count('fsub')), (0, 6, 9))


class Trap(unittest.TestCase):
    """misjudged() on code written here, which needs no toolchain."""

    def test_names_a_function_whose_trap_its_matrix_does_not_decide_and_one_that_is_missing(self):
        def code(name, changes=()):
            # name tests its matrix's low three bits, and traps on any of them set, as GCC's code of the assertion does
            instructions = [('mov', ['r4', 'r0']), ('tst', ['#7', 'r0']), ('bt', [f'{TEXT + 12:x}']),
                            ('trapa', ['#0xc3']), ('bra', [f'{TEXT + 6:x}']), ('nop', []), ('rts', []), ('nop', [])]
            for at, instruction in changes:
                instructions[at] = instruction
            return {TEXT + 2 * i: instruction for i, instruction in enumerate(instructions)}, {}, {name: TEXT}

        self.assertEqual(misjudged(*code('first'), ['first']), [])
        # a test of the other pointer, of the low two bits, or a branch that traps on the matrix on 8, or no test
        for name, changes, problems in (
                ('other', [(0, ('mov', ['r5', 'r0']))], ('no trap', 'traps with')),
                ('on_4', [(1, ('tst', ['#3', 'r0']))], ('no trap',)),
                ('reversed', [(2, ('bf', [f'{TEXT + 12:x}']))], ('traps with', 'no trap', 'traps with')),
                ('bare', [(0, ('rts', [])), (1, ('nop', []))], ('no trap',))):
            with self.subTest(name=name):
                found = misjudged(*code(name, changes), [name])
                self.assertEqual(len(found), len(problems), found)
                for said, problem in zip(found, problems):
                    self.assertIn(problem, said)
        self.assertEqual(misjudged(*code('first'), ['second']),
                         ['no second is defined: name in tests/test_zam.py the function that hands SH4ZAM the matrix '
                          'now'])


class Semantics(unittest.TestCase):
    """Machine's return and the float machines' compares and roots, on instructions written here, which need no
    toolchain."""

    def test_rts_returns_to_pr_as_it_found_it(self):
        # a restore of PR in RTS's slot reaches no branch of the RTS's: the run returns, and PR holds the word
        machine = Machine(None)
        machine.code = {TEXT: ('rts', []), TEXT + 2: ('lds.l', ['@r15+', 'pr'])}
        machine.r[15] = STACK - 4
        machine.store(STACK - 4, TEXT + 0x100)
        machine.run(TEXT)
        self.assertEqual((machine.pr, machine.r[15]), (TEXT + 0x100, STACK))

    def test_a_branch_a_jump_a_call_a_return_or_a_trap_in_a_slot_stops_the_run_taken_or_not(self):
        # BRA's slot holds each, with T clear and then set. the SH-4 takes a slot illegal instruction exception at
        # each, whether or not it would branch
        for t, slot in product((0, 1), (('bt', [f'{TEXT + 4:x}']), ('bf', [f'{TEXT + 4:x}']),
                                        ('bt.s', [f'{TEXT + 4:x}']), ('bra', [f'{TEXT + 4:x}']), ('rts', []),
                                        ('jsr', ['@r1']), ('trapa', ['#0xc3']))):
            with self.subTest(t=t, slot=slot[0]), self.assertRaisesRegex(sh4.SlotIllegal, f'{TEXT + 2:#x}: '):
                machine = Machine(None)
                machine.code = {TEXT: ('bra', [f'{TEXT + 6:x}']), TEXT + 2: slot, TEXT + 4: ('nop', []),
                                TEXT + 6: ('rts', []), TEXT + 8: ('nop', [])}
                machine.t, machine.r[1], machine.r[15] = t, TEXT + 6, STACK
                machine.run(TEXT)

    def test_float_machines_compare_and_root_as_the_console_does_with_no_trap(self):
        compares = (('gt', INFINITE, ONE, 1), ('eq', INFINITE, INFINITE, 1), ('gt', ONE, INFINITE | sh4.SIGN, 1),
                    ('gt', NAN, ONE, 0), ('gt', ONE, NAN, 0), ('eq', NAN, NAN, 0))
        # -1's root is the NaN, and a negative denormal's, which DN reads as -0, is -0
        roots = ((ONE | sh4.SIGN, NAN), (0x80000001, sh4.SIGN), (sh4.SIGN, sh4.SIGN), (bits(4.0), TWO))
        for kind in (Speculating, Specials):
            machine = kind(None)
            for name, a, b, t in compares:
                with self.subTest(kind=kind.__name__, compare=name, a=f'{a:#010x}', b=f'{b:#010x}'):
                    machine.front[1], machine.front[2] = a, b
                    # FCMP/GT FR2,FR1 tests whether FR1 is greater than FR2
                    getattr(machine, f'do_fcmp_{name}')('fr2', 'fr1')
                    self.assertEqual(machine.t, t)
            for a, root in roots:
                with self.subTest(kind=kind.__name__, root=f'{a:#010x}'):
                    machine.front[1] = a
                    machine.do_fsqrt('fr1')
                    self.assertEqual(f'{machine.front[1]:#010x}', f'{root:#010x}')


def compile_console(output):
    """tests/kernels/console.c as a host library at output."""
    compile_host(output, '-std=gnu17', '-O1', '-Itests/kernels', '-Iengine/dc', 'tests/kernels/console.c', '-lm',
                 shared=True)


def compile_sh4(output, source, level):
    """GCC's object of source at level, at output, under the flags make dc gives a source of the SDK. Returns GCC's
    complaint, or None."""
    built = subprocess.run([str(SH_ELF / 'bin/sh-elf-gcc'), *gcc_flags(SH_ELF), level, '-isystem',
                            str(SH4ZAM / 'include'), '-Isdk/include', '-I.', '-c', '-o', str(output), source], cwd=ROOT,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return built.stdout if built.returncode or built.stdout else None


def shipped(scratch, placed=PLACED):
    """The image's code and bytes that placed's rows hold, as a Machine takes them, and each row's first address,
    by (source, section). A load from a pool reads the image's word. Skips the test without the image. The code and
    the bytes both come from the file original_image gives, which it checks against SHA256SUMS, using scratch."""
    if not (ROOT / SHIPPED).is_file():
        raise unittest.SkipTest(f'no {SHIPPED}')
    verified = original_image(SHIPPED, scratch)
    image = verified.read_bytes()
    bounds = {}
    for line in (ROOT / SPLITS).read_text().splitlines():
        fields = line.split('#')[0].split()
        if len(fields) == 4 and tuple(fields[:2]) in placed:
            bounds[fields[0], fields[1]] = (int(fields[2], 16), int(fields[3], 16))
    if sorted(bounds) != sorted(set(placed)):
        raise AssertionError(f'{SPLITS} places no {sorted(set(placed) - set(bounds))}')
    code, memory = {}, {}
    for (source, section), (start, end) in bounds.items():
        memory.update(enumerate(image[start - LOADED:end - LOADED], start))
        if not section.startswith('P'):
            continue
        listing = subprocess.run([str(SH_ELF / 'bin/sh-elf-objdump'), '-D', '-EL', '-b', 'binary', '-m', 'sh4',
                                  f'--adjust-vma={LOADED:#x}', f'--start-address={start:#x}',
                                  f'--stop-address={end:#x}', str(verified)],
                                 stdout=subprocess.PIPE, text=True, check=True).stdout
        for row in map(sh4.LINE.match, listing.splitlines()):
            if row:
                # objdump writes a pool's or a branch's address with a 0x, which Machine reads without
                operands = re.sub(r'\b0x([0-9a-f]+)', r'\1', row[5].partition('!')[0]).strip()
                code[int(row[1], 16)] = (row[4], [part.strip() for part in sh4.OPERANDS.split(operands)]
                                         if operands else [])
    return code, memory, {key: start for key, (start, _) in bounds.items()}


def image_names():
    """The address of each name SYMBOLS places in the image, by name."""
    return {name: int(address, 16) for address, name in map(str.split, (ROOT / SYMBOLS).read_text().splitlines())}


def toolchain():
    """Skip the test unless SH_ELF holds an SH-4 GCC and objdump, and SH4ZAM its headers."""
    if not (SH_ELF / 'bin/sh-elf-gcc').is_file() or not (SH_ELF / 'bin/sh-elf-objdump').is_file() \
            or not (SH4ZAM / 'include/sh4zam').is_dir():
        raise unittest.SkipTest('no SH-4 GCC, objdump and SH4ZAM headers at SH_ELF and SH4ZAM')


def bits(value):
    """A float's bits, as a single float holds it."""
    return struct.unpack('<I', struct.pack('<f', value))[0]


def fsub(a, b):
    """FSUB's a - b, as bits: an exact zero difference is +0, but -0 for -0 less +0."""
    return sh4.toward_zero(sh4.exact(a) - sh4.exact(b), a & ~b & sh4.SIGN)


def fdiv(a, b):
    """FDIV's a / b, as bits. A divisor of 0 stops the run, as sh4.py stops at an operation it doesn't model."""
    if sh4.exact(b) == 0:
        raise sh4.Unmodeled('a division by 0')
    return sh4.toward_zero(sh4.exact(a) / sh4.exact(b), (a ^ b) & sh4.SIGN)


def fsqrt(a):
    """FSQRT's root of a, as bits: the float at or below the exact root. A negative a stops the run."""
    value = sh4.exact(a)
    if value < 0:
        raise sh4.Unmodeled('a root of a negative')
    scaled = value.numerator * 2 ** 200 // value.denominator
    return sh4.toward_zero(Fraction(math.isqrt(scaled), 2 ** 100), a & sh4.SIGN)


def ffloat(word):
    """FLOAT's float of word, a signed 32-bit integer as bits."""
    return sh4.toward_zero(Fraction(word - (1 << 32) if word & sh4.SIGN else word), 0)


def ftrc(a):
    """FTRC's integer of a, toward 0, as 32 bits: one past the range gives its nearer end."""
    whole = max(-(1 << 31), min((1 << 31) - 1, int(sh4.exact(a))))
    return whole & 0xffffffff


def fgreater(a, b):
    """FCMP/GT's test of whether a is greater than b."""
    return sh4.exact(a) > sh4.exact(b)


def signed(word):
    """A 32-bit word as a signed integer."""
    return word - (1 << 32) if word & sh4.SIGN else word


class Machine(sh4.Machine):
    """tests/sh4.py's machine, taught what GCC's code of the fused functions runs: the loads and stores of each width,
    at the addresses tests/sh4.py reads, the rest of the integer arithmetic, compares and shifts, calls and returns, and
    FSUB, FDIV, FSQRT, FLOAT, FTRC, FABS and the float compares. FSRRA is fpu's, as FSCA, FIPR and FTRV are. TRAPA raises Trapped,
    and an FMOV of a pair to or from memory off 8 AddressError. code maps each address of a linked object to its
    instruction, and stubs an address to a Python function that stands in for what a call there runs."""

    def __init__(self, fpu):
        super().__init__(fpu)
        self.pc = 0
        self.pr = 0
        self.code = {}
        self.stubs = {}

    def run(self, entry, arguments=(), floats=()):
        """Call the function at entry as GCC calls one: R4 to R7 take arguments, and FR4 on floats. Returns R0
        once the function returns to its caller."""
        for i, argument in enumerate(arguments):
            self.r[4 + i] = argument & 0xffffffff
        for i, argument in enumerate(floats):
            self.front[4 + i] = argument
        self.pr = RETURN
        pc = entry
        while pc != RETURN:
            if pc in self.stubs:
                self.stubs[pc](self)
                pc = self.pr
                continue
            if self.counted > STEPS:
                raise sh4.Unmodeled('a run past its steps')
            taken = self.execute(pc)
            if taken is None:
                pc += 2
            elif taken[0] == 'now':
                pc = taken[1]
            else:
                sh4.slotted(pc + 2, self.code.get(pc + 2, ('',))[0])
                if self.execute(pc + 2) is not None:
                    raise sh4.Unmodeled(f'{pc + 2:#x}: a branch in a slot')
                # RTS's target is PR as the RTS found it, which a restore of PR in its slot leaves
                pc = pc + 4 if taken[0] == 'past' else taken[1]
        return self.r[0]

    def words(self, address, count):
        """The count words from address."""
        return [self.load(address + 4 * i) for i in range(count)]

    def execute(self, pc):
        """Run the instruction at pc, as step runs one."""
        self.pc = pc
        if pc not in self.code:
            raise sh4.Unmodeled(f'no code at {pc:#x}')
        mnemonic, operands = self.code[pc]
        return self.step((pc, mnemonic, operands))

    def move(self, source, target, size):
        """MOV.B, MOV.W or MOV.L: a load sign-extends to 32 bits, and a store takes Rm before @-Rn moves Rn."""
        if target.startswith('@'):
            word = self.r[self.number(source)]
            self.store_sized(self.address(target, size), word, size)
            return
        loaded = self.load_sized(self.address(source, size), size)
        top = 1 << (8 * size - 1)
        self.r[self.number(target)] = (loaded - 2 * top if loaded & top else loaded) & 0xffffffff

    def load_sized(self, address, size):
        if address % size:
            raise sh4.Unmodeled(f'a load off {size}, at {address:#x}')
        return int.from_bytes(bytes(self.memory.get(address + i, 0) for i in range(size)), 'little')

    def store_sized(self, address, word, size):
        if address % size:
            raise sh4.Unmodeled(f'a store off {size}, at {address:#x}')
        for i, byte in enumerate((word & ((1 << 8 * size) - 1)).to_bytes(size, 'little')):
            self.memory[address + i] = byte
            self.written.add(address + i)

    def do_mov_l(self, source, target):
        self.move(source, target, 4)

    def do_mov_w(self, source, target):
        self.move(source, target, 2)

    def do_mov_b(self, source, target):
        self.move(source, target, 1)

    def do_sts(self, source, target):
        if source == 'pr':
            self.r[self.number(target)] = self.pr
        else:
            super().do_sts(source, target)

    def do_sts_l(self, source, target):
        self.store(self.address(target, 4), {'pr': self.pr, 'fpul': self.fpul, 'macl': self.macl}[source])

    def do_lds_l(self, source, target):
        loaded = self.load(self.address(source, 4))
        if target == 'pr':
            self.pr = loaded
        elif target == 'fpul':
            self.fpul = loaded
        else:
            raise sh4.Unmodeled(f'lds.l {source},{target}')

    def do_jsr(self, target):
        self.pr = self.pc + 4
        return ('slot', self.r[self.number(target)])

    def do_jmp(self, target):
        return ('slot', self.r[self.number(target)])

    def do_bsr(self, target):
        self.pr = self.pc + 4
        return ('slot', int(target, 16))

    def arithmetic(self, target, result):
        self.r[self.number(target)] = result & 0xffffffff

    def do_sub(self, source, target):
        self.arithmetic(target, self.r[self.number(target)] - self.value(source))

    def do_neg(self, source, target):
        self.arithmetic(target, -self.value(source))

    def do_not(self, source, target):
        self.arithmetic(target, ~self.value(source))

    def do_addc(self, source, target):
        total = self.r[self.number(target)] + self.value(source) + self.t
        self.arithmetic(target, total)
        self.t = total >> 32

    def do_subc(self, source, target):
        total = self.r[self.number(target)] - self.value(source) - self.t
        self.arithmetic(target, total)
        self.t = int(total < 0)

    def do_negc(self, source, target):
        total = -self.value(source) - self.t
        self.arithmetic(target, total)
        self.t = int(total < 0)

    def do_extu_w(self, source, target):
        self.arithmetic(target, self.value(source) & 0xffff)

    def do_exts_w(self, source, target):
        self.arithmetic(target, ((self.value(source) & 0xffff) ^ 0x8000) - 0x8000)

    def do_exts_b(self, source, target):
        self.arithmetic(target, ((self.value(source) & 0xff) ^ 0x80) - 0x80)

    def do_shll(self, target):
        self.t = self.r[self.number(target)] >> 31
        self.arithmetic(target, self.r[self.number(target)] << 1)

    do_shal = do_shll

    def do_swap_b(self, source, target):
        value = self.value(source)
        self.arithmetic(target, (value & 0xffff0000) | ((value & 0xff) << 8) | ((value >> 8) & 0xff))

    def do_shlr(self, target):
        self.t = self.r[self.number(target)] & 1
        self.arithmetic(target, self.r[self.number(target)] >> 1)

    def do_shar(self, target):
        self.t = self.r[self.number(target)] & 1
        self.arithmetic(target, signed(self.r[self.number(target)]) >> 1)

    def do_shll2(self, target):
        self.arithmetic(target, self.r[self.number(target)] << 2)

    def do_shll8(self, target):
        self.arithmetic(target, self.r[self.number(target)] << 8)

    def do_shll16(self, target):
        self.arithmetic(target, self.r[self.number(target)] << 16)

    def do_shlr2(self, target):
        self.arithmetic(target, self.r[self.number(target)] >> 2)

    def do_shlr8(self, target):
        self.arithmetic(target, self.r[self.number(target)] >> 8)

    def do_shlr16(self, target):
        self.arithmetic(target, self.r[self.number(target)] >> 16)

    def do_sett(self):
        self.t = 1

    def do_tst(self, source, target):
        self.t = int(self.value(source) & self.r[self.number(target)] == 0)

    def do_cmp_gt(self, source, target):
        self.t = int(signed(self.r[self.number(target)]) > signed(self.value(source)))

    def do_cmp_ge(self, source, target):
        self.t = int(signed(self.r[self.number(target)]) >= signed(self.value(source)))

    def do_cmp_hs(self, source, target):
        self.t = int(self.r[self.number(target)] >= self.value(source))

    def do_cmp_pl(self, target):
        self.t = int(signed(self.r[self.number(target)]) > 0)

    def do_cmp_pz(self, target):
        self.t = int(signed(self.r[self.number(target)]) >= 0)

    def do_fsub(self, source, target):
        n = self.number(target)
        self.front[n] = fsub(self.front[n], self.front[self.number(source)])

    def do_fdiv(self, source, target):
        n = self.number(target)
        self.front[n] = fdiv(self.front[n], self.front[self.number(source)])

    def do_fsqrt(self, target):
        n = self.number(target)
        self.front[n] = fsqrt(self.front[n])

    def do_fabs(self, target):
        self.front[self.number(target)] &= ~sh4.SIGN

    def do_float(self, source, target):
        self.front[self.number(target)] = ffloat(self.fpul)

    def do_ftrc(self, source, target):
        self.fpul = ftrc(self.front[self.number(source)])

    def do_fcmp_gt(self, source, target):
        self.t = int(fgreater(self.front[self.number(target)], self.front[self.number(source)]))

    def do_fcmp_eq(self, source, target):
        self.t = int(sh4.exact(self.front[self.number(target)]) == sh4.exact(self.front[self.number(source)]))

    def do_fsrra(self, target):
        n = self.number(target)
        self.front[n] = self.fpu.fsrra(self.front[n])

    def do_trapa(self, number):
        raise Trapped(f'{self.pc:#x}: trapa {number}')

    def address(self, operand, size):
        """sh4.py's address, but that a pair's off 8 raises AddressError."""
        found = super().address(operand, size)
        if size == 8 and found % 8:
            raise AddressError(f'{self.pc:#x}: a pair at {found:#x}, off 8')
        return found


class Speculating(Machine):
    """Machine, but that FSQRT of a float below 0 gives the console's NaN, and the float compares read an infinity or
    a NaN, as on the console with FPSCR's invalid operation trap off: a compare with a NaN fails. DN reads a denormal
    as a 0 of its sign, whose root is that 0. Any other operation on an infinity or the NaN still stops the run."""

    def do_fsqrt(self, target):
        n = self.number(target)
        if host(self.front[n]) < 0:
            self.front[n] = NAN
        else:
            super().do_fsqrt(target)

    def do_fcmp_gt(self, source, target):
        self.t = int(host(self.front[self.number(target)]) > host(self.front[self.number(source)]))

    def do_fcmp_eq(self, source, target):
        self.t = int(host(self.front[self.number(target)]) == host(self.front[self.number(source)]))


class Visiting(Speculating):
    """Speculating's machine, but that it keeps the address of each instruction it runs, a slot's among them."""

    def __init__(self, fpu):
        super().__init__(fpu)
        self.visited = []

    def execute(self, pc):
        self.visited.append(pc)
        return super().execute(pc)


class Console:
    """console.c's FSCA, FIPR, FTRV and FSRRA, as tests/sh4.py's Machine takes them: bits in and bits out."""

    def __init__(self, library):
        self.library = ctypes.CDLL(str(library))
        self.library.console_fipr.restype = ctypes.c_uint32
        self.library.console_fsrra.restype = ctypes.c_uint32

    def fsca(self, angle):
        pair = (ctypes.c_uint32 * 2)()
        self.library.console_fsca(ctypes.c_uint32(angle), pair)
        return pair[0], pair[1]

    def fsrra(self, x):
        return self.library.console_fsrra(ctypes.c_uint32(x))

    def fipr(self, m, n):
        return self.library.console_fipr((ctypes.c_uint32 * 4)(*m), (ctypes.c_uint32 * 4)(*n))

    def ftrv(self, xmtrx, v):
        vector = (ctypes.c_uint32 * 4)(*v)
        self.library.console_ftrv((ctypes.c_uint32 * 16)(*xmtrx), vector)
        return list(vector)


# how far njRotateZXY's fused turn may leave a float of XMTRX from the shipped turns', as a fraction of XMTRX's
# largest magnitude
TURNED_NEAR = 2 ** -16


def float_of(word):
    """The float whose bits are word."""
    return struct.unpack('<f', struct.pack('<I', word))[0]


def turned(console, xmtrx, angles):
    """XMTRX after the shipped njRotateZXY's turns of the current matrix, as TURNS gives them: angles holds angx,
    angy and angz, and an angle of 0 skips its turn, as the body's TST does. Both FTRVs of a turn read XMTRX before
    the turn writes either row."""
    xmtrx = list(xmtrx)
    for angle, rows in TURNS:
        if angles[angle] & 0xffffffff == 0:
            continue
        sin, cos = console.fsca(angles[angle])
        products = [(row, console.ftrv(xmtrx, made(sin, cos))) for row, made in rows]
        for row, product in products:
            xmtrx[4 * row:4 * row + 4] = product
    return xmtrx


class Helpers(unittest.TestCase):
    """GCC's code of njInnerProduct's and njRotateZXY's non-matching sides, at each of LEVELS, linked with SH4ZAM's
    back end, near the shipped instructions on the silicon's model."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        library = Path(scratch.name) / 'console.so'
        compile_console(library)
        cls.console = Console(library)
        cls.linked = {}
        for level in LEVELS:
            for source in ('sdk/ninja/njInnerProduct.c', 'sdk/ninja/njRotateZXY.c'):
                obj = Path(scratch.name) / f'{Path(source).stem}{level}.o'
                failed = compile_sh4(obj, source, level)
                if failed:
                    raise AssertionError(f'{source} at {level}:\n{failed}')
                cls.linked[level, Path(source).stem] = linked(obj, {})

    def setUp(self):
        self.random = random.Random(0x2a3)

    def float_bits(self):
        """A float of either sign whose magnitude lies from 0.01 to 100, or now and then 0."""
        if self.random.random() < 1 / 16:
            return self.random.choice((0, sh4.SIGN))
        return bits(self.random.uniform(0.01, 100.0)) ^ self.random.choice((0, sh4.SIGN))

    def call(self, level, name, xmtrx, arguments, memory=(), flips_fr=False):
        """Run name's code at level, as GCC's code calls a function: every register but R15 and XMTRX holds junk,
        the floats NaNs. memory gives (address, words) to put first. Checks that R8 to R15, FR12 to FR15, SZ and FR
        come back as they went, but that FR may come back set where flips_fr: SH4ZAM's fused turns end on FRCHG,
        and the port's set_fpscr keeps FR. Returns the machine."""
        code, image, names = self.linked[level, name]
        machine = Machine(self.console)
        machine.code, machine.memory = code, dict(image)
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        machine.banks[1][:] = xmtrx
        for address, words in memory:
            for i, word in enumerate(words):
                machine.store(address + 4 * i, word)
        kept = (machine.r[8:], machine.banks[0][12:])
        machine.run(names[name], arguments)
        self.assertEqual((machine.r[8:], machine.front[12:], machine.sz), (*kept, 0))
        self.assertIn(machine.fr, (0, 1) if flips_fr else (0,))
        return machine

    def test_inner_product_comes_near_the_shipped_fipr(self):
        cases = [ORDERED] + [(tuple(self.float_bits() for _ in range(3)), tuple(self.float_bits() for _ in range(3)))
                             for _ in range(CASES)]
        for level in LEVELS:
            for v1, v2 in cases:
                with self.subTest(level=level, v1=v1, v2=v2):
                    machine = self.call(level, 'njInnerProduct', [0] * 16, [V1, V2], [(V1, v1), (V2, v2)])
                    scale = max(1.0, sum(abs(float_of(a) * float_of(b)) for a, b in zip(v1, v2)))
                    self.assertLessEqual(abs(float_of(machine.front[0]) -
                                             float_of(self.console.fipr([*v2, 0], [*v1, 0]))), TURNED_NEAR * scale)

    def test_rotate_zxy_turns_the_current_matrix_near_the_shipped_body(self):
        for level in LEVELS:
            for case in range(CASES):
                xmtrx = [self.float_bits() for _ in range(16)]
                angles = [self.random.choice(ANGLES) if self.random.random() < 0.3 else self.random.getrandbits(32)
                          for _ in range(3)]
                with self.subTest(level=level, case=case, angles=angles):
                    machine = self.call(level, 'njRotateZXY', xmtrx, [0, *angles], flips_fr=True)
                    scale = max(1.0, *(abs(float_of(word)) for word in xmtrx))
                    for got, want in zip(machine.xmtrx, turned(self.console, xmtrx, angles)):
                        self.assertLessEqual(abs(float_of(got) - float_of(want)), TURNED_NEAR * scale)


def turned_by(console, matrix, vs):
    """The shipped njCalcVector's x, y and z for a matrix in memory, as bits: three FIPRs, each of vs and a 0 as FVm
    with a column of matrix as FVn, a 0 in place of the column's last float."""
    return [console.fipr([*vs, 0], [matrix[k], matrix[4 + k], matrix[8 + k], 0]) for k in range(3)]


def of_columns(columns):
    """A matrix whose first three columns hold columns' floats, three to a column. Each float the shipped
    njCalcVector doesn't read is a NaN."""
    return [columns[k][row] if row < 3 and k < 3 else NAN for row in range(4) for k in range(4)]


def edges():
    """njCalcVector's cases at the edges of FIPR, as (matrix, vs): an x that is an infinity or a NaN, a zero of
    either sign in every lane, a z whose products are all zeros beside an x of either sign or either zero, and sums
    that cancel or fall below the least normal."""
    one, less, signs = ONE, ONE | sh4.SIGN, (0, sh4.SIGN)
    rest, ones = [(TWO, THREE, HALF), (HALF, TWO, THREE)], (one, one, one)
    found = []
    # an infinity or a NaN in the first column or in vs, an infinity times 0, and infinities of both signs
    for special in (INFINITE, INFINITE | sh4.SIGN, NAN):
        found.append((of_columns([(special, TWO, THREE), *rest]), ones))
        found.append((of_columns([(TWO, THREE, HALF), *rest]), (special, one, one)))
    found.append((of_columns([(INFINITE, TWO, THREE), *rest]), (0, one, one)))
    found.append((of_columns([(INFINITE, INFINITE | sh4.SIGN, THREE), *rest]), ones))
    # a zero of either sign in every lane of every FIPR
    for vs in product(signs, repeat=3):
        for column in product(signs, repeat=3):
            found.append((of_columns([column] * 3), vs))
    # an x of 1 or -1, or one that falls to a zero of either sign, beside a z whose products are all zeros
    for x, first in ((one, one), (less, one), (TINY, TINY), (TINY | sh4.SIGN, TINY)):
        for y, z in product(signs, repeat=2):
            for third in product(signs, repeat=3):
                found.append((of_columns([(first, 0, 0), (0, 0, 0), third]), (x, y, z)))
    # products that cancel, and one that falls below the least normal, of either sign
    for sign in signs:
        found.append((of_columns([(one ^ sign, less ^ sign, 0)] * 3), (one, one, 0)))
        found.append((of_columns([(TINY ^ sign, 0, 0)] * 3), (TINY, 0, 0)))
    return found


class CalcVector(unittest.TestCase):
    """GCC's code of njCalcVector for a matrix in memory, at each of LEVELS, near the shipped body's three FIPRs on
    the silicon's model, for each case whose floats that the shipped body reads are finite. A float it doesn't read
    is a NaN, which GCC's code must not read either. _nj_matrix_flag_ stays 0, as src/main.c leaves it, so no run
    scales its result."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        library = Path(scratch.name) / 'console.so'
        compile_console(library)
        cls.console = Console(library)
        cls.linked = {}
        for level in LEVELS:
            obj = Path(scratch.name) / f'njCalcVector{level}.o'
            failed = compile_sh4(obj, 'sdk/ninja/njCalcVector.c', level)
            if failed:
                raise AssertionError(f'sdk/ninja/njCalcVector.c at {level}:\n{failed}')
            cls.linked[level] = linked(obj, {})

    def setUp(self):
        self.random = random.Random(0xca1c)

    def float_bits(self):
        """A float of either sign whose magnitude lies from 0.01 to 100, or now and then 0."""
        if self.random.random() < 1 / 16:
            return self.random.choice((0, sh4.SIGN))
        return bits(self.random.uniform(0.01, 100.0)) ^ self.random.choice((0, sh4.SIGN))

    def call(self, level, matrix, vs, at, out):
        """Run njCalcVector's code at level on matrix at at, V2 or past it, and vs at V1, writing to out, as
        Helpers.call runs a function. Checks that R8 to R15, FR12 to FR15, XMTRX, SZ and FR come back as they went,
        and that the run stores to out's three floats alone, but on its stack: not to the matrix, nor to
        _nj_matrix_flag_. Returns the machine."""
        code, image, names = self.linked[level]
        machine = Machine(self.console)
        machine.code = code
        machine.memory = dict(image)
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        for address, words in ((at, matrix), (V1, vs), (names['__nj_matrix_flag_'], [0])):
            for i, word in enumerate(words):
                machine.store(address + 4 * i, word)
        machine.written.clear()
        kept = (machine.r[8:], machine.banks[0][12:], list(machine.banks[1]))
        machine.run(names['njCalcVector'], (at, V1, out))
        self.assertEqual((machine.r[8:], machine.front[12:], machine.xmtrx, machine.sz, machine.fr), (*kept, 0, 0))
        self.assertEqual({address for address in machine.written if address not in CALL_STACK},
                         set(range(out, out + 12)))
        return machine

    def test_a_matrix_in_memory_turns_a_vector_near_the_shipped_three_fiprs(self):
        special = (0, sh4.SIGN, ONE, ONE | sh4.SIGN, TINY, TINY | sh4.SIGN, sh4.LARGEST, sh4.LARGEST | sh4.SIGN,
                   INFINITE, INFINITE | sh4.SIGN, NAN)
        cases = edges()
        cases += [([self.float_bits() for _ in range(16)], [self.float_bits() for _ in range(3)])
                  for _ in range(CASES)]
        cases += [([self.random.choice(special) for _ in range(16)], [self.random.choice(special) for _ in range(3)])
                  for _ in range(CASES)]
        cases = [(matrix, vs) for matrix, vs in cases
                 if not nonfinite(*vs, *(matrix[4 * row + k] for row in range(3) for k in range(3)))]
        self.assertGreater(len(cases), CASES)
        for level in LEVELS:
            for case, (matrix, vs) in enumerate(cases):
                # every other case writes over vs, as a caller that turns a vector in place has it. every other
                # pair holds its matrix off 8, where the shipped body's single loads read it too
                out = V1 if case % 2 else V1 + 0x100
                at = V2 + 4 * (case // 2 % 2)
                with self.subTest(level=level, case=case, matrix=matrix, vs=vs):
                    machine = self.call(level, matrix, vs, at, out)
                    scale = max([1.0] + [sum(abs(host(matrix[4 * row + k]) * host(vs[row])) for row in range(3))
                                         for k in range(3)])
                    for got, want in zip(machine.words(out, 3), turned_by(self.console, matrix, vs)):
                        self.assertLessEqual(abs(host(got) - host(want)), TURNED_NEAR * scale)


class MatrixStack(unittest.TestCase):
    def test_rigid_tree_keeps_siblings_in_the_parent_coordinate_system(self):
        toolchain()
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            library = root / 'console.so'
            compile_console(library)
            console = Console(library)
            for level in LEVELS:
                objects = []
                for name in ('njCnkModelS', 'njRotateEx'):
                    obj = root / (name + '.o')
                    self.assertIsNone(compile_sh4(obj, 'sdk/ninja/' + name + '.c', level))
                    objects.append(obj)
                obj = root / 'simple.o'
                subprocess.run([SH_ELF / 'bin/sh-elf-ld', '-EL', '-r', '-o', obj, *objects], check=True)
                code, image, names = linked(obj, {})
                machine = Machine(console)
                machine.code = code
                machine.memory = dict(image)
                machine.r[15] = STACK
                machine.banks[1][:] = initial = [bits(i + 1.0) for i in range(16)]
                matrix = V2
                machine.store(names['__nj_current_matrix_ptr_'], matrix)
                machine.store(names['__nj_stack_size_'], 1)
                machine.store(names['__nj_max_stack_size_'], 3)
                nodes = [0x4000 + i * 52 for i in range(6)]
                # Nodes 0, 1 and 2 need a transform. At capacity, 2's child
                # is omitted, its identity sibling draws, then 1's sibling
                # can use the slot released by 1. Node 1 turns a quarter
                # turn about x, and the other angles are zero.
                for i, (flags, child, sibling) in enumerate((
                        (5, nodes[1], 0), (5, nodes[2], nodes[5]), (5, nodes[3], nodes[4]),
                        (0x17, 0, 0), (0x17, 0, 0), (0x15, 0, 0))):
                    machine.store(nodes[i], flags)
                    machine.store(nodes[i] + 4, i + 1)
                    machine.store(nodes[i] + 44, child)
                    machine.store(nodes[i] + 48, sibling)
                machine.store(nodes[1] + 20, 0x4000)
                visited = []

                def draw_model(cpu):
                    visited.append((cpu.r[4], cpu.load(names['__nj_stack_size_']), list(cpu.xmtrx)))
                    cpu.r[0] = 0

                machine.stubs[names['_njCnkSimpleDrawModel']] = draw_model
                machine.run(names['_njCnkSimpleDrawObject'], (nodes[0],))
                self.assertEqual([(model, depth) for model, depth, _ in visited], [(1, 2), (2, 3), (5, 3), (6, 3)])
                # 1's model and its child's sibling's draw in 1's turned system, 0's and 1's sibling's in 0's, each
                # float within TURNED_NEAR of the largest of initial's, its last
                turned_x = turned(console, initial, (0x4000, 0, 0))
                for (model, _, drawn), want in zip(visited, (initial, turned_x, turned_x, initial)):
                    for got, word in zip(drawn, want):
                        self.assertLessEqual(abs(host(got) - host(word)), TURNED_NEAR * host(initial[-1]), model)
                self.assertEqual(machine.load(names['__nj_stack_size_']), 1)
                self.assertEqual(machine.load(names['__nj_current_matrix_ptr_']), matrix)
                self.assertEqual(machine.xmtrx, initial)

    def test_public_stack_keeps_the_base_and_live_xmtrx(self):
        toolchain()
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            for level in LEVELS:
                objects = []
                for name in ('njInitMatrix', 'njPushMatrixEx', 'njPopMatrix', 'njPopMatrixEx'):
                    obj = root / (name + '.o')
                    self.assertIsNone(compile_sh4(obj, 'sdk/ninja/' + name + '.c', level))
                    objects.append(obj)
                obj = root / 'stack.o'
                subprocess.run([SH_ELF / 'bin/sh-elf-ld', '-EL', '-r', '-o', obj, *objects], check=True)
                code, image, names = linked(obj, {})
                machine = Machine(None)
                machine.code = code
                machine.memory = dict(image)
                machine.r[15] = STACK
                base = V2
                for i in range(16):
                    machine.store(names['__nj_unit_matrix_'] + 4 * i, ONE if i % 5 == 0 else 0)
                machine.run(names['njInitMatrix'], (base, 4, 7))
                reference = [ONE if i % 5 == 0 else 0 for i in range(16)]
                reference[0] ^= sh4.SIGN
                reference[5] ^= sh4.SIGN
                self.assertEqual(machine.xmtrx, reference)

                def state():
                    return tuple(machine.load(names[n]) for n in (
                        '__nj_stack_size_', '__nj_current_matrix_ptr_', '__nj_base_matrix_ptr_',
                        '__nj_max_stack_size_', '__nj_matrix_flag_')) + (list(machine.xmtrx),)

                def refused(name, *args):
                    before = state()
                    self.assertEqual(machine.run(names[name], args), 0)
                    self.assertEqual(state(), before)

                for address, capacity in ((0, 4), (base + 8, 4), (base, 0), (base, -1)):
                    before = state()
                    machine.run(names['njInitMatrix'], (address, capacity, 1))
                    self.assertEqual(state(), before)
                matrices = []
                for slot in range(3):
                    matrix = [ONE + 100 * slot + i for i in range(16)]
                    machine.banks[1][:] = matrix
                    matrices.append(matrix)
                    self.assertEqual(machine.run(names['njPushMatrixEx']), 1)
                    self.assertEqual(machine.words(base + 64 * slot, 16), matrix)
                machine.banks[1][:] = [TWO] * 16
                refused('njPushMatrixEx')
                for count in (4, 5, 0xffffffff):
                    refused('njPopMatrix', count)
                # a pop of 0 loads the slot at the pointer, as the shipped body does, which the pushes left
                # unwritten
                top = [THREE + i for i in range(16)]
                for i, word in enumerate(top):
                    machine.store(base + 64 * 3 + 4 * i, word)
                before = state()
                self.assertEqual(machine.run(names['njPopMatrix'], (0,)), 1)
                self.assertEqual(state(), (*before[:-1], top))
                self.assertEqual(machine.run(names['njPopMatrix'], (1,)), 1)
                self.assertEqual(machine.xmtrx, matrices[2])
                self.assertEqual(machine.run(names['njPopMatrix'], (2,)), 1)
                self.assertEqual(state(), (1, base, base, 4, 7, matrices[0]))
                refused('njPopMatrixEx')
                self.assertEqual((machine.fr, machine.sz), (0, 0))


class MatrixTransfers(unittest.TestCase):
    def test_machine_intrinsics_select_the_transfer_width_of_each_pointer(self):
        toolchain()

        class Transfers(Machine):
            pair_loads = 0
            pair_stores = 0

            def fmov_pair(self, source, target):
                self.pair_loads += source.startswith('@')
                self.pair_stores += target.startswith('@')
                super().fmov_pair(source, target)

        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            source = root / 'transfer.c'
            source.write_text('#include <machine.h>\n'
                              'void transfer(float in[4][4], float out[4][4]) { ld_ext(in); st_ext(out); }\n')
            for level in LEVELS:
                obj = root / 'transfer.o'
                self.assertIsNone(compile_sh4(obj, source, level))
                code, image, names = linked(obj, {})
                for src in (V1, V1 + 4):
                    for dst in (V2, V2 + 4):
                        with self.subTest(level=level, src=src, dst=dst):
                            machine = Transfers(None)
                            machine.code = code
                            machine.memory = dict(image)
                            machine.r[15] = STACK
                            words = [0x7f800001 + i for i in range(16)]
                            for i, word in enumerate(words):
                                machine.store(src + 4 * i, word)
                            machine.store(dst - 4, 23)
                            machine.store(dst + 64, 47)
                            machine.run(names['transfer'], (src, dst))
                            self.assertEqual(machine.words(dst - 4, 18), [23, *words, 47])
                            self.assertEqual(machine.xmtrx, words)
                            self.assertEqual((machine.fr, machine.sz), (0, 0))
                            self.assertEqual(machine.pair_loads, 8 if src == V1 else 0)
                            self.assertEqual(machine.pair_stores, 8 if dst == V2 else 0)


class Copies(Machine):
    """Machine, which records the line each MOVCA.L a run makes claims, by its address, the width of each store it
    makes outside CALL_STACK, as (address, bytes), and each call of a function whose entry watched names, as (name,
    R4, R5, R6)."""

    def __init__(self):
        super().__init__(None)
        self.claims = []
        self.widths = []
        self.watched = {}
        self.calls = []

    def execute(self, pc):
        if pc in self.watched:
            self.calls.append((self.watched[pc], *self.r[4:7]))
        return super().execute(pc)

    def do_movca_l(self, source, target):
        self.claims.append(self.r[self.number(target)] & ~31)
        super().do_movca_l(source, target)

    def store_sized(self, address, word, size):
        if address not in CALL_STACK:
            self.widths.append((address, size))
        super().store_sized(address, word, size)

    def store_pair(self, address, first, second):
        if address not in CALL_STACK:
            self.widths.append((address, 8))
        super().store_pair(address, first, second)


def moved(calls):
    """A stub of memmove's that appends each call's ('memmove', s1, s2, n) to calls, and moves n bytes from s2 to s1
    in the machine's memory, as memmove does, which no store of the run's makes."""
    def stub(machine):
        to, source, n = machine.r[4], machine.r[5], machine.r[6]
        calls.append(('memmove', to, source, n))
        run = [machine.memory.get(source + i, 0) for i in range(n)]
        for i, byte in enumerate(run):
            machine.memory[to + i] = byte
        machine.r[0] = to
    return stub


def lines_within(start, end):
    """The address of each 32-byte line that lies wholly from start to end, in order."""
    return list(range((start + 31) & ~31, end & ~31, 32))


class RuntimeCopies(unittest.TestCase):
    """sdk/runtime's memset and memcpy, in every image, as make dc compiles them at -Os, run in tests/sh4.py. memset
    sets 12 bytes or more in system RAM by shz_memset8, which claims each whole line of the block by MOVCA.L before it
    fills it. sh4.py fills a claimed line with CLAIMED bytes, so a line the run claims and leaves part unset shows,
    where a console would show another address's cached bytes. memcpy hands SH4ZAM's copy a block of 32 bytes or more in
    system RAM whose source lies on 4, and memmove the rest: a short block, one off 4, one that overlaps its copy and
    one outside system RAM. SH4ZAM's copy runs, which must store to its block alone, and may hand memmove a run of it. A
    stub stands in for memmove, but in one test, which runs memcpy whole. Each run keeps R8 to R15, FR12 to FR15 and
    XMTRX, where Ninja keeps its current matrix, and leaves FPSCR.SZ clear and FR as it went."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        cls.linked = {}
        for source in (SET, COPY):
            obj = Path(scratch.name) / f'{Path(source).stem}.o'
            failed = compile_sh4(obj, source, '-Os')
            if failed:
                raise AssertionError(f'{source}:\n{failed}')
            cls.linked[source] = linked(obj, {})

    def machine(self, source, fr, stubs=()):
        """A machine that holds source's code, as ImageCode's call sets one up, with FPSCR.FR as fr gives it, and
        stubs, each (name, stub), standing in for the functions they name."""
        code, image, names = self.linked[source]
        machine = Copies()
        machine.code, machine.memory = code, dict(image)
        machine.stubs = {names[called]: stub for called, stub in stubs}
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        machine.fr = fr
        return machine

    def finish(self, machine, source, name, arguments):
        """Run name's code of source on arguments in machine, checking what the class says. Returns R0."""
        kept = (machine.r[8:], machine.front[12:], list(machine.xmtrx), machine.fr)
        machine.written.clear()
        returned = machine.run(self.linked[source][2][name], arguments)
        self.assertEqual((machine.r[8:], machine.front[12:], machine.xmtrx, machine.fr, machine.sz), (*kept, 0))
        return returned

    def test_memset_sets_each_byte_of_its_block_and_no_other(self):
        claimed = 0
        for start, sizes in ((BLOCK, (*range(161), 1024)), (VIDEO, (0, 1, 12, 13, 64, 100))):
            for offset in range(32):
                for n in sizes:
                    s, c = start + offset, FILLS[(offset + n) % len(FILLS)]
                    with self.subTest(s=f'{s:#x}', n=n, c=c):
                        machine = self.machine(SET, n % 2)
                        for address in range(s - 64, s + n + 64):
                            machine.memory[address] = SENTINEL
                        # memset takes c's low byte
                        self.assertEqual(self.finish(machine, SET, 'memset', (s, c | 0x12345600, n)), s)
                        self.assertEqual([machine.memory[address] for address in range(s - 64, s + n + 64)],
                                         [SENTINEL] * 64 + [c] * n + [SENTINEL] * 64)
                        self.assertEqual(sorted(machine.written - set(range(s, s + n)) - set(CALL_STACK)), [])
                        if start == BLOCK and n >= SET_PAIRS_FROM:
                            # each whole line once, and no other
                            self.assertEqual(sorted(machine.claims), lines_within(s, s + n))
                        else:
                            # outside system RAM, and for a short block, memset's own loop stores byte by byte
                            self.assertEqual((machine.claims, {size for _, size in machine.widths}),
                                             ([], {1} if n else set()))
                        claimed += len(machine.claims)
        self.assertGreater(claimed, 0)

    def copied(self, to, source, n, fr, stubbed=True):
        """Run memcpy on n bytes from source to to, each byte of the source and of 64 bytes around both blocks
        set first, with a stub for memmove where stubbed. Returns the machine, the source's bytes, and each call of
        SH4ZAM's copy and of memmove's stub, in order, as (name, s1, s2, n)."""
        machine = self.machine(COPY, fr)
        if stubbed:
            machine.stubs = {self.linked[COPY][2]['memmove']: moved(machine.calls)}
        machine.watched = {self.linked[COPY][2]['copy_by_sh4zam']: 'copy_by_sh4zam'}
        rng = random.Random(to ^ source << 8 ^ n)
        for address in (*range(to - 64, to + n + 64), *range(source - 64, source + n + 64)):
            machine.memory[address] = SENTINEL
        run = [rng.randrange(256) for _ in range(n)]
        for i, byte in enumerate(run):
            machine.memory[source + i] = byte
        self.assertEqual(self.finish(machine, COPY, 'memcpy', (to, source, n)), to)
        return machine, run, machine.calls

    def test_memcpy_hands_sh4zam_a_long_block_in_system_ram_whose_source_lies_on_4(self):
        for a, b in product(range(4), repeat=2):
            for n in (*range(41), 200, 201, 202, 203, 256, 258, 260):
                to, source = BLOCK + a, BLOCK + 0x1000 + b
                with self.subTest(to=f'{to:#x}', source=f'{source:#x}', n=n):
                    machine, run, calls = self.copied(to, source, n, n % 2)
                    taken = n >= 32 and source % 4 == 0
                    self.assertEqual(calls[:1], [('copy_by_sh4zam' if taken else 'memmove', to, source, n)])
                    # SH4ZAM's copy may hand memmove a run of its block, which it copies to the same place
                    self.assertEqual([(name, s1, s2, k) for name, s1, s2, k in calls[1:] if not taken or
                                      name != 'memmove' or not to <= s1 <= s1 + k <= to + n or s2 - source != s1 - to],
                                     [])
                    self.assertEqual([machine.memory[address] for address in range(to - 64, to + n + 64)],
                                     [SENTINEL] * 64 + run + [SENTINEL] * 64)
                    # memcpy's own code stores nothing but on the stack, and SH4ZAM's copy nothing but its block
                    block = set(range(to, to + n) if taken else ())
                    self.assertEqual(sorted(machine.written - set(CALL_STACK) - block), [])

    def test_memcpy_hands_memmove_a_block_that_overlaps_or_lies_outside_system_ram(self):
        cases = [(BLOCK + 64, BLOCK + 64 + shift, n) for n in (1, 8, 33, 200)
                 for shift in sorted({-n + 1, -1, 0, 1, n - 1}) if abs(shift) < n]
        # the store queues, in P4, area 1, and system RAM through P3, which zam_in_system_ram refuses with P4
        cases += [(to, source, n) for n in (16, 64) for to, source in (
            (STORE_QUEUES, BLOCK), (BLOCK, STORE_QUEUES), (VIDEO, BLOCK), (BLOCK, VIDEO), (VIDEO, VIDEO + 0x1000),
            (BLOCK | 0xc0000000, BLOCK + 0x1000), (BLOCK, BLOCK + 0x1000 | 0xc0000000))]
        for case, (to, source, n) in enumerate(cases):
            with self.subTest(to=f'{to:#x}', source=f'{source:#x}', n=n):
                machine, run, calls = self.copied(to, source, n, case % 2)
                self.assertEqual(calls, [('memmove', to, source, n)])
                self.assertEqual([machine.memory[address] for address in range(to, to + n)], run)
                self.assertEqual(sorted(machine.written - set(CALL_STACK)), [])
        # blocks that touch but don't overlap take SH4ZAM's copy
        for to, source in ((BLOCK + 64, BLOCK + 128), (BLOCK + 128, BLOCK + 64)):
            with self.subTest(to=f'{to:#x}', source=f'{source:#x}', n=64):
                self.assertEqual(self.copied(to, source, 64, 0)[2][:1], [('copy_by_sh4zam', to, source, 64)])

    def test_memcpy_copies_each_byte_by_sh4zam_however_its_blocks_lie(self):
        # memcpy run whole, with no stub: SH4ZAM's copy, and memmove, which takes what SH4ZAM hands back to memcpy
        # where the source lies on neither 4 nor 2 once the destination lies on 32. it claims each whole line of
        # the block where the source then lies on 8, and no line otherwise
        for a, b in product(range(32), (0, 4)):
            for n in (32, 33, 63, 64, 65, 96, 200):
                to, source = BLOCK + 0x2000 + a, BLOCK + 0x1000 + b
                with self.subTest(to=f'{to:#x}', source=f'{source:#x}', n=n):
                    machine, run = self.copied(to, source, n, n % 2, stubbed=False)[:2]
                    self.assertEqual([machine.memory[address] for address in range(to - 64, to + n + 64)],
                                     [SENTINEL] * 64 + run + [SENTINEL] * 64)
                    self.assertEqual(sorted(machine.claims), lines_within(to, to + n) if (source - to) % 8 == 0 else [])


class ScalarCopies(unittest.TestCase):
    """sdk/ninja/njMemScalar.c's copies, as make dc compiles them at -Os, run in tests/sh4.py. Each hands SH4ZAM's
    copy a block whose source and destination both lie in system RAM. SH4ZAM's copy claims each whole line of such a
    block by MOVCA.L. A block with either elsewhere, as Holly's palette is, takes the shipped loop's stores, each an
    element wide, in turn, as zam.h asks. Stubs stand in for memmove and memcpy, which SH4ZAM's copy may call. Each run
    keeps R8 to R15, FR12 to FR15 and XMTRX, and leaves FPSCR.SZ clear and FR as it went."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        obj = Path(scratch.name) / f'{Path(SCALAR).stem}.o'
        failed = compile_sh4(obj, SCALAR, '-Os')
        if failed:
            raise AssertionError(f'{SCALAR}:\n{failed}')
        cls.code, cls.image, cls.names = linked(obj, {})

    def copied(self, name, to, source, n, fr):
        """Run name on n elements from source to to, with FPSCR.FR as fr gives it, each byte of the source and of 64
        bytes around both blocks set first. Checks that to gets the source's bytes, and that the 64 bytes around it
        keep theirs. Returns the machine, and the calls memmove's and memcpy's stubs took."""
        calls = []
        machine = Copies()
        machine.code, machine.memory = self.code, dict(self.image)
        machine.stubs = {self.names[called]: moved(calls) for called in ('_memmove', '_memcpy') if called in self.names}
        machine.r = [0xdead0000 + i for i in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + i for i in range(16)] for bank in range(2)]
        machine.fr = fr
        size = n * SCALAR_WIDTHS[name]
        rng = random.Random(to ^ source << 8 ^ size)
        for address in (*range(to - 64, to + size + 64), *range(source - 64, source + size + 64)):
            machine.memory[address] = SENTINEL
        run = [rng.randrange(256) for _ in range(size)]
        for i, byte in enumerate(run):
            machine.memory[source + i] = byte
        kept = (machine.r[8:], machine.front[12:], list(machine.xmtrx), machine.fr)
        machine.written.clear()
        machine.run(self.names[name], (to, source, n))
        self.assertEqual((machine.r[8:], machine.front[12:], machine.xmtrx, machine.fr, machine.sz), (*kept, 0))
        self.assertEqual([machine.memory[address] for address in range(to - 64, to + size + 64)],
                         [SENTINEL] * 64 + run + [SENTINEL] * 64)
        return machine, calls

    def test_a_block_in_system_ram_takes_sh4zams_copy(self):
        for name, width in SCALAR_WIDTHS.items():
            n = 96 // width
            with self.subTest(name=name):
                machine, calls = self.copied(name, BLOCK, BLOCK + 0x1000, n, 0)
                self.assertEqual((calls, sorted(machine.claims)), ([], lines_within(BLOCK, BLOCK + 96)))
                self.assertEqual(sorted(machine.written - set(CALL_STACK)), list(range(BLOCK, BLOCK + 96)))

    def test_a_block_outside_system_ram_takes_the_shipped_loops_stores(self):
        # njSetPaletteData's copy to Holly's palette, njGetPaletteData's from it, and a block in area 1
        for case, (to, source) in enumerate(((PALETTE_P2, BLOCK), (BLOCK, PALETTE_P0), (VIDEO, BLOCK + 0x1000))):
            for name, width in SCALAR_WIDTHS.items():
                n = 96 // width
                with self.subTest(name=name, to=f'{to:#x}', source=f'{source:#x}'):
                    machine, calls = self.copied(name, to, source, n, case % 2)
                    self.assertEqual((calls, machine.claims), ([], []))
                    self.assertEqual(machine.widths, [(to + width * i, width) for i in range(n)])


class CalcPoints(unittest.TestCase):
    def test_current_and_explicit_matrices_with_overlapping_points(self):
        toolchain()

        # Points occupy low memory, below the matrix at V2 and the stack.
        class PointMemory(dict):
            def __init__(self, image):
                super().__init__(image)
                self.reads = set()

            def get(self, address, default=None):
                if address < V2:
                    self.reads.add(address)
                return super().get(address, default)

        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            compile_console(root / 'console.so')
            console = Console(root / 'console.so')
            sources = ('sdk/ninja/njCalcPoints.c', 'engine/dc/xmtrx.c')
            for level, terminal in product(LEVELS, (False, True)):
                if terminal:
                    elf = root / 'points-lto.elf'
                    subprocess.run([SH_ELF / 'bin/sh-elf-gcc', *gcc_flags(SH_ELF), '-Isdk/include', '-I.',
                                    '-isystem', SH4ZAM / 'include', level, '-flto', '-nostdlib', '-Wl,--gc-sections',
                                    f'-Wl,-Ttext,{TEXT:#x}', '-Wl,-e,_njCalcPoints', '-o', elf, *sources],
                                   cwd=ROOT, check=True)
                    code, image, names = read_linked(elf, {})
                    # FV4 is the second vertex of the inlined batch
                    self.assertNotIn('zam_xmtrx_transform_points', names)
                    self.assertIn(('ftrv', ['xmtrx', 'fv4']), code.values())
                else:
                    # With separate objects, the batch's fifth argument is on the stack.
                    objects = []
                    for source in sources:
                        obj = root / (Path(source).stem + '.o')
                        self.assertIsNone(compile_sh4(obj, source, level))
                        objects.append(obj)
                    obj = root / 'linked.o'
                    subprocess.run([SH_ELF / 'bin/sh-elf-ld', '-EL', '-r', '-o', obj, *objects], check=True)
                    code, image, names = linked(obj, {})
                current = [bits(i + 0.25) for i in range(16)]
                matrix = list(reversed(current))
                # results one point past their inputs, for counts even and odd, two points and a word past, and
                # before them
                for count, src, dst in ((-1, 0, 0), (0, 0, 0), (1, 0, 3), (4, 0, 12), (3, 0, 0), (2, 0, 3),
                                        (3, 0, 3), (4, 0, 3), (5, 0, 6), (3, 0, 1), (4, 3, 0)):
                    for m in (0, V2):
                        with self.subTest(level=level, terminal=terminal, count=count, src=src, dst=dst, matrix=m):
                            machine = Machine(console)
                            machine.code = code
                            machine.memory = PointMemory(image)
                            machine.r[15] = STACK
                            machine.banks[1][:] = current
                            for i, word in enumerate(matrix):
                                machine.store(V2 + 4 * i, word)
                            expected = [bits(i - 2.5) for i in range(max(src, dst) + 3 * max(count, 0))]
                            for i, word in enumerate(expected):
                                machine.store(V1 + 4 * i, word)
                            # how far each word a transform writes may lie from FTRV's: TURNED_NEAR of the matrix's
                            # largest magnitude times the sum of the point's, which bounds the sum of its products'.
                            # the others stay exactly
                            near = {}
                            turn, held = matrix if m else current, expected[src:src + 3]
                            for i in range(max(count, 0)):
                                k, after = dst + 3 * i, src + 3 * i + 3
                                point = held + [ONE]
                                reach = max(abs(host(word)) for word in turn) * sum(abs(host(word)) for word in point)
                                # the shipped body loads the next point before it stores this one's product where
                                # XMTRX holds the matrix, and after it for a matrix in memory
                                if not m:
                                    held = expected[after:after + 3]
                                expected[k:k + 3] = console.ftrv(turn, point)[:3]
                                if m:
                                    held = expected[after:after + 3]
                                near.update(dict.fromkeys(range(k, k + 3), TURNED_NEAR * max(1.0, reach)))
                            src_address = V1 + 4 * src
                            dst_address = V1 + 4 * dst
                            size = 12 * max(count, 0)
                            machine.written.clear()
                            machine.run(names['njCalcPoints'], (m, src_address, dst_address, count))
                            self.assertEqual(machine.memory.reads, set(range(src_address, src_address + size)))
                            # the run stores to the points' results alone, but on its stack, and leaves the
                            # matrix at V2 as it found it
                            writes = {address for address in machine.written if address not in CALL_STACK}
                            self.assertEqual(writes, set(range(dst_address, dst_address + size)))
                            self.assertEqual(machine.words(V2, 16), matrix)
                            for i, (got, want) in enumerate(zip(machine.words(V1, len(expected)), expected)):
                                if i in near:
                                    self.assertLessEqual(abs(host(got) - host(want)), near[i], i)
                                else:
                                    self.assertEqual(got, want, i)
                            self.assertEqual(machine.xmtrx, current)


def float_unsigned(word):
    """A float of word, an unsigned 32-bit integer, rounded toward 0."""
    return sh4.toward_zero(Fraction(word), 0)


def root(n):
    """njSqrt's root of n: FSQRT of n's magnitude, negated for an n below 0."""
    return fsqrt(n & sh4.MAGNITUDE) ^ sh4.SIGN if fgreater(ZERO, n) else fsqrt(n)


def keyed_t(keys, index, nb, frame):
    """The linear and Overhauser steps' t: frame's place from key index to the next, over the keyframes' difference,
    or over 1 where the difference isn't above 0 as a signed value. keys holds (keyframe, words) pairs."""
    key, after = keys[index][0], keys[(index + 1) % nb][0]
    difference = (after - key) & 0xffffffff
    span = float_unsigned(difference) if signed(difference) > 0 else ONE
    return fdiv(fsub(frame, float_unsigned(key)), span)


def to_float(words, angles):
    """words as floats: as they are, or converted where they are angles."""
    return [ffloat(word) for word in words] if angles else list(words)


def from_float(words, angles):
    """words as a function stores them: as they are, or truncated to angles."""
    return [ftrc(word) for word in words] if angles else list(words)


def linear(keys, index, nb, frame, angles):
    """njCnkLinearMotionF's and A's out, and their links' and the camera motion's. The image rounds each product by
    t, and fuses the product by s into the sum."""
    t = keyed_t(keys, index, nb, frame)
    s = fsub(ONE, t)
    key, after = to_float(keys[index][1], angles), to_float(keys[(index + 1) % nb][1], angles)
    return from_float([sh4.fmac(s, k, sh4.fmul(n, t)) for k, n in zip(key, after)], angles)


def linear_old(keys, index, nb, frame):
    """njCnkLinearMotionAOld's out, and its link's: the next key's angle comes within half a turn of key's first,
    by integer sums. The blend fuses as linear's does."""
    t = keyed_t(keys, index, nb, frame)
    s = fsub(ONE, t)
    out = []
    for key, after in zip(keys[index][1], keys[(index + 1) % nb][1]):
        turn = signed((after - key) & 0xffffffff)
        turn += -TURN if turn > HALF_TURN else TURN if turn < -HALF_TURN else 0
        near = (turn + key) & 0xffffffff
        out.append(ftrc(sh4.fmac(s, ffloat(key), sh4.fmul(ffloat(near), t))))
    return out


def squared_scale(out):
    """out scaled to length 1, as the quaternion blends scale it. The image rounds out[2]'s square, and fuses those
    of out[1], out[3] and out[0] into the sum, in that order."""
    length2 = sh4.fmac(out[0], out[0], sh4.fmac(out[3], out[3], sh4.fmac(out[1], out[1], sh4.fmul(out[2], out[2]))))
    scale = fdiv(ONE, fsqrt(length2))
    return [sh4.fmul(word, scale) for word in out]


def linear_q(keys, index, nb, frame):
    """njCnkLinearMotionQ's out, and its link's. The image's inner product rounds the second product, and fuses the
    first, third and fourth into the sum. Its blend fuses as linear's does."""
    t = keyed_t(keys, index, nb, frame)
    s = fsub(ONE, t)
    key, after = keys[index][1], keys[(index + 1) % nb][1]
    dot = sh4.fmac(key[3], after[3], sh4.fmac(key[2], after[2], sh4.fmac(key[0], after[0], sh4.fmul(key[1], after[1]))))
    if fgreater(ZERO, dot):
        t ^= sh4.SIGN
    return squared_scale([sh4.fmac(s, k, sh4.fmul(n, t)) for k, n in zip(key, after)])


def overhauser_weights(t):
    """The Catmull-Rom weights of the keys before, at, after and two after t's span, as C groups them."""
    t2 = sh4.fmul(t, t)
    t3 = sh4.fmul(t2, t)
    return (sh4.fmul(fsub(fsub(sh4.fmul(TWO, t2), t), t3), HALF),
            sh4.fadd(fsub(sh4.fmul(ONE_AND_HALF, t3), sh4.fmul(TWO_AND_HALF, t2)), ONE),
            sh4.fadd(fsub(sh4.fmul(HALF, t), sh4.fmul(ONE_AND_HALF, t3)), sh4.fmul(TWO, t2)),
            sh4.fmul(fsub(t3, t2), HALF))


def overhauser(keys, index, nb, frame, angles, tangents=False):
    """njCnkOverhauserMotionF's and A's out, the camera motion's, and their links' where tangents is true. The image
    rounds the product by the second weight, and fuses those by the first, third and fourth into the sum. A link's
    tangents, out[6] to [8], round the product by t / 2, and fuse the product by 1/2 - t / 2."""
    t = keyed_t(keys, index, nb, frame)
    wa, wb, wc, wd = overhauser_weights(t)
    four = [keys[(index + offset) % nb][1] for offset in (nb - 1, 0, 1, 2)]
    before, key, after, past = (to_float(words, angles) for words in four)
    out = from_float([sh4.fmac(wd, p, sh4.fmac(wc, n, sh4.fmac(wa, b, sh4.fmul(wb, k))))
                      for b, k, n, p in zip(before, key, after, past)], angles)
    if not tangents:
        return out
    t = sh4.fmul(t, HALF)
    s = fsub(HALF, t)
    if angles:
        slopes = [ftrc(sh4.fmac(ffloat((n - b) & 0xffffffff), s, sh4.fmul(ffloat((p - k) & 0xffffffff), t)))
                  for b, k, n, p in zip(*four)]
    else:
        slopes = [sh4.fmac(fsub(n, b), s, sh4.fmul(fsub(p, k), t)) for b, k, n, p in zip(*four)]
    return out + [UNSET] * 3 + slopes


def wrapped(turn):
    """A float difference of angles within half a turn, as the Old Bezier steps bring one."""
    if fgreater(turn, HALF_TURN_F):
        return fsub(turn, TURN_F)
    if not fgreater(turn, HALF_TURN_F ^ sh4.SIGN):
        return sh4.fadd(turn, TURN_F)
    return turn


def bezier(keys, index, nb, frame, kind):
    """njCnkBezierMotionF's, A's and AOld's out, by kind 'F', 'A' or 'AOld', and their links'. The image fuses
    third's product by the first tangent into the first control point. Each point rounds the product by the second
    weight, and fuses those by the first, third and fourth into the sum."""
    before, key, after, past = (keys[(index + offset) % nb] for offset in (nb - 1, 0, 1, 2))

    def span(later, earlier):
        gap = fsub(float_unsigned(later[0]), float_unsigned(earlier[0]))
        return gap if fgreater(gap, ZERO) else ONE

    span1, span2, span0 = span(after, key), span(past, after), span(key, before)
    t = fdiv(fsub(frame, float_unsigned(key[0])), span1)
    third = sh4.fmul(span1, THIRD)
    bias2 = fdiv(span1, sh4.fadd(span2, span1))
    bias0 = fdiv(span1, sh4.fadd(span0, span1))
    s = fsub(ONE, t)
    t2, s2 = sh4.fmul(t, t), sh4.fmul(s, s)
    b3, b0 = sh4.fmul(t, t2), sh4.fmul(s, s2)
    b1, b2 = sh4.fmul(sh4.fmul(t, s2), THREE), sh4.fmul(sh4.fmul(t2, s), THREE)
    out = []
    for b, k, n, p in zip(before[1], key[1], after[1], past[1]):
        if kind == 'F':
            d1, d0, d2 = fsub(n, k), fsub(k, b), fsub(p, n)
        else:
            d0, d2 = ffloat((k - b) & 0xffffffff), ffloat((p - n) & 0xffffffff)
            d1 = ffloat((n - k) & 0xffffffff) if kind == 'A' else fsub(ffloat(n), ffloat(k))
            k, n = ffloat(k), ffloat(n)
            if kind == 'AOld':
                d1 = wrapped(d1)
                n = sh4.fadd(d1, k)
                d0, d2 = wrapped(d0), wrapped(d2)
        if index == nb - 2:
            tangent0 = sh4.fadd(fdiv(sh4.fmul(fsub(ONE, bias0), d1), span1), fdiv(sh4.fmul(bias0, d0), span0))
            tangent1 = fsub(fdiv(sh4.fmul(sh4.fadd(bias0, ONE), d1), span1), fdiv(sh4.fmul(bias0, d0), span0))
        elif index == 0:
            tangent0 = fsub(fdiv(sh4.fmul(sh4.fadd(bias2, ONE), d1), span1), fdiv(sh4.fmul(bias2, d2), span2))
            tangent1 = sh4.fadd(fdiv(sh4.fmul(fsub(ONE, bias2), d1), span1), fdiv(sh4.fmul(bias2, d2), span2))
        else:
            tangent0 = sh4.fadd(fdiv(sh4.fmul(fsub(ONE, bias0), d1), span1), fdiv(sh4.fmul(bias0, d0), span0))
            tangent1 = sh4.fadd(fdiv(sh4.fmul(fsub(ONE, bias2), d1), span1), fdiv(sh4.fmul(bias2, d2), span2))
        c1 = sh4.fmac(tangent0, third, k)
        c2 = fsub(n, sh4.fmul(third, tangent1))
        point = sh4.fmac(b3, n, sh4.fmac(b2, c2, sh4.fmac(b0, k, sh4.fmul(b1, c1))))
        out.append(point if kind == 'F' else ftrc(point))
    return out


def blend(name, values, rate):
    """The out of njCnkLinearIntF, Q, A or AOld, or njCnkHermiteIntF or A, at rate between the two slots' values.
    The image's linear blends round one product of each sum, and fuse the other: out[0]'s by t, the others' by s.
    The quaternion's inner product rounds the third product, and fuses the second, fourth and first. Hermite's
    out[0] rounds the product by h2, and fuses those by h1, h3 and h0. Its out[1] and out[2] round the product by
    h1, and fuse those by h0, h2 and h3."""
    t, s = rate, fsub(ONE, rate)
    angles = name.endswith(('A', 'AOld'))
    v = to_float(values, angles)
    if name == 'njCnkLinearIntQ':
        dot = sh4.fmac(v[0], v[4], sh4.fmac(v[3], v[7], sh4.fmac(v[1], v[5], sh4.fmul(v[2], v[6]))))
        if fgreater(ZERO, dot):
            t ^= sh4.SIGN
        return squared_scale([sh4.fmac(t, v[4], sh4.fmul(v[0], s))] +
                             [sh4.fmac(s, v[i], sh4.fmul(v[i + 4], t)) for i in (1, 2, 3)])
    if name == 'njCnkLinearIntAOld':
        near = []
        for i in range(3):
            turn = signed((values[i + 3] - values[i]) & 0xffffffff)
            turn += -TURN if turn > HALF_TURN else TURN if turn < -HALF_TURN else 0
            near.append(ffloat((turn + values[i]) & 0xffffffff))
        return [ftrc(sh4.fmac(s, v[i], sh4.fmul(near[i], t))) for i in range(3)]
    if name.startswith('njCnkLinearInt'):
        return from_float([sh4.fmac(t, v[3], sh4.fmul(v[0], s))] +
                          [sh4.fmac(s, v[i], sh4.fmul(v[i + 3], t)) for i in (1, 2)], angles)
    t2 = sh4.fmul(rate, rate)
    t3 = sh4.fmul(t2, rate)
    h0 = sh4.fadd(fsub(sh4.fmul(TWO, t3), sh4.fmul(THREE, t2)), ONE)
    h1 = fsub(sh4.fmul(THREE, t2), sh4.fmul(TWO, t3))
    h2 = sh4.fadd(fsub(rate, sh4.fmul(TWO, t2)), t3)
    h3 = fsub(t3, t2)
    return from_float([sh4.fmac(h0, v[0], sh4.fmac(h3, v[9], sh4.fmac(h1, v[3], sh4.fmul(h2, v[6]))))] +
                      [sh4.fmac(h3, v[i + 9], sh4.fmac(h2, v[i + 6], sh4.fmac(h0, v[i], sh4.fmul(h1, v[i + 3]))))
                       for i in (1, 2)], angles)


def about_axes(ang, zxy):
    """njAng2Quat's angles about x, y and z: ang[0], ang[1] and ang[2], but ang[2] and ang[1] where zxy isn't 0."""
    return (ang[0], ang[2], ang[1]) if zxy else tuple(ang)


def turn_of(ang, zxy):
    """njAng2Quat's rotation of ang as host doubles, w first: the product of the turns' quaternions about x, y and z,
    in that order."""
    q = (1.0, 0.0, 0.0, 0.0)
    for axis, angle in enumerate(about_axes(ang, zxy)):
        half = math.pi * (angle & 0xffff) / TURN
        turn = [math.cos(half), 0.0, 0.0, 0.0]
        turn[axis + 1] = math.sin(half)
        (w1, x1, y1, z1), (w2, x2, y2, z2) = q, turn
        q = (w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2, w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2,
             w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2, w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2)
    return q


def rotation(q):
    """The nine floats of the matrix of the turn by the unit quaternion q, w first. A quaternion and its negation give
    the same matrix, and 0 gives the identity."""
    w, x, y, z = q
    return [1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y),
            2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x),
            2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]


def ang2quat(console, ang, zxy):
    """njAng2Quat's quaternion of ang, by njSin's and njCos's FSCA. The image takes the cosines' products by c[2]
    into the first sum by FMACs, and fuses the product by s[2] into q[1]'s sum, and that by s[0] into q[3]'s."""
    about_x, about_y, about_z = about_axes(ang, zxy)
    (s0, c0), (s1, c1), (s2, c2) = (console.fsca(angle & 0xffff) for angle in (about_z, about_y, about_x))
    total = sh4.fadd(sh4.fmac(c2, c0, sh4.fmac(c2, c1, fsub(sh4.fmul(c0, c1), sh4.fmul(sh4.fmul(s0, s1), s2)))),
                     ONE)
    re = sh4.fmul(fsqrt(total), HALF)
    scale = fdiv(QUARTER, re)
    return [re,
            sh4.fmul(scale, sh4.fmac(s2, sh4.fadd(c0, c1), sh4.fmul(sh4.fmul(s0, s1), c2))),
            sh4.fmul(scale, sh4.fadd(fsub(sh4.fmul(sh4.fmul(c0, s1), c2), sh4.fmul(s0, s2)), s1)),
            sh4.fmul(scale, sh4.fmac(s0, sh4.fadd(c1, c2), sh4.fmul(sh4.fmul(c0, s1), s2)))]


def distance_p2p(p1, p2):
    """The shipped njDistanceP2P's distance, which njCollisionCheckBC calls: 0 for a squared distance under 0.025F,
    else its root. It rounds the square of y's difference, and fuses x's and then z's."""
    dx, dy, dz = (fsub(a, b) for a, b in zip(p1, p2))
    squared = sh4.fmac(dz, dz, sh4.fmac(dx, dx, sh4.fmul(dy, dy)))
    return ZERO if fgreater(TOLERANCE, squared) else root(squared)


def collision(box, c1, c2, r):
    """njCollisionCheckBC's result for box's eight corners and the capsule from c1 to c2 of radius r, as the shipped
    code works it out where njCheckBBox passes. Each sum of three products rounds the second product, and fuses the
    first and then the third into it. A face's normal fuses its second product into its first, negated. Each point a
    direction times t places fuses the product into the sum."""
    def sum3(a, b, c, d, e, f):
        return sh4.fmac(e, f, sh4.fmac(a, b, sh4.fmul(c, d)))

    def minus(a, b):
        return [fsub(x, y) for x, y in zip(a, b)]

    def unit(v):
        scale = fdiv(ONE, root(sum3(v[0], v[0], v[1], v[1], v[2], v[2])))
        return [sh4.fmul(x, scale) for x in v]

    def distance(a, b):
        d = minus(a, b)
        return root(sum3(d[0], d[0], d[1], d[1], d[2], d[2]))

    def within(a, b):
        return not fgreater(a, b)

    length = distance_p2p(c1, c2)
    axis = unit(minus(c2, c1))
    normals = []
    for corner in CORNERS:
        e1, e2 = minus(box[corner[1]], box[corner[0]]), minus(box[corner[2]], box[corner[0]])
        normals.append(unit([sh4.fmac(e1[2], e2[1], sh4.fmul(e1[1], e2[2]) ^ sh4.SIGN),
                             sh4.fmac(e1[0], e2[2], sh4.fmul(e1[2], e2[0]) ^ sh4.SIGN),
                             sh4.fmac(e1[1], e2[0], sh4.fmul(e1[0], e2[1]) ^ sh4.SIGN)]))
    inside, near, behind, total = [True, True], [0, 0], [0, 0], [ZERO, ZERO]
    for face, corner in enumerate(CORNERS):
        n = normals[face]
        v = [box[k] for k in corner]
        offset = fsub(fsub(sh4.fmul(n[0] ^ sh4.SIGN, v[0][0]), sh4.fmul(n[1], v[0][1])), sh4.fmul(n[2], v[0][2]))
        if fgreater(sum3(axis[0], n[0], axis[1], n[1], axis[2], n[2]) & sh4.MAGNITUDE, TOLERANCE):
            t = sh4.fadd(sum3(n[0], c1[0], n[1], c1[1], n[2], c1[2]), offset)
            t = fdiv(t ^ sh4.SIGN, sum3(n[0], axis[0], n[1], axis[1], n[2], axis[2]))
            p = [sh4.fmac(axis[k], t, c1[k]) for k in range(3)]
            to_c1, to_c2 = distance(p, c1), distance(p, c2)
            whole, edges, corners, inner = True, 0, 0, 0
            for k in range(4):
                a, b = v[k], v[(k + 1) % 4]
                edge, along = minus(a, b), minus(p, a)
                t = fdiv(sum3(edge[0], along[0], edge[1], along[1], edge[2], along[2]),
                         sum3(edge[0], edge[0], edge[1], edge[1], edge[2], edge[2]))
                q = [sh4.fmac(edge[j], t, a[j]) for j in range(3)]
                d = unit(minus(q, p))
                across = normals[ACROSS[face][k]]
                off = [fsub(across[j], d[j]) & sh4.MAGNITUDE for j in range(3)]
                segment = sh4.fadd(fsub(to_c1, length), to_c2) & sh4.MAGNITUDE
                if all(within(x, TOLERANCE) for x in off) and (
                        within(to_c1, r) or within(to_c2, r) or within(segment, TOLERANCE)):
                    inner += 1
                    continue
                whole = False
                to_a, to_b, edge_length = distance(a, q), distance(b, q), distance(a, b)
                nearer = to_c1 if fgreater(to_c2, to_c1) else to_c2
                reach = root(fsub(sh4.fmul(r, r), sh4.fmul(nearer, nearer)))
                if within(fsub(sh4.fadd(to_a, to_b), TOLERANCE), sh4.fadd(edge_length, TOLERANCE)):
                    edges += fgreater(reach, distance(p, q))
                else:
                    to_a, to_b = distance(a, p), distance(b, p)
                    corners += within(to_a, reach) or within(to_b, reach)
            if whole or edges + inner == 4 or corners + inner == 4:
                return 1
        nn = sum3(n[0], n[0], n[1], n[1], n[2], n[2])
        for end, c in enumerate((c1, c2)):
            t = fdiv(sh4.fadd(sum3(n[0], c[0], n[1], c[1], n[2], c[2]), offset) ^ sh4.SIGN, nn)
            foot = [sh4.fmac(n[j], t, c[j]) for j in range(3)]
            down = unit(minus(foot, c))
            if all(within(fsub(n[j], down[j]) & sh4.MAGNITUDE, TOLERANCE) for j in range(3)):
                behind[end] += 1
            else:
                inside[end] = False
                to_foot = distance(c, foot)
                near[end] += within(to_foot, r)
                total[end] = sh4.fadd(total[end], to_foot)
    if any(inside) or behind[0] + near[0] == 6 or behind[1] + near[1] == 6:
        reach2 = sh4.fmul(sh4.fmul(r, r), TWO)
        if any(near[end] == 2 and fgreater(reach2, sh4.fmul(total[end], total[end])) for end in (0, 1)):
            return 1
        if near[0] < 2 or near[1] < 2:
            return 1
    return 0


# SH4ZAM's SH-4 back end, as make dc archives it, built once for the run, and libgcc: their paths and the names they
# define
SH4ZAM_BACK_END = []


def sh4zam_back_end():
    """SH4ZAM's SH-4 back end as an archive, its C under config/gcc.mk's GCC_SH4ZAM_FLAGS, as make dc builds
    build/dc/sh4zam/libsh4zam.a, and libgcc, as an image's link takes both, and the names they define. The first
    call builds the archive."""
    if not SH4ZAM_BACK_END:
        scratch = tempfile.TemporaryDirectory()
        tools, objects = SH_ELF / 'bin', []
        flags = [*gcc_flags(SH_ELF, 'GCC_SH4ZAM_FLAGS'), '-isystem', str(SH4ZAM / 'include')]
        for source in sorted((SH4ZAM / 'source/sh4').iterdir()):
            if source.suffix not in ('.c', '.s'):
                continue
            obj = Path(scratch.name) / f'{source.stem}.o'
            subprocess.run([str(tools / 'sh-elf-gcc'), *flags, '-c', '-o', str(obj), str(source)], cwd=ROOT,
                           check=True)
            objects.append(str(obj))
        archive = Path(scratch.name) / 'libsh4zam.a'
        subprocess.run([str(tools / 'sh-elf-ar'), 'rcs', str(archive), *objects], check=True)
        libgcc = subprocess.run([str(tools / 'sh-elf-gcc'), '-ml', '-m4-single-only', '-print-libgcc-file-name'],
                                stdout=subprocess.PIPE, text=True, check=True).stdout.strip()
        defined = subprocess.run([str(tools / 'sh-elf-nm'), '-g', '--defined-only', str(archive), libgcc],
                                 stdout=subprocess.PIPE, text=True, check=True).stdout
        SH4ZAM_BACK_END.extend((scratch, [str(archive), libgcc],
                                {line.split()[-1] for line in defined.splitlines() if len(line.split()) == 3}))
    return SH4ZAM_BACK_END[1], SH4ZAM_BACK_END[2]


def linked(obj, stubs):
    """obj linked at TEXT, as Order's machine runs it, with SH4ZAM's back end for the names it defines: each name
    stubs gives at a stub's address, and each other name the link takes at its own in DATA. Returns the code by
    address, the bytes of the code and data by address, and the address of each name the link holds."""
    tools = SH_ELF / 'bin'
    archive, provided = sh4zam_back_end()
    taken = [name for name in subprocess.run([str(tools / 'sh-elf-nm'), '-u', str(obj)], stdout=subprocess.PIPE,
                                             text=True, check=True).stdout.split() if name != 'U']
    elf = obj.with_suffix('.elf')
    while True:
        names = {name: STUBS + 16 * sorted(stubs).index(name) if name in stubs else DATA + 256 * i
                 for i, name in enumerate(name for name in taken if name in stubs or name not in provided)}
        made = subprocess.run([str(tools / 'sh-elf-ld'), '-EL', '-N', '-e', '0', f'-Ttext={TEXT:#x}', '-o', str(elf),
                               str(obj), *archive,
                               *(f'--defsym={name}={address:#x}' for name, address in names.items())],
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        # a member of the back end the link takes may need a name the object doesn't
        needed = sorted(set(re.findall(r"undefined reference to `([^']+)'", made.stdout)) - set(taken))
        if not made.returncode or not needed:
            break
        taken += needed
    if made.returncode:
        raise AssertionError(f'{obj}: the link fails:\n{made.stdout}')
    return read_linked(elf, names)


def link_game_test(root, entry, *sources):
    """Compile the game sources together under the link-time optimizer. The caller supplies inputs from memory."""
    elf = root / (entry + '.elf')
    subprocess.run([SH_ELF / 'bin/sh-elf-gcc', *gcc_flags(SH_ELF), '-Isdk/include', '-I.', '-I', root, '-Isrc',
                    '-Imodules', '-isystem', SH4ZAM / 'include', *gcc_flags(SH_ELF, 'GCC_LTO_LINK'), '-nostdlib',
                    '-Wl,--gc-sections', f'-Wl,-Ttext,{TEXT:#x}', f'-Wl,-e,_{entry}', '-o', elf, *sources, '-lgcc'],
                   cwd=ROOT, check=True)
    return read_linked(elf, {})


def read_linked(elf, names):
    """Read the SH-4 instructions and memory actually placed in the final ELF."""
    tools = SH_ELF / 'bin'
    image = elf.with_suffix('.bin')
    subprocess.run([str(tools / 'sh-elf-objcopy'), '-O', 'binary', '--only-section=.text', '--only-section=.rodata',
                    '--only-section=.data', str(elf), str(image)], check=True)
    listing = subprocess.run([str(tools / 'sh-elf-objdump'), '-d', str(elf)], stdout=subprocess.PIPE, text=True,
                             check=True).stdout
    code = {}
    for line in listing.splitlines():
        found = re.match(r'([0-9a-f]+) <_(\w+)>:', line)
        if found:
            names[found[2]] = int(found[1], 16)
            continue
        row = sh4.LINE.match(line)
        if row:
            operands = re.sub(r'\s*<[^>]*>', '', row[5].partition('!')[0]).strip()
            code[int(row[1], 16)] = (row[4], [part.strip() for part in sh4.OPERANDS.split(operands)]
                                     if operands else [])
    return code, dict(enumerate(image.read_bytes(), TEXT)), names


def udivide(machine):
    """libgcc's ___udivsi3_i4i: R0 gets R4 over R5, unsigned."""
    machine.r[0] = machine.r[4] // machine.r[5]


def copy_bytes(machine):
    """memcpy: R6 bytes from R5 to R4, which R0 returns, each a store of the machine's."""
    for i in range(machine.r[6]):
        machine.store_sized(machine.r[4] + i, machine.memory.get(machine.r[5] + i, 0), 1)
    machine.r[0] = machine.r[4]


def set_bytes(machine):
    """memset: R6 bytes at R4 set to R5's low byte, each a store of the machine's, R4 returned in R0."""
    for i in range(machine.r[6]):
        machine.store_sized(machine.r[4] + i, machine.r[5], 1)
    machine.r[0] = machine.r[4]


def passes(machine):
    """njCheckBBox, which the test lets pass."""
    machine.r[0] = 1


def distance_between(machine):
    """njDistanceP2P, as distance_p2p works it out."""
    machine.front[0] = distance_p2p(machine.words(machine.r[4], 3), machine.words(machine.r[5], 3))


# what stands in for each function the fused functions call: njCollisionCheckBC's box and capsule bounds, which
# njCheckBBox would test, it leaves alone
CALLED = {'___udivsi3_i4i': udivide, '_memcpy': copy_bytes, '_njCheckBBox': passes,
          '_njGetBoxMinMax': lambda machine: None, '_njGetCapsuleMinMax': lambda machine: None,
          '_njDistanceP2P': distance_between}
# each keyed function: the bytes its key takes, the words it reads of each, what they are, and its reference as
# (keys, index, nb, frame) -> out
KEYED = {
    'njCnkLinearMotionF': (16, 3, 'float', lambda *key: linear(*key, False)),
    'njCnkLinearMotionA': (16, 3, 'angle', lambda *key: linear(*key, True)),
    'njCnkLinearMotionQ': (20, 4, 'unit', linear_q),
    'njCnkLinearMotionAOld': (16, 3, 'angle', linear_old),
    'njCnkOverhauserMotionF': (16, 3, 'float', lambda *key: overhauser(*key, False)),
    'njCnkOverhauserMotionA': (16, 3, 'angle', lambda *key: overhauser(*key, True)),
    'njCnkBezierMotionF': (16, 3, 'float', lambda *key: bezier(*key, 'F')),
    'njCnkBezierMotionA': (16, 3, 'angle', lambda *key: bezier(*key, 'A')),
    'njCnkBezierMotionAOld': (16, 3, 'angle', lambda *key: bezier(*key, 'AOld')),
    'njCnkLinearMotLinkF': (16, 3, 'float', lambda *key: linear(*key, False)),
    'njCnkLinearMotLinkA': (16, 3, 'angle', lambda *key: linear(*key, True)),
    'njCnkLinearMotLinkQ': (20, 4, 'unit', linear_q),
    'njCnkLinearMotLinkAOld': (16, 3, 'angle', linear_old),
    'njCnkOverhauserMotLinkF': (16, 3, 'float', lambda *key: overhauser(*key, False, True)),
    'njCnkOverhauserMotLinkA': (16, 3, 'angle', lambda *key: overhauser(*key, True, True)),
    'njCnkBezierMotLinkF': (16, 3, 'float', lambda *key: bezier(*key, 'F')),
    'njCnkBezierMotLinkA': (16, 3, 'angle', lambda *key: bezier(*key, 'A')),
    'njCnkBezierMotLinkAOld': (16, 3, 'angle', lambda *key: bezier(*key, 'AOld')),
    'linear_angle': (8, 1, 'angle', lambda *key: linear(*key, True)),
    'linear_vector': (16, 3, 'float', lambda *key: linear(*key, False)),
    'overhauser_vector': (16, 3, 'float', lambda *key: overhauser(*key, False)),
}
# the value blends: how many words of values each reads, and what they are
BLENDS = {'njCnkLinearIntF': (6, 'float'), 'njCnkLinearIntQ': (8, 'unit'), 'njCnkLinearIntA': (6, 'angle'),
          'njCnkLinearIntAOld': (6, 'angle'), 'njCnkHermiteIntF': (12, 'float'), 'njCnkHermiteIntA': (12, 'angle')}
# where each source's keyed functions read the frame: the info and the slot, which _nj_mot_current_data_ names for a
# link's
FRAMES = {'sdk/ninja/njCnkMotSrc.c': ('__nj_motion_data_info_', 0),
          'sdk/ninja/njCnkMotLinkSrc.c': ('__nj_motlink_data_info_', 1),
          'sdk/ninja/njCameraMotion.c': ('__nj_cmotion_data_info_', 0)}


class Order(unittest.TestCase):
    """GCC's code of the motion interpolators, the blends, njAng2Quat and njCollisionCheckBC, as make dc compiles
    them, near a reference written from the order of the image's sums using sh4.py's FMUL and FMAC in round-toward-zero
    mode, and njCollisionCheckBC to the image's hit or miss. njAng2Quat also runs near half a turn, where the image's
    sums lose the turn, against the turn its angles give. Each runs in tests/sh4.py at each of LEVELS, but for
    njCollisionCheckBC, at -Os alone, where -O2's copy of its tables calls into libgcc."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        library = Path(scratch.name) / 'console.so'
        compile_console(library)
        cls.console = Console(library)
        cls.linked = {}
        for level in LEVELS:
            for source in ('sdk/ninja/njCollisionCheckBC.c', *MOTION, 'sdk/ninja/njCnkShapeSrc.c'):
                obj = Path(scratch.name) / f'{Path(source).stem}{level}.o'
                failed = compile_sh4(obj, source, level)
                if failed:
                    raise AssertionError(f'{source} at {level}:\n{failed}')
                cls.linked[level, source] = linked(obj, CALLED)

    def setUp(self):
        self.random = random.Random(0x5ca1e)

    def assert_near(self, got, want, kind, read):
        """got's words come within MOTION_NEAR of want's floats, or ANGLE_NEAR of its angles, and the rest, and
        each word of want's that is UNSET, stay UNSET. read holds the words the function read, whose largest
        magnitude scales the floats' tolerance."""
        self.assertEqual(got[len(want):], [UNSET] * (len(got) - len(want)))
        self.assertEqual([have for have, expected in zip(got, want) if expected == UNSET], want.count(UNSET) * [UNSET])
        if kind == 'angle':
            for have, expected in zip(got, want):
                self.assertLessEqual(abs((have - expected + 2 ** 31) % 2 ** 32 - 2 ** 31), ANGLE_NEAR)
            return
        near = MOTION_NEAR * max([1.0, *(abs(float_of(word)) for word in read)])
        for have, expected in zip(got, want):
            self.assertLessEqual(abs(float_of(have) - float_of(expected)), near)

    def run_fused(self, level, source, name, arguments, floats=(), memory=(), machine_class=None):
        """Run name's code in source's object at level, as Helpers.call runs a function, on machine_class, Machine
        unless it says, with CALLED's stubs at the names they stand for. memory gives (address, words) to put
        first. Returns the machine."""
        code, image, names = self.linked[level, source]
        machine = (machine_class or Machine)(self.console)
        machine.code = code
        machine.memory = dict(image)
        machine.stubs = {names[name]: stub for name, stub in CALLED.items() if name in names}
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        for address, words in memory:
            for i, word in enumerate(words):
                machine.store(address + 4 * i, word)
        kept = (machine.r[8:], machine.banks[0][12:])
        machine.run(names[name], arguments, floats)
        self.assertEqual((machine.r[8:], machine.front[12:], machine.sz, machine.fr), (*kept, 0, 0))
        return machine

    def test_shape_vertices_come_near_the_shipped_blend(self):
        # Cannon's Core's pipe at frame 2.5, between its first two shape keys.
        first = [bits(-25.0), 0, 0]
        second = [bits(-25.0), 0, 0xc21f26ca]
        rate = fdiv(bits(2.5), bits(19.0))
        weight = fsub(ONE, rate)
        for axis in range(3):
            expected = [sh4.fmac(a, weight, sh4.fmul(b, rate)) for a, b in zip(first, second)]
            for level in LEVELS:
                with self.subTest(level=level, axis=axis):
                    machine = self.run_fused(level, 'sdk/ninja/njCnkShapeSrc.c', 'njCnkInterpolatesF3',
                                             [V1, V2, OUT], [rate], [(V1, first), (V2, second), (OUT, [UNSET] * 4)])
                    self.assert_near(machine.words(OUT, 4), expected, 'float', first + second)
            first = first[1:] + first[:1]
            second = second[1:] + second[:1]

    def word(self, kind):
        """A random word of kind: a float from -300 to 300, one of a unit quaternion's from -1 to 1, or an angle of
        up to one and a half turns either way."""
        if kind == 'float':
            return bits(self.random.uniform(-300.0, 300.0))
        if kind == 'unit':
            return bits(self.random.uniform(-1.0, 1.0))
        return self.random.randrange(-3 * HALF_TURN, 3 * HALF_TURN) & 0xffffffff

    def test_value_blends_come_near_the_shipped_sums(self):
        for level in LEVELS:
            for name, (count, kind) in BLENDS.items():
                for case in range(SUMS):
                    values = [self.word(kind) for _ in range(count)]
                    rate = bits(self.random.uniform(0.0, 1.0))
                    with self.subTest(level=level, name=name, case=case):
                        machine = self.run_fused(level, 'sdk/ninja/njCnkMotLinkSrc.c', name, [KEYS, OUT], [rate],
                                                 [(KEYS, values), (OUT, [UNSET] * 12)])
                        out = blend(name, values, rate)
                        self.assert_near(machine.words(OUT, 12), out, kind, values)

    def test_ang2quat_comes_near_the_shipped_sums(self):
        # GCC's quaternion may be the shipped one's negation, the same turn
        for level in LEVELS:
            for case in range(SUMS):
                ang = [self.random.getrandbits(32) for _ in range(3)]
                zxy = case % 2
                try:
                    out = ang2quat(self.console, ang, zxy)
                except sh4.Unmodeled:
                    continue
                with self.subTest(level=level, case=case, ang=ang, zxy=zxy):
                    machine = self.run_fused(level, 'sdk/ninja/njCnkMotLinkSrc.c', 'njAng2Quat', [KEYS, OUT, zxy],
                                             memory=[(KEYS, ang), (OUT, [UNSET] * 4)])
                    got = machine.words(OUT, 4)
                    if sum(float_of(a) * float_of(b) for a, b in zip(got, out)) < 0:
                        out = [word ^ sh4.SIGN for word in out]
                    self.assert_near(got, out, 'float', [ONE])

    def test_ang2quat_turns_half_a_turn(self):
        # half a turn about each axis, alone or with another's, and turns a unit or two either side, where the shipped
        # sums divide by 0. The quaternion must be finite, of unit length, and turn as ang does
        cases = []
        for axis, other, step in product(range(3), range(3), (-2, -1, 0, 1, 2)):
            ang = [0, 0, 0]
            ang[axis] = HALF_TURN + step
            if other != axis:
                ang[other] = HALF_TURN + TURN
            cases.append(ang)
        for level, ang, zxy in product(LEVELS, cases, (0, 1)):
            with self.subTest(level=level, ang=ang, zxy=zxy):
                machine = self.run_fused(level, 'sdk/ninja/njCnkMotLinkSrc.c', 'njAng2Quat', [KEYS, OUT, zxy],
                                         memory=[(KEYS, ang), (OUT, [UNSET] * 4)])
                got = machine.words(OUT, 4)
                self.assertFalse(nonfinite(*got))
                q = [float_of(word) for word in got]
                self.assertLessEqual(abs(sum(part * part for part in q) - 1.0), MOTION_NEAR)
                for have, expected in zip(rotation(q), rotation(turn_of(ang, zxy))):
                    self.assertLessEqual(abs(have - expected), MOTION_NEAR)

    def test_keyed_interpolators_come_near_the_shipped_sums(self):
        for level in LEVELS:
            for source, names_of in MOTION.items():
                if source not in FRAMES:
                    continue
                info, slot = FRAMES[source]
                for name in sorted(set(names_of) & set(KEYED)):
                    size, count, kind, reference = KEYED[name]
                    for case in range(SUMS):
                        nb = self.random.randrange(3, 7)
                        frames = sorted(self.random.sample(range(400), nb))
                        if case % 5 == 0:
                            frames[1] = frames[0]
                        keys = [(frame, [self.word(kind) for _ in range(count)]) for frame in frames]
                        index = case % nb
                        start = frames[index]
                        frame = bits(self.random.uniform(start, max(frames[(index + 1) % nb], start + 1)))
                        names = self.linked[level, source][2]
                        memory = [(KEYS + size * i, [key, *words]) for i, (key, words) in enumerate(keys)]
                        memory += [(OUT, [UNSET] * 12), (names[info] + MOTION_INFO * slot + FRAME, [frame])]
                        if slot:
                            memory.append((names['__nj_mot_current_data_'], [slot]))
                        out = reference(keys, index, nb, frame)
                        with self.subTest(level=level, name=name, case=case, index=index, nb=nb):
                            machine = self.run_fused(level, source, name, [KEYS, index, nb, OUT], memory=memory)
                            self.assert_near(machine.words(OUT, 12), out, kind,
                                             [word for _, words in keys for word in words])

    def test_camera_overhauser_comes_near_the_shipped_sum(self):
        source = 'sdk/ninja/njCameraMotion.c'
        info, slot = FRAMES[source]
        size, count, kind, reference = KEYED['overhauser_vector']
        for level in LEVELS:
            for case in range(SUMS):
                nb = self.random.randrange(3, 7)
                frames = sorted(self.random.sample(range(400), nb))
                if case % 5 == 0:
                    frames[1] = frames[0]
                keys = [(frame, [self.word(kind) for _ in range(count)]) for frame in frames]
                index = case % nb
                start = frames[index]
                frame = bits(self.random.uniform(start, max(frames[(index + 1) % nb], start + 1)))
                names = self.linked[level, source][2]
                memory = [(KEYS + size * i, [key, *words]) for i, (key, words) in enumerate(keys)]
                memory += [(OUT, [UNSET] * 12), (names[info] + MOTION_INFO * slot + FRAME, [frame])]
                out = reference(keys, index, nb, frame)
                near = TURNED_NEAR * max(abs(float_of(word)) for _, words in keys for word in words)
                with self.subTest(level=level, case=case, index=index, nb=nb):
                    machine = self.run_fused(level, source, 'overhauser_vector', [KEYS, index, nb, OUT],
                                             memory=memory)
                    got = machine.words(OUT, 12)
                    self.assertEqual(got[len(out):], [UNSET] * (12 - len(out)))
                    for have, want in zip(got, out):
                        self.assertLessEqual(abs(float_of(have) - float_of(want)), near)

    def test_collision_check_hits_where_the_shipped_code_does(self):
        # each run's result. GCC's code works out a root before it knows that it needs it, so a root may be of a
        # negative, which Speculating gives as the console does
        source = 'sdk/ninja/njCollisionCheckBC.c'
        for case in range(COLLISIONS):
            size = [self.random.uniform(1.0, 40.0) for _ in range(3)]
            center = [self.random.uniform(-50.0, 50.0) for _ in range(3)]
            turn = [self.random.uniform(-math.pi, math.pi) for _ in range(2)]
            box = []
            for x, y, z in ((-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1),
                            (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)):
                x, y, z = x * size[0], y * size[1], z * size[2]
                x, y = x * math.cos(turn[0]) - y * math.sin(turn[0]), x * math.sin(turn[0]) + y * math.cos(turn[0])
                y, z = y * math.cos(turn[1]) - z * math.sin(turn[1]), y * math.sin(turn[1]) + z * math.cos(turn[1])
                box.append([bits(center[0] + x), bits(center[1] + y), bits(center[2] + z)])
            reach = max(size)
            c1 = [bits(center[k] + self.random.uniform(-1.3, 1.3) * reach) for k in range(3)]
            c2 = [bits(sh4.exact(c1[k]) + self.random.uniform(-1.0, 1.0) * reach) for k in range(3)]
            r = bits(self.random.uniform(0.05, 0.6) * reach)
            result = collision(box, c1, c2, r)
            with self.subTest(case=case):
                machine = self.run_fused('-Os', source, 'njCollisionCheckBC', [BOX, CAPSULE],
                                         memory=[(BOX, [word for corner in box for word in corner]),
                                                 (CAPSULE, c1 + c2 + [r])], machine_class=Speculating)
                self.assertEqual(machine.r[0], result)

    def test_collision_check_takes_a_direction_of_0_as_the_shipped_code_does(self):
        # a capsule whose ends coincide has an axis of 0; on the NONMATCHING side the zero-axis guard clears axis to 0
        # instead of dividing by 0 in NORMALIZE, so the face test skips cleanly and hits depend on vertex/edge checks.
        # with both ends at a corner, or within r above a face, it hits; just off the corner it misses
        source = 'sdk/ninja/njCollisionCheckBC.c'
        box = [[bits(x), bits(y), bits(z)] for x, y, z in (
            (-2.0, 2.0, 2.0), (-2.0, 2.0, -2.0), (2.0, 2.0, -2.0), (2.0, 2.0, 2.0),
            (-2.0, -2.0, 2.0), (-2.0, -2.0, -2.0), (2.0, -2.0, -2.0), (2.0, -2.0, 2.0))]
        for end, result in (((-2.0, 2.0, 2.0), 1), ((-2.5, 2.5, 2.5), 0), ((0.5, 2.25, 0.5), 1)):
            c = [bits(k) for k in end]
            with self.subTest(end=end):
                machine = self.run_fused('-Os', source, 'njCollisionCheckBC', [BOX, CAPSULE],
                                         memory=[(BOX, [word for corner in box for word in corner]),
                                                 (CAPSULE, c + c + [HALF])], machine_class=Specials)
                self.assertEqual(machine.r[0], result)


def quaternion_cases(rng, count):
    """A case of njQuaternionEx for each of EDGES and count more, as (qua, xmtrx): qua's real and imaginary parts,
    and XMTRX's sixteen floats, all bits of finite floats. A real part is most often one of a unit quaternion, or
    lies within 64 steps of 1 or -1. Any other float lies within scale of 0, but now and then is 0 or -0, a
    denormal, or of a magnitude from 2^62 up or from the least normal to 2^-66."""
    def anything(scale):
        pick, sign = rng.random(), rng.choice((0, sh4.SIGN))
        if pick < 0.04:
            return sign
        if pick < 0.08:
            return rng.randrange(1, 0x800000) | sign
        if pick < 0.12:
            return rng.randrange(0x5e800000, sh4.LARGEST + 1) | sign
        if pick < 0.16:
            return rng.randrange(0x00800000, 0x1e800000) | sign
        return bits(rng.uniform(-scale, scale))

    def turn():
        half = rng.uniform(-math.pi, math.pi)
        axis = [rng.gauss(0.0, 1.0) for _ in range(3)]
        length = math.sqrt(sum(part * part for part in axis)) or 1.0
        return [bits(math.cos(half)), *(bits(math.sin(half) * part / length) for part in axis)]

    cases = [([re, *(anything(1.0) for _ in range(3))], [anything(4.0) for _ in range(16)]) for re in EDGES]
    for _ in range(count):
        pick = rng.random()
        if pick < 0.5:
            qua = turn()
        elif pick < 0.7:
            qua = [(ONE + rng.randrange(-64, 65)) | rng.choice((0, sh4.SIGN)), *(anything(1.0) for _ in range(3))]
        else:
            qua = [rng.choice(EDGES) if rng.random() < 0.3 else anything(2.0), *(anything(1.0) for _ in range(3))]
        cases.append((qua, [anything(4.0) for _ in range(16)]))
    return cases


def host(word):
    """A float's bits as a host double, a denormal as a 0 of its sign, as FPSCR.DN reads one."""
    if not word & INFINITE:
        return -0.0 if word & sh4.SIGN else 0.0
    return struct.unpack('<f', struct.pack('<I', word))[0]


def nonfinite(*words):
    """Whether one of words, floats' bits, is an infinity or a NaN."""
    return any(word & INFINITE == INFINITE for word in words)


def ieee(operation, *words):
    """operation, of host doubles, on words, floats' bits, as bits, where one of words is an infinity or a NaN:
    IEEE 754's result, but the SH-4's one NaN for a NaN operand or an invalid operation. None where every operand is
    finite, whose result the exact arithmetic gives."""
    if not nonfinite(*words):
        return None
    values = [host(word) for word in words]
    if any(math.isnan(value) for value in values):
        return NAN
    result = operation(*values)
    return NAN if math.isnan(result) else bits(result)


def quotient(a, b):
    """a / b, host doubles, as IEEE 754 divides them: an infinity over 0 is an infinity of the signs' product."""
    return a / b if b else math.copysign(math.inf, math.copysign(1.0, a) * math.copysign(1.0, b))


class Specials(Speculating):
    """Speculating, whose FADD, FSUB, FMUL, FMAC, FDIV and FSQRT take an infinity or a NaN by IEEE 754's rules, as
    ieee gives them, and whose float compares do too. FDIV gives an infinity of the signs' product for a finite float
    over 0, and a NaN for 0 over 0. Each other operation runs Machine's exact arithmetic. FPSCR enables no trap."""

    def do_fadd(self, source, target):
        n = self.number(target)
        a, b = self.front[n], self.front[self.number(source)]
        found = ieee(lambda x, y: x + y, a, b)
        self.front[n] = sh4.fadd(a, b) if found is None else found

    def do_fsub(self, source, target):
        n = self.number(target)
        a, b = self.front[n], self.front[self.number(source)]
        found = ieee(lambda x, y: x - y, a, b)
        self.front[n] = fsub(a, b) if found is None else found

    def do_fmul(self, source, target):
        n = self.number(target)
        a, b = self.front[n], self.front[self.number(source)]
        found = ieee(lambda x, y: x * y, a, b)
        self.front[n] = sh4.fmul(a, b) if found is None else found

    def do_fmac(self, f0, source, target):
        n = self.number(target)
        operands = (self.front[0], self.front[self.number(source)], self.front[n])
        found = ieee(lambda x, y, z: x * y + z, *operands)
        self.front[n] = sh4.fmac(*operands) if found is None else found

    def do_fdiv(self, source, target):
        n = self.number(target)
        a, b = self.front[n], self.front[self.number(source)]
        if host(b) == 0 and not nonfinite(a, b):
            self.front[n] = NAN if host(a) == 0 else INFINITE | (a ^ b) & sh4.SIGN
        else:
            found = ieee(quotient, a, b)
            self.front[n] = fdiv(a, b) if found is None else found

    def do_fsqrt(self, target):
        n = self.number(target)
        found = ieee(lambda x: math.sqrt(x) if x >= 0 else math.nan, self.front[n])
        if found is None:
            super().do_fsqrt(target)
        else:
            self.front[n] = found


class Case(typing.NamedTuple):
    """A call of a helper's function: R4 on take arguments and FR4 on floats, XMTRX holds xmtrx, and memory takes
    words, each (address, words), each with GUARD words of UNSET on either side, and globals, each (name, word),
    one of Ninja's globals by its C name, and word its first word, or a tuple of its words. integers holds the
    address of each word of words' that holds an integer, an Angle, and no float."""
    arguments: tuple = ()
    floats: tuple = ()
    words: tuple = ()
    xmtrx: tuple = ()
    globals: tuple = ()
    integers: tuple = ()


class Helper(typing.NamedTuple):
    """A function of a helper of ninja_zam.h's, as ImageCode runs it: its source and name, whether it returns a float
    in FR0, an integer in R0 or nothing, as 'float', 'int' or None, a function of a random.Random and a pick, which
    gives a float's bits, that builds a Case, the sources whose objects GCC's code of it calls, and the power of the
    floats it reads that scales a result's tolerance: 0 for a sine, a root, a length or a unit vector, whose result
    alone scales it, 1 for a sum or a turn, and 2 for a sum of products. None says that it copies its floats, which
    then come exactly."""
    source: str
    name: str
    returns: str
    build: object
    beside: tuple = ()
    degree: int = 1


def picked(pick, count):
    """count floats' bits, of pick's."""
    return tuple(pick() for _ in range(count))


def places_of(case):
    """The address of each of case's runs, and then the name of each of its globals, in order."""
    return [address for address, _ in case.words] + [name for name, _ in case.globals]


def spread(word):
    """A global's words, as a Case gives them: its one word, or its tuple of words."""
    return word if isinstance(word, tuple) else (word,)


def angle(rng):
    """An Angle's bits: one of ANGLES, now and then, or any 32 bits."""
    return rng.choice(ANGLES) if rng.random() < 0.3 else rng.getrandbits(32)


def of_vector(rng, pick):
    """A call of a function of a vector, at V1."""
    return Case((V1,), (), ((V1, picked(pick, 3)),), picked(pick, 16))


def of_float(rng, pick):
    """A call of a function of a float."""
    return Case((), (pick(),), (), picked(pick, 16))


def of_angle(rng, pick):
    """A call of a function of an Angle."""
    return Case((angle(rng),), (), (), picked(pick, 16))


def of_vectors(rng, pick):
    """A call of a function of vd, at V1, and vs, at V2."""
    return Case((V1, V2), (), ((V1, picked(pick, 3)), (V2, picked(pick, 3))), picked(pick, 16))


def outer_product(rng, pick):
    """A call of njOuterProduct: v1 at V1, v2 at V2, and ov at OUT or, now and then, at v1, which the image's code
    reads whole before it writes ov."""
    ov = rng.choice((V1, OUT))
    words = ((V1, picked(pick, 3)), (V2, picked(pick, 3)), *(((OUT, (UNSET,) * 3),) if ov == OUT else ()))
    return Case((V1, V2, ov), (), words, picked(pick, 16))


# the vector and scalar functions ImageCode runs
VECTORS = (
    Helper('sdk/ninja/njUnitVector.c', 'njUnitVector', 'float', of_vector, degree=0),
    Helper('sdk/ninja/njSqrt.c', 'njSqrt', 'float', of_float, degree=0),
    Helper('sdk/ninja/njSqrt.c', 'njInvertSqrt', 'float', of_float, degree=0),
    Helper('sdk/ninja/njTan.c', 'njTan', 'float', of_angle, degree=0),
    Helper('sdk/ninja/njScalor.c', 'njScalor', 'float', of_vector, degree=0),
    Helper('sdk/ninja/njScalor2.c', 'njScalor2', 'float', of_vector, degree=0),
    Helper('sdk/ninja/njOuterProduct.c', 'njOuterProduct', 'float', outer_product, degree=2),
    Helper('sdk/ninja/njAddVector.c', 'njAddVector', None, of_vectors),
    Helper('sdk/ninja/njSubVector.c', 'njSubVector', None, of_vectors),
    Helper('sdk/ninja/njSin.c', 'njSin', 'float', of_angle, degree=0),
    Helper('sdk/ninja/njCos.c', 'njCos', 'float', of_angle, degree=0),
    Helper('sdk/ninja/njInnerProduct.c', 'njInnerProduct', 'float', of_vectors, degree=2),
)


def placed_matrix(pick, at):
    """The words a case puts for a matrix at at, of pick's floats: none where at is 0, a null matrix."""
    return ((at, picked(pick, 16)),) if at else ()


def translate(rng, pick):
    """A call of njTranslate or njScale: m null, or in memory on 8, or for njScale on 4, which it reads by single
    floats, and three floats."""
    at = rng.choice((0, V2, V2 + 4))
    return Case((at,), picked(pick, 3), placed_matrix(pick, at), picked(pick, 16))


def translate_on_8(rng, pick):
    """A call of njTranslate: m null or in memory, on 8, as ninja_zam.h's helper asserts, and three floats."""
    at = rng.choice((0, V2))
    return Case((at,), picked(pick, 3), placed_matrix(pick, at), picked(pick, 16))


def by_vector(rng, pick):
    """A call of njTranslateV or njScaleV: m null, or in memory on 8 or on 4, and v at V1."""
    at = rng.choice((0, V2, V2 + 4))
    return Case((at, V1), (), ((V1, picked(pick, 3)), *placed_matrix(pick, at)), picked(pick, 16))


def by_vector_on_8(rng, pick):
    """A call of njTranslateV: m null or in memory on 8, and v at V1."""
    at = rng.choice((0, V2))
    return Case((at, V1), (), ((V1, picked(pick, 3)), *placed_matrix(pick, at)), picked(pick, 16))


def get_translation(rng, pick):
    """A call of njGetTranslation: m null, or in memory on 8 or on 4, and p at OUT."""
    at = rng.choice((0, V2, V2 + 4))
    return Case((at, OUT), (), ((OUT, (UNSET,) * 3), *placed_matrix(pick, at)), picked(pick, 16))


def calc_vector(rng, pick):
    """A call of njCalcVector: m null, or in memory on 8 or on 4, vs at V1, and vd at OUT or at vs, with
    _nj_matrix_flag_ 0 or 1, which scales the result to unit length."""
    at, vd = rng.choice((0, V2, V2 + 4)), rng.choice((V1, OUT))
    words = ((V1, picked(pick, 3)), *(((OUT, (UNSET,) * 3),) if vd == OUT else ()), *placed_matrix(pick, at))
    return Case((at, V1, vd), (), words, picked(pick, 16), (('_nj_matrix_flag_', rng.choice((0, 1))),))


def calc_point(rng, pick):
    """A call of njCalcPoint: m null or in memory on 8, as ninja_zam.h's helper asserts, ps at V1, and pd at OUT or
    at ps, which the image's code reads whole before it writes pd."""
    at, pd = rng.choice((0, V2)), rng.choice((V1, OUT))
    words = ((V1, picked(pick, 3)), *(((OUT, (UNSET,) * 3),) if pd == OUT else ()), *placed_matrix(pick, at))
    return Case((at, V1, pd), (), words, picked(pick, 16))


def turn(rng, pick):
    """A call of njRotateX, Y or Z: m null, or in memory on 8, as an NJS_MATRIX lies, which GCC's code turns by
    SH4ZAM's pairs, and an Angle."""
    at = rng.choice((0, V2))
    return Case((at, angle(rng)), (), placed_matrix(pick, at), picked(pick, 16))


def turns(rng, pick):
    """A call of njRotateEx: three Angles at V1, and an lv above 0 or not."""
    lv = rng.choice((0, 1, 2, -1 & 0xffffffff))
    return Case((V1, lv), (), ((V1, tuple(angle(rng) for _ in range(3))),), picked(pick, 16),
                integers=(V1, V1 + 4, V1 + 8))


def turns_xyz(rng, pick):
    """A call of njRotateXYZ: m null, or in memory on 8, as turn's, and three Angles."""
    at = rng.choice((0, V2))
    return Case((at, *(angle(rng) for _ in range(3))), (), placed_matrix(pick, at), picked(pick, 16))


def turn_about(rng, pick):
    """A call of njRotate: m null, or in memory on 8, as turn's, the axis v at V1, and an Angle. A finite v of some
    length becomes a unit vector, as the game's one caller passes, since SH4ZAM scales v to unit length where the
    image's code scales by its length."""
    at = rng.choice((0, V2))
    axis = picked(pick, 3)
    if not nonfinite(*axis):
        length = math.sqrt(sum(host(word) ** 2 for word in axis))
        if length > 2 ** -30:
            axis = tuple(bits(host(word) / length) for word in axis)
    return Case((at, V1, angle(rng)), (), ((V1, axis), *placed_matrix(pick, at)), picked(pick, 16))


def push(rng, pick):
    """A call of njPushMatrix: m null, or in memory on 8, which both the image's code and GCC's load by pairs, and a
    stack of STACK_ROOM slots from SLOTS, which holds 1 to STACK_ROOM matrices, the current slot that of the last."""
    at, depth = rng.choice((0, V2)), rng.randint(1, STACK_ROOM)
    stack = (('_nj_current_matrix_ptr_', SLOTS + 64 * (depth - 1)), ('_nj_stack_size_', depth),
             ('_nj_max_stack_size_', STACK_ROOM))
    words = ((SLOTS, (UNSET,) * 16 * STACK_ROOM), *placed_matrix(pick, at))
    return Case((at,), (), words, picked(pick, 16), stack)


def set_matrix(rng, pick):
    """A call of njSetMatrix: md null or in memory, and ms, each on 8, as an NJS_MATRIX lies, which GCC's code
    copies by SH4ZAM's pairs."""
    md, ms = rng.choice((0, V1)), V2
    words = (*(((md, (UNSET,) * 16),) if md else ()), *placed_matrix(pick, ms))
    return Case((md, ms), (), words, picked(pick, 16))


def get_matrix(rng, pick):
    """A call of njGetMatrix: m in memory on 8, as an NJS_MATRIX lies, which GCC's code stores by SH4ZAM's pairs."""
    at = V2
    return Case((at,), (), ((at, (UNSET,) * 16),), picked(pick, 16))


def set_camera(rng, pick):
    """A call of njSetCamera: the camera at V1, its place, direction, roll, angle of view and clips, and the matrix
    stack's base slot at SLOTS. It writes _nj_camera_matrix_, the base slot, _nj_view_matrix_ by njMemCopy4, the
    stack's pointer and depth, the screen's distance from its width, and the clips. _nj_scr_aspect_x_ is 1, by which
    the image's code divides the width and GCC's doesn't, as njSetCamera.c says"""
    camera = (*picked(pick, 6), angle(rng), angle(rng), *picked(pick, 2))
    stack = (('_nj_base_matrix_ptr_', SLOTS), ('_nj_current_matrix_ptr_', UNSET), ('_nj_stack_size_', UNSET),
             ('_nj_camera_matrix_', (UNSET,) * 16), ('_nj_view_matrix_', (UNSET,) * 16),
             ('_nj_screen_', (UNSET, *picked(pick, 4))), ('_nj_scr_aspect_x_', ONE), ('_nj_near_clip_', UNSET),
             ('_nj_far_clip_', UNSET))
    return Case((V1,), (), ((V1, camera), (SLOTS, (UNSET,) * 16)), picked(pick, 16), stack, (V1 + 24, V1 + 28))


def point_camera(rng, pick):
    """A call of njPointCameraInterest: the camera at V1, its place and roll, whose direction, lx and ly it writes,
    and the point it turns to, x, y and z."""
    camera = (*picked(pick, 3), *(UNSET,) * 3, angle(rng), angle(rng), *picked(pick, 2), *(UNSET,) * 6)
    return Case((V1,), picked(pick, 3), ((V1, camera),), picked(pick, 16), integers=(V1 + 24, V1 + 28))


# the matrix functions ImageCode runs
MATRICES = (
    Helper('sdk/ninja/njTranslate.c', 'njTranslate', None, translate_on_8, degree=2),
    Helper('sdk/ninja/njTranslateV.c', 'njTranslateV', None, by_vector_on_8, degree=2),
    Helper('sdk/ninja/njTranslateEx.c', 'njTranslateEx', None, of_vector, degree=2),
    Helper('sdk/ninja/njScale.c', 'njScale', None, translate, degree=2),
    Helper('sdk/ninja/njScaleV.c', 'njScaleV', None, by_vector, degree=2),
    Helper('sdk/ninja/njScaleEx.c', 'njScaleEx', None, of_vector, degree=2),
    Helper('sdk/ninja/njGetTranslation.c', 'njGetTranslation', None, get_translation, degree=None),
    Helper('sdk/ninja/njCalcVector.c', 'njCalcVector', None, calc_vector, degree=2),
    Helper('sdk/ninja/njCalcPoint.c', 'njCalcPoint', None, calc_point, degree=2),
    Helper('sdk/ninja/njRotateX.c', 'njRotateX', None, turn),
    Helper('sdk/ninja/njRotateY.c', 'njRotateY', None, turn),
    Helper('sdk/ninja/njRotateZ.c', 'njRotateZ', None, turn),
    Helper('sdk/ninja/njRotateEx.c', 'njRotateEx', None, turns),
    Helper('sdk/ninja/njRotateXYZ.c', 'njRotateXYZ', None, turns_xyz,
           ('sdk/ninja/njRotateX.c', 'sdk/ninja/njRotateY.c', 'sdk/ninja/njRotateZ.c')),
    Helper('sdk/ninja/njRotate.c', 'njRotate', None, turn_about),
    Helper('sdk/ninja/njPushMatrix.c', 'njPushMatrix', 'int', push, degree=None),
    Helper('sdk/ninja/njSetMatrix.c', 'njSetMatrix', None, set_matrix, degree=None),
    Helper('sdk/ninja/njGetMatrix.c', 'njGetMatrix', None, get_matrix, degree=None),
)
# the camera's functions ImageCode runs, SEGA's C, which both builds compile. SHC's code of -a * b multiplies and
# then negates, where GCC's negates a and then multiplies. The two differ only where the product is a NaN, which FMUL
# gives as the SH-4's one NaN and FNEG then turns negative: so for a camera whose direction is zero or not finite,
# njSetCamera's m[2] and m[4], and njPointCameraInterest's lx.y, are NaNs of the other sign. ImageCode reads a NaN of
# either sign alike
CAMERAS = (
    Helper('sdk/ninja/njSetCamera.c', 'njSetCamera', None, set_camera, ('sdk/ninja/njMemScalar.c',)),
    Helper('sdk/ninja/njPointCamereInterest.c', 'njPointCameraInterest', None, point_camera),
)


def helper_cases(rng, build):
    """build's cases, each with whether its floats are all finite: HELPER_CASES whose floats are, and for each of
    FLOAT_EDGES, which are, and NONFINITE, one whose every float is it and one whose floats are it or finite, at
    random."""
    def finite():
        if rng.random() < 1 / 16:
            return rng.choice((0, sh4.SIGN))
        return bits(rng.uniform(0.01, 100.0)) ^ rng.choice((0, sh4.SIGN))

    cases = [(build(rng, finite), True) for _ in range(HELPER_CASES)]
    for edge in (*FLOAT_EDGES, *NONFINITE):
        cases.append((build(rng, lambda: edge), edge in FLOAT_EDGES))
        cases.append((build(rng, lambda: edge if rng.random() < 0.5 else finite()), edge in FLOAT_EDGES))
    return cases


# the functions ImageCode runs beside the image's code of them
HELPERS = (*VECTORS, *MATRICES, *CAMERAS)
# those whose GCC code may come back with FPSCR.FR flipped: SH4ZAM's fused turns end on an FRCHG, and GCC's code
# doesn't read FR
FLIPS_FR = {'njRotateEx', 'njRotateXYZ', 'njRotate'}
# the globals ImageCode holds to the image's words exactly, Ninja's matrix stack's pointers, sizes and flag. Any other
# holds floats
INTEGER_GLOBALS = {'_nj_current_matrix_ptr_', '_nj_stack_size_', '_nj_max_stack_size_', '_nj_matrix_flag_',
                   '_nj_base_matrix_ptr_'}


class ImageCode(unittest.TestCase):
    """njQuaternionEx and njUnitMatrix as make dc compiles them, at each of LEVELS, beside the image's own instructions,
    which SHIPPED holds: both run in tests/sh4.py on console.c's FTRV from the same XMTRX and arguments. GCC's code must
    leave XMTRX near the image's for a unit quaternion, as the game's callers pass, and njUnitMatrix's exactly. Where
    SHIPPED is missing the tests skip. Each runs with FPSCR.FR clear and with it set. GCC's code must keep R8 to R15 and
    FR12 to FR15, and leave FPSCR.SZ clear. FPSCR.FR comes back as it went but from njQuaternionEx, which may flip it,
    as SH4ZAM's turn ending on an FRCHG does: GCC's code doesn't read FR.

    Each function of HELPERS runs the same way, on Specials, from each of its cases. The image's code runs them all
    first, and may store to the stack and the runs of words and the globals each case puts, but no guard. GCC's code may
    store to the stack and to the runs and globals that the image's stores to in some case, and to no other. Where the
    image's code leaves XMTRX as every case put it, GCC's must too, exactly. For a case of finite floats, GCC's code
    must leave XMTRX, what the function returns, each run of words the case puts and the globals it sets near the
    image's, where the image's float is a number short of an overflow: each float within TURNED_NEAR of its scale, which
    the image's float, the floats the function reads and its Helper's degree give, as assert_made_near says, a NaN of
    either sign as a NaN, and each integer, an Angle in memory among them, global of INTEGER_GLOBALS and float that a
    function that copies floats leaves exactly. A case at NONFINITE holds only what comes exactly. Each function's image
    code is at its SYMBOLS address, and the code of each source its GCC code calls beside it is the image's too."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        rows = sorted({(source, 'PSG') for helper in HELPERS for source in (helper.source, *helper.beside)})
        cls.image, cls.memory, cls.starts = shipped(Path(scratch.name), (*PLACED, *rows, *GLOBALS))
        cls.names = image_names()
        library = Path(scratch.name) / 'console.so'
        compile_console(library)
        cls.console = Console(library)
        cls.linked = {}
        sources = {QUATERNION: (), UNIT_MATRIX: (), **{helper.source: helper.beside for helper in HELPERS}}
        for level in LEVELS:
            for source, beside in sources.items():
                objects = []
                for each in (source, *beside):
                    obj = Path(scratch.name) / f'{Path(each).stem}{level}.o'
                    if not obj.exists():
                        failed = compile_sh4(obj, each, level)
                        if failed:
                            raise AssertionError(f'{each} at {level}:\n{failed}')
                    objects.append(obj)
                if beside:
                    obj = Path(scratch.name) / f'{Path(source).stem}-beside{level}.o'
                    subprocess.run([SH_ELF / 'bin/sh-elf-ld', '-EL', '-r', '-o', obj, *objects], check=True)
                cls.linked[level, source] = linked(obj, {'_memset': set_bytes})

    def call(self, code, memory, stubs, entry, xmtrx, fr, arguments, words=()):
        """Run the code at entry as GCC's code calls a function, with FPSCR.FR as fr gives it: every register but
        R15 and XMTRX holds junk, the floats NaNs. words gives (address, words) to put first. Returns the machine,
        and the R8 to R15 and FR12 to FR15 the call found."""
        machine = Machine(self.console)
        machine.code, machine.memory, machine.stubs = code, dict(memory), stubs
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        machine.fr = fr
        machine.banks[1 - fr][:] = xmtrx
        for address, run in words:
            for i, word in enumerate(run):
                machine.store(address + 4 * i, word)
        kept = (machine.r[8:], machine.front[12:])
        machine.run(entry, arguments)
        return machine, kept

    def shipped_call(self, source, xmtrx, fr, arguments, words=()):
        """The image's function of source, called as call calls one. Its R8 to R15, FR12 to FR15 and FPSCR come
        back as they went."""
        machine, kept = self.call(self.image, self.memory, {}, self.starts[source, 'PSG'], xmtrx, fr, arguments,
                                  words)
        self.assertEqual((machine.r[8:], machine.front[12:], machine.sz, machine.fr), (*kept, 0, fr))
        return machine

    def compiled_call(self, level, source, xmtrx, fr, arguments, words=(), flips_fr=False):
        """GCC's code of source's function at level, called as call calls one, with set_bytes at memset. Its R8 to
        R15 and FR12 to FR15 come back as they went, and SZ clear. FR comes back as it went, or where flips_fr, either
        way."""
        code, image, names = self.linked[level, source]
        stubs = {names['_memset']: set_bytes} if '_memset' in names else {}
        entry = names[Path(source).stem]
        machine, kept = self.call(code, image, stubs, entry, xmtrx, fr, arguments, words)
        self.assertEqual((machine.r[8:], machine.front[12:], machine.sz), (*kept, 0))
        self.assertIn(machine.fr, (fr, 1 - fr) if flips_fr else (fr,))
        return machine

    def test_quaternion_turns_xmtrx_near_the_image(self):
        cases = quaternion_cases(random.Random(0x9e7a), QUATERNIONS)
        compared = 0
        for case, (qua, xmtrx) in enumerate(cases):
            fr = case % 2
            shipped = self.shipped_call(QUATERNION, xmtrx, fr, [V1], [(V1, qua)])
            # SH4ZAM takes qua as a unit quaternion, where the image's code takes re as the half turn's cosine
            unit = abs(sum(host(word) ** 2 for word in qua) - 1.0) < 2 ** -10
            moderate = not nonfinite(*xmtrx) and max(abs(host(word)) for word in xmtrx) < 2 ** 20
            for level in LEVELS:
                with self.subTest(level=level, case=case, fr=fr, qua=[f'{word:#010x}' for word in qua]):
                    machine = self.compiled_call(level, QUATERNION, xmtrx, fr, [V1], [(V1, qua)], flips_fr=True)
                    if unit and moderate:
                        scale = max([1.0] + [abs(host(word)) for word in xmtrx])
                        for got, want in zip(machine.xmtrx, shipped.xmtrx):
                            self.assertLessEqual(abs(host(got) - host(want)), TURNED_NEAR * scale)
                        compared += 1
        self.assertGreater(compared, QUATERNIONS // 4)

    def test_unit_matrix_sets_xmtrx_or_m_as_the_image_does(self):
        rng = random.Random(0x1d)
        for case in range(8):
            fr = case % 2
            xmtrx = [bits(rng.uniform(-4.0, 4.0)) for _ in range(16)]
            shipped = self.shipped_call(UNIT_MATRIX, xmtrx, fr, [0])
            self.assertEqual(shipped.xmtrx, [ONE if i % 5 == 0 else 0 for i in range(16)])
            unset = [(V2 - 4, [UNSET] * 18)]
            shipped_m = self.shipped_call(UNIT_MATRIX, xmtrx, fr, [V2], unset)
            for level in LEVELS:
                with self.subTest(level=level, case=case, fr=fr):
                    machine = self.compiled_call(level, UNIT_MATRIX, xmtrx, fr, [0])
                    self.assertEqual(machine.xmtrx, shipped.xmtrx)
                    names = self.linked[level, UNIT_MATRIX][2]
                    # GCC's code may write the identity itself, or copy _nj_unit_matrix_
                    unit = [(names['__nj_unit_matrix_'], shipped.xmtrx)] if '__nj_unit_matrix_' in names else []
                    machine = self.compiled_call(level, UNIT_MATRIX, xmtrx, fr, [V2], [*unset, *unit])
                    self.assertEqual((machine.words(V2 - 4, 18), machine.xmtrx),
                                     (shipped_m.words(V2 - 4, 18), shipped_m.xmtrx))

    def helper_call(self, code, memory, stubs, entry, places, case, fr, returns, flips_fr=False):
        """Run the code at entry on case, as call runs a function: places maps each of case's globals to its
        address, or to None where the code names no such global, which the run then leaves as the case gives it.
        Checks that R8 to R15 and FR12 to FR15 come back as they went, SZ clear and FR as it went, and that the run
        stores only to case's runs of words, not their guards, its globals and the stack. Returns what the run
        leaves, each as (kind, words, stored): XMTRX, what it returns as returns says, the words of each run with
        their guards, and the globals' words, stored the indices of the words of each run and global that the run
        stored to, and None for the others."""
        windows = [(address - 4 * GUARD, (UNSET,) * GUARD + tuple(run) + (UNSET,) * GUARD)
                   for address, run in case.words]
        machine = Specials(self.console)
        machine.code, machine.memory, machine.stubs = code, dict(memory), stubs
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        machine.fr = fr
        machine.banks[1 - fr][:] = case.xmtrx
        for address, run in windows:
            for i, word in enumerate(run):
                machine.store(address + 4 * i, word)
        for name, word in case.globals:
            if places[name] is not None:
                for i, each in enumerate(spread(word)):
                    machine.store(places[name] + 4 * i, each)
        machine.written.clear()
        kept = (machine.r[8:], machine.front[12:])
        machine.run(entry, case.arguments, case.floats)
        self.assertEqual((machine.r[8:], machine.front[12:], machine.sz), (*kept, 0))
        self.assertIn(machine.fr, (fr, 1 - fr) if flips_fr else (fr,))
        allowed = {address + i for address, run in case.words for i in range(4 * len(run))}
        allowed |= {places[name] + i for name, word in case.globals if places[name] is not None
                    for i in range(4 * len(spread(word)))}
        allowed |= set(CALL_STACK)
        self.assertEqual(sorted(machine.written - allowed), [])

        def left(address, count):
            return (machine.words(address, count),
                    {i for i in range(count) if machine.written & set(range(address + 4 * i, address + 4 * i + 4))})
        returned = {'float': machine.front[0], 'int': machine.r[0], None: None}[returns]
        made = [('xmtrx', list(machine.xmtrx), None), (returns, [returned] if returns else [], None)]
        made += [('run', *left(address, len(run))) for address, run in windows]
        made += [(name, spread(word), set()) if places[name] is None else (name, *left(places[name], len(spread(word))))
                 for name, word in case.globals]
        return made

    def assert_made_near(self, made, shipped, case, finite, writes, keeps, reads_xmtrx, degree):
        """made, what helper_call gives of GCC's code, beside shipped, the image's. GCC's code stores to no run or
        global of case's but those of writes, and keeps XMTRX exactly where keeps. Integers, case's among them,
        INTEGER_GLOBALS, and where degree is None, as a copy's, every float come exactly. Where finite, the case's
        floats all finite, any other float comes within TURNED_NEAR of the image's float's magnitude, or of the
        largest magnitude of the floats the case passes, XMTRX's among them where reads_xmtrx, to the power degree, or
        of 1, whichever is greatest: but where the image's float is a NaN, an infinity or the largest float, which its
        arithmetic gives only for an input it holds no number for, an overflow or a direction of 0. A NaN of either
        sign comes as a NaN."""
        floats = [*case.floats, *(case.xmtrx if reads_xmtrx else ()),
                  *(word for address, run in case.words for i, word in enumerate(run)
                    if address + 4 * i not in case.integers)]
        largest = max([1.0] + [abs(host(word)) for word in floats if word != UNSET and not nonfinite(word)])
        for place, (_, _, stored) in zip(places_of(case), made[2:]):
            self.assertFalse(stored and place not in writes,
                             f"a store to {place:#x}, which the image's code only reads" if isinstance(place, int) else
                             f"a store to {place}, which the image's code only reads")
        # the address of each word of each run, guards and all, and None for each other word
        addresses = [None, None, *(address - 4 * GUARD for address, _ in case.words)]
        for (kind, words, _), (_, expected, _), start in zip(made, shipped, addresses + [None] * len(case.globals)):
            for i, (got, want) in enumerate(zip(words, expected)):
                integer = start is not None and start + 4 * i in case.integers
                exact = kind in ('int', *INTEGER_GLOBALS) or integer or kind == 'xmtrx' and keeps or degree is None
                if exact or got == want:
                    self.assertEqual(f'{got:#010x}', f'{want:#010x}')
                elif (got & sh4.MAGNITUDE) > INFINITE and (want & sh4.MAGNITUDE) > INFINITE:
                    continue
                elif finite and not nonfinite(want) and want & sh4.MAGNITUDE != sh4.LARGEST:
                    self.assertFalse(nonfinite(got), f'{got:#010x} beside {want:#010x}')
                    near = TURNED_NEAR * max(1.0, abs(host(want)), largest ** degree)
                    self.assertLessEqual(abs(host(got) - host(want)), near, f'{got:#010x} beside {want:#010x}')

    def run_helpers(self, helpers, seed, reads_xmtrx=True):
        """Run each of helpers' functions, GCC's code at each of LEVELS beside the image's, from its cases with
        FPSCR.FR clear and set. The image's code runs every case first: a run or a global it stores to in any case
        is the function's to write, and the rest it only reads. Where it leaves XMTRX as each case put it, the
        function keeps XMTRX. reads_xmtrx says whether the functions read XMTRX, whose floats then scale the
        tolerance."""
        rng = random.Random(seed)
        for helper in helpers:
            entry = self.names[helper.name]
            self.assertIn(entry, self.image, f'{SYMBOLS} places {helper.name} outside the image code of {SPLITS}')
            cases = helper_cases(rng, helper.build)
            shipped, writes, keeps = {}, set(), True
            for number, (case, _) in enumerate(cases):
                for fr in (0, 1):
                    with self.subTest(function=helper.name, image=True, case=number, fr=fr):
                        made = self.helper_call(self.image, self.memory, {}, entry,
                                                {name: self.names[name] for name, _ in case.globals}, case, fr,
                                                helper.returns)
                        shipped[number, fr] = made
                        writes |= {place for place, (_, _, stored) in zip(places_of(case), made[2:]) if stored}
                        keeps &= made[0][1] == list(case.xmtrx)
            for (number, fr), made in shipped.items():
                case, finite = cases[number]
                for level in LEVELS:
                    code, image, names = self.linked[level, helper.source]
                    stubs = {names['_memset']: set_bytes} if '_memset' in names else {}
                    places = {name: names.get('_' + name) for name, _ in case.globals}
                    with self.subTest(function=helper.name, level=level, case=number, fr=fr):
                        self.assert_made_near(self.helper_call(code, image, stubs, names[helper.name], places, case,
                                                               fr, helper.returns, helper.name in FLIPS_FR),
                                              made, case, finite, writes, keeps, reads_xmtrx, helper.degree)

    def test_vector_and_scalar_helpers_come_near_the_image(self):
        self.run_helpers(VECTORS, 0x7ec, reads_xmtrx=False)

    def test_matrix_helpers_come_near_the_image(self):
        self.run_helpers(MATRICES, 0x3a7)

    def test_camera_functions_come_near_the_image(self):
        self.run_helpers(CAMERAS, 0xca3)


# the rows of SPLITS whose code the image's turns of the current matrix about x, y and z run, and njInvertMatrix's,
# with njDetMatrix's, which it calls
TURNS_AND_INVERSE = (('sdk/ninja/njRotateX.c', 'PSG'), ('sdk/ninja/njRotateY.c', 'PSG'), ('sdk/ninja/njRotateZ.c', 'PSG'),
                     ('sdk/ninja/njInvertMatrix.c', 'PSG'), ('sdk/ninja/njDetMatrix.c', 'PSG'))
# SH4ZAM's routines that the turned unit matrices of src/camera's zones and src/collision's sweeps and shapes take on
# the non-matching side, as GCC compiles them: the fused turn about z, then x, then y, the inverse of a rigid
# transform, and the transpose, which inverts a turn with no move
TURNED_UNIT = '''\
#include <ninja.h>

void turn_zxy(Angle angx, Angle angy, Angle angz)
{
    shz_xmtrx_rotate_zxy_u16((uint16_t)angz, (uint16_t)angx, (uint16_t)angy);
}

void turn_yzx(Angle angx, Angle angy, Angle angz)
{
    shz_xmtrx_rotate_yzx_u16((uint16_t)angy, (uint16_t)angz, (uint16_t)angx);
}

void init_yzx(Angle angx, Angle angy, Angle angz)
{
    shz_xmtrx_init_rotation_yzx_u16((uint16_t)angy, (uint16_t)angz,
                                    (uint16_t)angx);
}

void invert_rigid(void)
{
    shz_xmtrx_invert_rigid();
}

void transpose(void)
{
    shz_xmtrx_transpose();
}
'''
# the cases each test of TurnedUnitMatrices runs at each level, and the farthest a zone's position lies from the
# origin along an axis
TURNED_CASES, ZONE_REACH = 120, 20000.0


class TurnedUnitMatrices(unittest.TestCase):
    """SH4ZAM's routines for the unit matrices that src/camera/zones.c, zone_collision.c and src/collision turn,
    move and invert, GCC's code of them at each of LEVELS beside the image's own njRotateZ, njRotateX, njRotateY and
    njInvertMatrix, all run in tests/sh4.py on console.c's FSCA and FTRV from the same XMTRX, with FPSCR.FR clear and
    set. SH4ZAM's fused turn about z, x and y comes near the image's three single turns. Its rigid inverse comes near
    the image's njInvertMatrix of the unit matrix moved and turned as a zone's is, and of that inverse in turn, which
    zone_collision.c inverts again. Its transpose comes near njInvertMatrix of the unit matrix turned about x and then
    y, as sweep_model, polygon_sweep and polygon_cast_ray build it. Each float of a turn or of a matrix's rows 0 to 2
    lies within TURNED_NEAR of the image's, scaled by the largest magnitude of the XMTRX the turn takes, and each float
    of an inverse's row 3, its move, within TURNED_NEAR of the largest magnitude of the move it inverts. GCC's code may
    flip FR, as SH4ZAM's routines end on FRCHG."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        cls.image, cls.memory, cls.starts = shipped(Path(scratch.name), TURNS_AND_INVERSE)
        library = Path(scratch.name) / 'console.so'
        compile_console(library)
        cls.console = Console(library)
        source = Path(scratch.name) / 'turned_unit.c'
        source.write_text(TURNED_UNIT)
        cls.linked = {}
        for level in LEVELS:
            obj = Path(scratch.name) / f'turned_unit{level}.o'
            failed = compile_sh4(obj, source, level)
            if failed:
                raise AssertionError(f'{source} at {level}:\n{failed}')
            cls.linked[level] = linked(obj, {})

    def setUp(self):
        self.random = random.Random(0x20e5)

    def run_on(self, code, memory, entry, xmtrx, fr, arguments=(), flips_fr=False):
        """XMTRX once the code at entry returns, called as GCC's code calls a function from xmtrx with FPSCR.FR as fr
        gives it: every register but R15 and XMTRX holds junk, the floats NaNs. Checks that R8 to R15, FR12 to FR15
        and SZ come back as they went, and FR too, but either way where flips_fr."""
        machine = Machine(self.console)
        machine.code, machine.memory = code, dict(memory)
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        machine.fr = fr
        machine.banks[1 - fr][:] = xmtrx
        kept = (machine.r[8:], machine.front[12:])
        machine.run(entry, arguments)
        self.assertEqual((machine.r[8:], machine.front[12:], machine.sz), (*kept, 0))
        self.assertIn(machine.fr, (fr, 1 - fr) if flips_fr else (fr,))
        return list(machine.xmtrx)

    def image_call(self, source, xmtrx, fr, arguments=()):
        """XMTRX once the image's function of source returns, as run_on calls it."""
        return self.run_on(self.image, self.memory, self.starts[source, 'PSG'], xmtrx, fr, arguments)

    def compiled_call(self, level, name, xmtrx, fr, arguments=()):
        """XMTRX once GCC's code of TURNED_UNIT's name at level returns, as run_on calls it."""
        code, image, names = self.linked[level]
        return self.run_on(code, image, names[name], xmtrx, fr, arguments, flips_fr=True)

    def angle(self):
        """An Angle: one of ANGLES now and then, or any 32 bits."""
        return self.random.choice(ANGLES) if self.random.random() < 0.3 else self.random.getrandbits(32)

    def float_bits(self, reach):
        """A float of either sign whose magnitude lies from 0.01 to reach, or now and then 0."""
        if self.random.random() < 1 / 16:
            return self.random.choice((0, sh4.SIGN))
        return bits(self.random.uniform(0.01, reach)) ^ self.random.choice((0, sh4.SIGN))

    def turned(self, xmtrx, fr, turns):
        """XMTRX once the image's single turns of turns run on xmtrx in order, each (source, angle)."""
        for source, angle in turns:
            xmtrx = self.image_call(source, xmtrx, fr, [0, angle])
        return xmtrx

    def assert_near(self, got, want, rows_scale, move_scale):
        """got's floats within TURNED_NEAR of want's: those of rows 0 to 2 scaled by rows_scale, and row 3's by
        move_scale."""
        for i, (a, b) in enumerate(zip(got, want)):
            scale = rows_scale if i < 12 else move_scale
            self.assertFalse(nonfinite(a), f'{i}: {a:#010x} beside {b:#010x}')
            self.assertLessEqual(abs(host(a) - host(b)), TURNED_NEAR * scale, f'{i}: {a:#010x} beside {b:#010x}')

    def test_fused_turn_about_z_x_and_y_comes_near_the_images_three_turns(self):
        for case in range(TURNED_CASES):
            fr = case % 2
            xmtrx = [self.float_bits(100.0) for _ in range(16)]
            angx, angy, angz = self.angle(), self.angle(), self.angle()
            want = self.turned(xmtrx, fr, (('sdk/ninja/njRotateZ.c', angz), ('sdk/ninja/njRotateX.c', angx),
                                           ('sdk/ninja/njRotateY.c', angy)))
            scale = max(1.0, *(abs(host(word)) for word in xmtrx))
            for level in LEVELS:
                with self.subTest(level=level, case=case, angles=(angx, angy, angz)):
                    got = self.compiled_call(level, 'turn_zxy', xmtrx, fr, [angx, angy, angz])
                    self.assert_near(got, want, scale, scale)

    def test_fused_turn_about_y_z_and_x_comes_near_the_images_three_turns(self):
        for case in range(TURNED_CASES):
            fr = case % 2
            xmtrx = [self.float_bits(100.0) for _ in range(16)]
            angx, angy, angz = self.angle(), self.angle(), self.angle()
            want = self.turned(xmtrx, fr, (('sdk/ninja/njRotateY.c', angy), ('sdk/ninja/njRotateZ.c', angz),
                                           ('sdk/ninja/njRotateX.c', angx)))
            scale = max(1.0, *(abs(host(word)) for word in xmtrx))
            for level in LEVELS:
                with self.subTest(level=level, case=case, angles=(angx, angy, angz)):
                    got = self.compiled_call(level, 'turn_yzx', xmtrx, fr, [angx, angy, angz])
                    self.assert_near(got, want, scale, scale)

    def test_fused_init_about_y_z_and_x_comes_near_the_images_three_turns(self):
        for case in range(TURNED_CASES):
            fr = case % 2
            unit = [ONE if i % 5 == 0 else 0 for i in range(16)]
            xmtrx = [self.float_bits(100.0) for _ in range(16)]
            angx, angy, angz = self.angle(), self.angle(), self.angle()
            want = self.turned(unit, fr, (('sdk/ninja/njRotateY.c', angy), ('sdk/ninja/njRotateZ.c', angz),
                                          ('sdk/ninja/njRotateX.c', angx)))
            for level in LEVELS:
                with self.subTest(level=level, case=case, angles=(angx, angy, angz)):
                    got = self.compiled_call(level, 'init_yzx', xmtrx, fr, [angx, angy, angz])
                    self.assert_near(got, want, 1.0, 1.0)

    def test_rigid_inverse_comes_near_the_images_inverse_of_a_zones_matrix_and_of_its_inverse(self):
        for case in range(TURNED_CASES):
            fr = case % 2
            move = [self.float_bits(ZONE_REACH) for _ in range(3)]
            unit = [ONE if i % 5 == 0 else 0 for i in range(16)]
            # njTranslateV of the unit matrix sets its row 3 to the move and 1
            moved = unit[:12] + move + [ONE]
            zone = self.turned(moved, fr, (('sdk/ninja/njRotateZ.c', self.angle()),
                                           ('sdk/ninja/njRotateX.c', self.angle()),
                                           ('sdk/ninja/njRotateY.c', self.angle())))
            inverse = self.image_call('sdk/ninja/njInvertMatrix.c', zone, fr, [0])
            back = self.image_call('sdk/ninja/njInvertMatrix.c', inverse, fr, [0])
            reach = max(1.0, *(abs(host(word)) for word in move))
            for level in LEVELS:
                with self.subTest(level=level, case=case, move=move):
                    self.assert_near(self.compiled_call(level, 'invert_rigid', zone, fr), inverse, 1.0, reach)
                    self.assert_near(self.compiled_call(level, 'invert_rigid', inverse, fr), back, 1.0, reach)

    def test_transpose_comes_near_the_images_inverse_of_a_turn_about_x_and_then_y(self):
        for case in range(TURNED_CASES):
            fr = case % 2
            unit = [ONE if i % 5 == 0 else 0 for i in range(16)]
            turn = self.turned(unit, fr, (('sdk/ninja/njRotateX.c', self.angle()),
                                          ('sdk/ninja/njRotateY.c', self.angle())))
            inverse = self.image_call('sdk/ninja/njInvertMatrix.c', turn, fr, [0])
            for level in LEVELS:
                with self.subTest(level=level, case=case):
                    self.assert_near(self.compiled_call(level, 'transpose', turn, fr), inverse, 1.0, 1.0)


# the rows of SPLITS whose code the image's vector_subtract and vector_add run: src/camera/helpers.c's, which copies
# first to out, and njSubVector's and njAddVector's, which it then calls
CAMERA_VECTORS = (('src/camera/helpers.c', 'P'), ('sdk/ninja/njSubVector.c', 'PSG'),
                  ('sdk/ninja/njAddVector.c', 'PSG'))
# the source that holds them, which make dc compiles at -Os
CAMERA_HELPERS = 'src/camera/helpers.c'


class CameraVectorSums(unittest.TestCase):
    """src/camera/helpers.c's vector_subtract and vector_add, GCC's code of them as make dc compiles the source, beside
    the image's, both on Specials from the same three vectors. Each runs with out apart from first and second, at
    first, and at second: out takes first before second is read, so an out at second gives first less first, or
    first twice, as camera_mode_pstone2's vector_add(&target, &pos, &pos) has it. GCC's code must leave each vector's
    floats, with GUARD words on either side, exactly as the image's does, and keep R8 to R15, FR12 to FR15, SZ and
    FR."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        cls.image, cls.memory, _ = shipped(Path(scratch.name), CAMERA_VECTORS)
        cls.names = image_names()
        library = Path(scratch.name) / 'console.so'
        compile_console(library)
        cls.console = Console(library)
        obj = Path(scratch.name) / 'helpers.o'
        built = subprocess.run([str(SH_ELF / 'bin/sh-elf-gcc'), *gcc_flags(SH_ELF), '-Os', '-isystem',
                                str(SH4ZAM / 'include'), '-Isdk/include', '-Isrc', '-Imodules', '-I.', '-c', '-o',
                                str(obj), CAMERA_HELPERS], cwd=ROOT, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True)
        if built.returncode or built.stdout:
            raise AssertionError(f'{CAMERA_HELPERS}:\n{built.stdout}')
        cls.linked = linked(obj, {})

    def run_on(self, code, memory, entry, vectors, arguments, fr):
        """The words from V1 - 4 * GUARD on, once the code at entry returns, called as GCC's code calls a function
        with FPSCR.FR as fr gives it, vectors' words put at V1, V1 + 0x10 and V1 + 0x20, and arguments in R4 to R6.
        Checks that the run keeps R8 to R15, FR12 to FR15, SZ and FR, and stores to the out vector alone, besides
        the stack."""
        machine = Specials(self.console)
        machine.code, machine.memory = code, dict(memory)
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        machine.fr = fr
        for i, word in enumerate((UNSET,) * GUARD + tuple(word for vector in vectors for word in (*vector, UNSET))
                                 + (UNSET,) * GUARD):
            machine.store(V1 - 4 * GUARD + 4 * i, word)
        machine.written.clear()
        kept = (machine.r[8:], machine.front[12:])
        machine.run(entry, arguments)
        self.assertEqual((machine.r[8:], machine.front[12:], machine.sz, machine.fr), (*kept, 0, fr))
        out = arguments[2]
        self.assertEqual(sorted(machine.written - set(range(out, out + 12)) - set(CALL_STACK)), [])
        return machine.words(V1 - 4 * GUARD, 12 + 2 * GUARD)

    def test_sums_and_differences_leave_each_vector_as_the_image_does_however_out_lies(self):
        rng = random.Random(0x5e7)
        edges = (*FLOAT_EDGES, *NONFINITE)

        def word():
            if rng.random() < 0.2:
                return rng.choice(edges)
            return bits(rng.uniform(0.01, 10000.0)) ^ rng.choice((0, sh4.SIGN))

        code, image, names = self.linked
        compared = 0
        for name in ('vector_subtract', 'vector_add'):
            for case in range(HELPER_CASES * 4):
                vectors = [tuple(word() for _ in range(3)) for _ in range(3)]
                first, second, apart = V1, V1 + 0x10, V1 + 0x20
                out = (apart, first, second)[case % 3]
                fr = case // 3 % 2
                with self.subTest(function=name, case=case, out=out, fr=fr):
                    want = self.run_on(self.image, self.memory, self.names[name], vectors, (first, second, out), fr)
                    got = self.run_on(code, image, names[name], vectors, (first, second, out), fr)
                    self.assertEqual([f'{w:#010x}' for w in got], [f'{w:#010x}' for w in want])
                    compared += 1
        self.assertEqual(compared, 2 * HELPER_CASES * 4)


# the rows of SPLITS whose code and data the image's runtime atan2, asinf and acosf run: their bodies, the series they
# call, the series' tables and constants, and errno
RUNTIME_ARCS = (('sdk/runtime/atan2.c', 'P'), ('sdk/runtime/asinf.c', 'P'), ('sdk/runtime/acosf.c', 'P'),
                ('sdk/runtime/_i_atn2s.c', 'P'), ('sdk/runtime/_i_atans.c', 'P'), ('sdk/runtime/_i_asins.c', 'P'),
                ('sdk/runtime/_i_acoss.c', 'P'), ('sdk/runtime/_i_ldes.c', 'P'), ('sdk/runtime/_a_atans.c', 'P'),
                ('sdk/runtime/_i_fmds.c', 'P'), ('sdk/runtime/_i_atans.c', 'C'), ('sdk/runtime/_a_atans.c', 'C'),
                ('sdk/runtime/consts.c', 'C'), ('sdk/runtime/_errno.c', 'B'))
# how far each port body's angle may lie from the image's, in radians: SH4ZAM's documented error at five terms for
# the arctangent, and for the arcsine and arccosine, each with the runtime series' own error beside it
ARCTANGENT_NEAR, ARCSINE_NEAR = 1.5e-5, 1e-5


class Arcs(Specials):
    """Specials, taught SHAD, by which the runtime's series scale a float's exponent."""

    def do_shad(self, source, target):
        # a count's sign picks the way: a negative count shifts right, the sign in, by its magnitude's low 5 bits,
        # and -32 fills with the sign
        count, n = self.r[self.number(source)], self.number(target)
        if count & sh4.SIGN:
            self.r[n] = signed(self.r[n]) >> 1 + (~count & 31) & 0xffffffff
        else:
            self.r[n] = self.r[n] << (count & 31) & 0xffffffff


class TextureBounce(unittest.TestCase):
    """Read the polygon list at the instant a three-key animation turns around."""

    def test_texture_and_coordinates_at_the_peak(self):
        toolchain()
        with tempfile.TemporaryDirectory() as scratch:
            code, image, names = link_game_test(Path(scratch), 'texture_anim_apply', 'src/draw/texture_anim.c',
                                               'engine/dc/divide.s')
            console = Alignment.console(scratch)
            model, anim, uvs, textures = V1, V1 + 64, V1 + 128, V1 + 192
            for frames, stepped, coordinates in product(range(2, 257), (False, True), (False, True)):
                with self.subTest(frames=frames, stepped=stepped, coordinates=coordinates):
                    machine = Machine(console)
                    machine.code, machine.memory = code, dict(image)
                    machine.stubs[names['__udivsi3_i4i']] = udivide
                    machine.r[15] = STACK
                    machine.store(model + 4, V2)
                    # Bounce, optionally stepped. Each frame lasts three ticks.
                    descriptor = (5 if stepped else 1, frames, 3, 0, uvs if coordinates else 0, textures, 0)
                    for i, word in enumerate(descriptor):
                        machine.store(anim + 4 * i, word)
                    for address, shorts in ((textures, (1, 3, 0, 100, 101, 102)),
                                            (uvs, (1, 3, 0, 1, 0, 0, 64, -64, 128, -128)),
                                            (V2, (17, 23, 5, 7))):
                        for i, value in enumerate(shorts):
                            machine.store_sized(address + 2 * i, value, 2)
                    machine.run(names['texture_anim_apply'], arguments=(model, anim, frames * 3))
                    # Blending takes the texture from the first key of the final pair even at weight one.
                    texture = 101 if coordinates and not stepped else 102
                    uv = (128, -128 & 0xffff) if coordinates else (5, 7)
                    self.assertEqual(tuple(machine.load_sized(V2 + 2 * i, 2) for i in range(4)), (texture, 23, *uv))


class NinjaFraction(unittest.TestCase):
    """Check the returned fraction and the integral part Ninja leaves in FracInt, including both signs of zero."""

    def test_split(self):
        toolchain()
        with tempfile.TemporaryDirectory() as scratch:
            for level in LEVELS:
                obj = Path(scratch) / 'fraction.o'
                self.assertIsNone(compile_sh4(obj, 'sdk/ninja/njFraction.c', level))
                code, memory, names = linked(obj, {'_modff'})
                symbols = subprocess.check_output([SH_ELF / 'bin/sh-elf-nm', obj.with_suffix('.elf')], text=True)
                whole = int(next(line.split()[0] for line in symbols.splitlines() if line.endswith(' _FracInt')), 16)
                for word in (0x7fc01234, 0xff800001):
                    calls = []
                    machine = Machine(None)
                    machine.code, machine.memory = code, dict(memory)
                    machine.r[15] = STACK
                    machine.stubs[names['_modff']] = lambda cpu: calls.append((cpu.front[4], cpu.r[4]))
                    machine.run(names['njFraction'], floats=[word])
                    self.assertEqual(calls, [(word, whole)])
                def modff(cpu):
                    fraction, integral = math.modf(float_of(cpu.front[4]))
                    cpu.store(cpu.r[4], bits(integral))
                    cpu.front[0] = bits(fraction)

                for word in self.cases():
                    machine = Machine(None)
                    machine.code, machine.memory = code, dict(memory)
                    machine.r[15] = STACK
                    machine.stubs[names['_modff']] = modff
                    machine.run(names['njFraction'], floats=[word])
                    sign = word & 0x80000000
                    if (word & 0x7fffffff) >= 0x4b000000:
                        integral, fraction = word, sign
                    else:
                        value = float(sh4.exact(word))
                        integral = bits(int(value)) | sign
                        fraction = bits(value - int(value)) | sign
                    self.assertEqual((machine.load(whole), machine.front[0]), (integral, fraction), (level, hex(word)))
                    self.assertEqual({p for p in machine.written if p not in CALL_STACK}, set(range(whole, whole + 4)))

    @staticmethod
    def cases():
        # Either side of every power of two, from the smallest normal through 2^23, and the large integral inputs.
        for sign in (0, 0x80000000):
            yield sign
            for exponent in range(1, 255):
                for mantissa in (0, 1, 0x400000, 0x7fffff):
                    yield sign | (exponent << 23) | mantissa
            yield sign | 0x7f800000


class RuntimeArcs(unittest.TestCase):
    """The C runtime's atan2, asinf and acosf as make dc compiles them, which return SH4ZAM's arctangent, arcsine and
    arccosine, beside the image's, which run the runtime's series and set errno, both on Specials. src/collision's
    mesh.src calls atan2 and asinf for a polygon's unit normal, and njChunkSpotLight acosf. Each angle lies within
    ARCTANGENT_NEAR or ARCSINE_NEAR of the image's wherever the image's is a number: atan2 in every direction at
    magnitudes from 2^-100 to 2^100, the unit normals' among them, and on the axes, where it keeps y's sign, as the
    image's does, -0 among them; asinf and acosf from -1 to 1. Where the image's is a NaN, at (0, 0) and past 1 in
    size, the port gives a 0 of y's sign, or the nearer end of the range. GCC's code stores nothing but to its stack,
    and errno, which the image's sets for a NaN, stays as it was."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        cls.image, cls.memory, cls.starts = shipped(Path(scratch.name), RUNTIME_ARCS)
        library = Path(scratch.name) / 'console.so'
        compile_console(library)
        cls.console = Console(library)
        cls.linked = {}
        for source in ('sdk/runtime/atan2.c', 'sdk/runtime/asinf.c', 'sdk/runtime/acosf.c'):
            obj = Path(scratch.name) / f'{Path(source).stem}.o'
            failed = compile_sh4(obj, source, '-Os')
            if failed:
                raise AssertionError(f'{source}:\n{failed}')
            cls.linked[source] = linked(obj, {})

    def run_on(self, code, memory, entry, floats):
        """FR0 once the code at entry returns, called as GCC's code calls a function of floats, in FR4 on, and the
        addresses it stored to outside the stack."""
        machine = Arcs(self.console)
        machine.code, machine.memory = code, dict(memory)
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        machine.written.clear()
        kept = (machine.r[8:], machine.front[12:])
        machine.run(entry, (), floats)
        self.assertEqual((machine.r[8:], machine.front[12:], machine.sz, machine.fr), (*kept, 0, 0))
        return machine.front[0], machine.written - set(CALL_STACK)

    def both(self, source, *values):
        """The image's result and stores, and the port's, for source's function of values."""
        floats = [bits(value) for value in values]
        shipped = self.run_on(self.image, self.memory, self.starts[source, 'P'], floats)
        code, image, names = self.linked[source]
        port = self.run_on(code, image, names[Path(source).stem], floats)
        self.assertEqual(port[1], set(), f'{source} stores outside its stack')
        return shipped, port[0]

    def test_atan2_lies_near_the_images_in_every_direction(self):
        rng = random.Random(0xa7a2)
        for magnitude in (2.0 ** -100, 1e-19, 1e-3, 1.0, 300.0, 1e5, 1e18, 2.0 ** 100):
            for turn in range(64):
                angle = 2 * math.pi * (turn + rng.random()) / 64 - math.pi
                y, x = magnitude * math.sin(angle), magnitude * math.cos(angle)
                with self.subTest(y=y, x=x):
                    (shipped, _), port = self.both('sdk/runtime/atan2.c', y, x)
                    self.assertLessEqual(abs(host(port) - host(shipped)), ARCTANGENT_NEAR)

    def test_atan2_keeps_ys_sign_on_the_axes_and_gives_0_at_the_origin(self):
        for magnitude in (1e-30, 1.0, 1e30):
            for y, x in ((0.0, -1.0), (-0.0, -1.0), (0.0, 1.0), (-0.0, 1.0), (1.0, 0.0), (1.0, -0.0), (-1.0, 0.0),
                         (-1.0, -0.0)):
                y, x = y * magnitude, x * magnitude
                with self.subTest(y=y, x=x):
                    (shipped, _), port = self.both('sdk/runtime/atan2.c', y, x)
                    self.assertLessEqual(abs(host(port) - host(shipped)), ARCTANGENT_NEAR)
                    self.assertEqual(port & sh4.SIGN, shipped & sh4.SIGN)
        # the image's divides 0 by 0, gives a NaN and sets errno; the port gives a 0 of y's sign
        for y, x in ((0.0, 0.0), (-0.0, 0.0), (0.0, -0.0), (-0.0, -0.0)):
            with self.subTest(y=y, x=x):
                (shipped, stored), port = self.both('sdk/runtime/atan2.c', y, x)
                self.assertTrue(nonfinite(shipped))
                self.assertTrue(stored)
                self.assertEqual(port, bits(y))

    def test_asinf_and_acosf_lie_near_the_images_from_minus_1_to_1(self):
        values = [i / 128 - 1 for i in range(257)] + [s * (1 - 2.0 ** -k) for s in (1, -1) for k in (8, 16, 24)]
        values += [s * v for s in (1, -1) for v in (2.0 ** -20, 2.0 ** -126, 0.0)]
        for source in ('sdk/runtime/asinf.c', 'sdk/runtime/acosf.c'):
            for value in values:
                with self.subTest(source=source, value=value):
                    (shipped, _), port = self.both(source, value)
                    self.assertLessEqual(abs(host(port) - host(shipped)), ARCSINE_NEAR)

    def test_asinf_and_acosf_give_the_nearer_end_past_1(self):
        ends = {'sdk/runtime/asinf.c': (math.pi / 2, -math.pi / 2), 'sdk/runtime/acosf.c': (0.0, math.pi)}
        for source, (above, below) in ends.items():
            for value, end in ((1.0 + 2.0 ** -23, above), (2.0, above), (-1.0 - 2.0 ** -23, below), (-2.0, below)):
                with self.subTest(source=source, value=value):
                    (shipped, stored), port = self.both(source, value)
                    self.assertTrue(nonfinite(shipped))
                    self.assertTrue(stored)
                    self.assertLessEqual(abs(host(port) - end), ARCSINE_NEAR)


# NinjaPlanes' sources: the two plane distances, and those whose code theirs calls, the image's and GCC's alike
P2PL, PL2PL = 'sdk/ninja/njDistanceP2PL.c', 'sdk/ninja/njDistancePL2PL.c'
PARALLEL, ROOTS = 'sdk/ninja/njIsParalellPL2PL.c', 'sdk/ninja/njSqrt.c'
# where a plane case puts its second plane, past V2's six floats, and the line or foot it writes
PLANE2, FOOT = 0x3000, OUT


def plane_vector(rng):
    """A plane's vector as the game's planes have them: of a length from 1/4 to 4, now and then a unit axis."""
    if rng.random() < 0.2:
        return [rng.choice((-1.0, 1.0)) if axis == 2 else 0.0 for axis in rng.sample(range(3), 3)]
    while True:
        vector = [rng.uniform(-1.0, 1.0) for _ in range(3)]
        length = math.sqrt(sum(each * each for each in vector))
        if length > 0.1:
            scale = rng.uniform(0.25, 4.0) / length
            return [each * scale for each in vector]


def plane(rng, vector):
    """A plane's six floats' bits: a point within 1000 of the origin on each axis, then vector."""
    return tuple(bits(each) for each in (*(rng.uniform(-1000.0, 1000.0) for _ in range(3)), *vector))


def point_to_plane(rng, pick):
    """A call of njDistanceP2PL: p, of pick's floats, at V1, pl at V2, and cp at FOOT or, now and then, NULL."""
    cp = rng.choice((FOOT, FOOT, 0))
    words = ((V1, picked(pick, 3)), (V2, plane(rng, plane_vector(rng))), *(((FOOT, (UNSET,) * 3),) if cp else ()))
    return Case((V1, V2, cp), (), words, picked(pick, 16))


def plane_to_plane(rng, pick):
    """A call of njDistancePL2PL: pl1 at V1, pl2 at PLANE2, and l at FOOT or, now and then, NULL. Now and then
    pl2's vector is pl1's scaled, which njIsParalellPL2PL takes as parallel. Else their cosine lies within 0.95 of 0,
    clear of its 0.975, so that GCC's test and the image's agree."""
    v1 = plane_vector(rng)
    if rng.random() < 0.15:
        scale = rng.choice((-1.0, 1.0)) * rng.uniform(0.25, 4.0)
        v2 = [each * scale for each in v1]
    else:
        while True:
            v2 = plane_vector(rng)
            dot = sum(a * b for a, b in zip(v1, v2))
            if abs(dot) < 0.95 * math.sqrt(sum(a * a for a in v1) * sum(b * b for b in v2)):
                break
    line = rng.choice((FOOT, FOOT, 0))
    words = ((V1, plane(rng, v1)), (PLANE2, plane(rng, v2)), *(((FOOT, (UNSET,) * 6),) if line else ()))
    return Case((V1, PLANE2, line), (), words, picked(pick, 16))


class NinjaPlanes(unittest.TestCase):
    """njDistanceP2PL's and njDistancePL2PL's port sides, as make dc compiles them, at each of LEVELS, beside the
    image's code, as ImageCode runs its helpers: from the same cases, with FPSCR.FR clear and set, each float GCC's code
    leaves within TURNED_NEAR of its scale. njDistanceP2PL takes 1 over the plane's vector's length by one FSRRA of
    its squared length, for both its distance and its foot. njDistancePL2PL takes its line's vector by the shipped
    products, and its point over the determinant, the vector's squared length, by the square of FSRRA of that. The
    planes' vectors are as the game's are, from 1/4 to 4 long, and njDistancePL2PL's are parallel, which it hands to
    njDistanceP2PL, or clear of it."""
    PLANES = (Helper(P2PL, 'njDistanceP2PL', 'float', point_to_plane, (ROOTS,)),
              Helper(PL2PL, 'njDistancePL2PL', 'float', plane_to_plane, (PARALLEL, P2PL, ROOTS)))
    helper_call = ImageCode.helper_call
    assert_made_near = ImageCode.assert_made_near
    run_helpers = ImageCode.run_helpers

    @classmethod
    def setUpClass(cls):
        toolchain()
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        rows = sorted({(source, 'PSG') for helper in cls.PLANES for source in (helper.source, *helper.beside)})
        cls.image, cls.memory, cls.starts = shipped(Path(scratch.name), rows)
        cls.names = image_names()
        library = Path(scratch.name) / 'console.so'
        compile_console(library)
        cls.console = Console(library)
        cls.linked = {}
        for level in LEVELS:
            for helper in cls.PLANES:
                objects = []
                for each in (helper.source, *helper.beside):
                    obj = Path(scratch.name) / f'{Path(each).stem}{level}.o'
                    if not obj.exists():
                        failed = compile_sh4(obj, each, level)
                        if failed:
                            raise AssertionError(f'{each} at {level}:\n{failed}')
                    objects.append(obj)
                obj = Path(scratch.name) / f'{Path(helper.source).stem}-beside{level}.o'
                subprocess.run([SH_ELF / 'bin/sh-elf-ld', '-EL', '-r', '-o', obj, *objects], check=True)
                cls.linked[level, helper.source] = linked(obj, {'_memset': set_bytes})

    def test_plane_distances_come_near_the_image(self):
        self.run_helpers(self.PLANES, 0x9e2, reads_xmtrx=False)


class InvertMatrix(unittest.TestCase):
    """njInvertMatrix as make dc compiles it, linked against SH4ZAM's out-of-line shz_mat4x4_inverse_sh4, at each
    of LEVELS beside the image's own njInvertMatrix and njDetMatrix. A matrix in memory (block-triangular, general
    4x4, or singular) leaves XMTRX bit-for-bit untouched while matching the image's inverse and singular fill; a
    null matrix inverts XMTRX in place."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        cls.image, cls.memory, cls.starts = shipped(Path(scratch.name), TURNS_AND_INVERSE)
        library = Path(scratch.name) / 'console.so'
        compile_console(library)
        cls.console = Console(library)
        split_c = Path(scratch.name) / 'njInvertMatrix.c'
        c, _ = split.split('sdk/ninja/njInvertMatrix.c',
                           (ROOT / 'sdk/ninja/njInvertMatrix.c').read_text('latin-1'),
                           str(split_c.with_name('njInvertMatrix_inline.s')))
        split_c.write_text('\n'.join(c), 'latin-1')
        cls.linked = {}
        for level in LEVELS:
            inv_obj = Path(scratch.name) / f'njInvertMatrix{level}.o'
            failed = compile_sh4(inv_obj, str(split_c), level)
            if failed:
                raise AssertionError(f'njInvertMatrix.c at {level}:\n{failed}')
            cls.linked[level] = linked(inv_obj, {})

    def call(self, code, memory, entry, xmtrx, fr, arg, words=()):
        machine = Specials(self.console)
        machine.code, machine.memory = code, dict(memory)
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        machine.fr = fr
        machine.banks[1 - fr][:] = xmtrx
        for address, run in words:
            for i, word in enumerate(run):
                machine.store(address + 4 * i, word)
        kept = (machine.r[8:], machine.front[12:])
        machine.run(entry, [arg])
        self.assertEqual((machine.r[8:], machine.front[12:], machine.sz, machine.fr), (*kept, 0, fr))
        return machine

    def test_in_memory_inverse_preserves_xmtrx_and_matches_image(self):
        rng = random.Random(0x41a7)
        # 1) block-triangular (w column = 0,0,0,1), 2) general 4x4, 3) singular
        block = [bits(v) for v in (
            1.5, 0.25, -0.5, 0.0,
            -0.25, 2.0, 0.75, 0.0,
            0.5, -0.75, 1.25, 0.0,
            3.0, -4.5, 2.25, 1.0,
        )]
        general = [bits(v) for v in (
            2.0, 0.5, -0.25, 0.125,
            -0.5, 1.75, 0.25, -0.25,
            0.25, -0.5, 1.5, 0.5,
            1.0, -2.0, 0.75, 2.5,
        )]
        singular = [0] * 16
        sentinel = [bits(rng.uniform(-50.0, 50.0)) for _ in range(16)]
        for name, matrix in (('block', block), ('general', general), ('singular', singular)):
            for fr in (0, 1):
                shipped_m = self.call(self.image, self.memory, self.starts['sdk/ninja/njInvertMatrix.c', 'PSG'],
                                      sentinel, fr, V1, ((V1, matrix),))
                want_words = [shipped_m.load(V1 + 4 * i) for i in range(16)]
                want_null = self.call(self.image, self.memory, self.starts['sdk/ninja/njInvertMatrix.c', 'PSG'],
                                      matrix, fr, 0)
                for level in LEVELS:
                    code, image, names = self.linked[level]
                    entry = names['njInvertMatrix']
                    with self.subTest(case=name, fr=fr, level=level, target='memory'):
                        got = self.call(code, image, entry, sentinel, fr, V1, ((V1, matrix),))
                        self.assertEqual(got.r[0], shipped_m.r[0])
                        self.assertEqual(list(got.xmtrx), sentinel)
                        got_words = [got.load(V1 + 4 * i) for i in range(16)]
                        if name == 'singular':
                            self.assertEqual(got_words, want_words)
                        else:
                            scale = max(1.0, *(abs(host(w)) for w in want_words))
                            for i, (a, b) in enumerate(zip(got_words, want_words)):
                                self.assertLessEqual(abs(host(a) - host(b)), TURNED_NEAR * scale,
                                                     f'{i}: {a:#010x} beside {b:#010x}')
                    with self.subTest(case=name, fr=fr, level=level, target='xmtrx'):
                        got_null = self.call(code, image, entry, matrix, fr, 0)
                        self.assertEqual(got_null.r[0], want_null.r[0])
                        if name == 'singular':
                            self.assertEqual(list(got_null.xmtrx), list(want_null.xmtrx))
                        else:
                            scale = max(1.0, *(abs(host(w)) for w in want_null.xmtrx))
                            for i, (a, b) in enumerate(zip(got_null.xmtrx, want_null.xmtrx)):
                                self.assertLessEqual(abs(host(a) - host(b)), TURNED_NEAR * scale,
                                                     f'{i}: {a:#010x} beside {b:#010x}')
