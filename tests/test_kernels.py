"""engine/dc's kernels, three ways. tests/kernels/kernels.c, built with the host's C compiler, holds the turns, which
run SH4ZAM, near the shipped instructions they stand for, and the batch's C model to them, on tests/kernels/console.c's
FIPR, FTRV and FSCA, and each window that calls a kernel, as it transcribes the window from its function's listing, near
those instructions. tools/windows.py --check holds the game's calls to their windows. Where SH_ELF, or make dc's default
tools/sh-elf, holds an SH-4 GCC, the asm test compiles engine/dc as make dc compiles its C, and runs each kernel's
instructions in tests/sh4.py, a reading of the instruction set, beside its model. The batch's asm must give its model's
bits, and each turn must come near its model for a vector shorter than 10^38. Each must leave what GCC's calls expect:
R8 to R15, FR12 to FR15, FPSCR.SZ clear, and FPSCR.FR and XMTRX as its contract says. Each loads its input floats
and stores its output floats, and touches no other memory but its frame. The caller's floats are NaNs, so an asm that
reads one it never set gives a NaN. It holds each kernel as GCC compiles it out of line. The window test
links the game's functions that are a window and no more with the kernels, and runs each in tests/sh4.py through its
call of the kernel, near the shipped calls it replaces."""

import ctypes
import functools
from itertools import product
import random
import re
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

import sh4
from support import ROOT, SH4ZAM, SH_ELF, compile_host, gcc_flags

KERNELS = ('engine/dc/xmtrx.c', 'engine/dc/turn.c')
# a model may spell FMUL and FMAC as * and fmaf, which round as the run sets the host's FPU, so the compiler may
# neither fuse nor fold them. The kernels run SH4ZAM's own headers, from SH4ZAM, in place of zam_host.h's stand-ins
HOST_FLAGS = ('-std=gnu17', '-O1', '-ffp-contract=off', '-frounding-math', '-Wall', '-Wextra', '-Werror',
              '-Iengine/dc', '-Itests/kernels', '-DZAM_HOST_SH4ZAM', '-isystem', str(SH4ZAM / 'include'))
# config/gcc.mk gives a source make dc compiles GCCFLAGS and one of LEVELS. Its intermediate code writes no code of
# its own, and the kernels include no header of a route's
LEVELS = ('-Os', '-O2')
# the cases each kernel runs at each level, on random inputs that take the edge cases now and then
CASES = 400
# the angles FSCA gives exact floats for, or that Ninja's tests of 0 tell apart
ANGLES = (0, 0x4000, 0x8000, 0xc000, 0x10000, 0x2000, 1, 0xffff, 0xffffffff)
# how far a window's float may lie from the shipped one, as a fraction of the largest magnitude among its vector's
# floats that feed it, as scales() gives it
NEAR = 2 ** -16
# the float of its vector that each turn about one axis keeps, by its kernel
KEPT = {'zam_vec3_turn_x': 0, 'zam_vec3_turn_y': 1, 'zam_vec3_turn_z': 2, 'zam_vec3_place_y': 1}
# where a call's memory lies, and the stack R15 starts at. A load where nothing was put reads 0s
STACK, IN, OUT, POS, WORK = 0x8000, 0x1000, 0x2000, 0x3000, 0x5000
# the sources of the windows that Windows runs whole, with the level config/gcc.mk gives them and the include
# directories make dc gives their route, the root last, and where the link puts their code
WINDOWED = ('src/player/player.c', 'src/camera/helpers.c')
WINDOWED_LEVEL = '-Os'
INCLUDES = ('-Isdk/include', '-Isrc', '-Imodules', '-I.')
TEXT = 0x10000
# the floats of the unit matrix, as njUnitMatrix and matrix_push_unit load it
UNIT = [0x3f800000 if i % 5 == 0 else 0 for i in range(16)]
# what each turn of njRotateX, njRotateY and njRotateZ makes of FSCA's sine and cosine with a null matrix: the two
# vectors its FTRVs take, each a float's four sources, and the two rows of the matrix their products replace.
# FLDI0 gives each 0, and FNEG the negated sine
TURNED = {
    'X': ((('zero', 'cos', 'sin', 'zero'), ('zero', '-sin', 'cos', 'zero')), (1, 2)),
    'Y': ((('cos', 'zero', '-sin', 'zero'), ('sin', 'zero', 'cos', 'zero')), (0, 2)),
    'Z': ((('cos', 'sin', 'zero', 'zero'), ('-sin', 'cos', 'zero', 'zero')), (0, 1)),
}
# each function of WINDOWED that is a window and no more: the vector it turns, work's in place or the x axis into
# out, and its turns, each as its axis, which of its three angles it reads and whether NEG negates it, as its
# listing gives them
WHOLE = {
    # turn_from_world at 0x8c045d88 and turn_to_world at 0x8c045e20 read work->ang, 8 bytes into work, and turn the
    # vector in place
    'turn_from_world': ('work', (('Y', 1, False), ('X', 0, True), ('Z', 2, True))),
    'turn_to_world': ('work', (('Z', 2, False), ('X', 0, False), ('Y', 1, True))),
    # turn_x_axis at 0x8c0ac25a reads ang and turns x into out
    'turn_x_axis': ('x', (('Z', 2, False), ('X', 0, False), ('Y', 1, True))),
}


class Models(unittest.TestCase):
    def test_kernels_come_near_the_shipped_floats(self):
        if not (SH4ZAM / 'include/sh4zam').is_dir():
            self.skipTest(f'no SH4ZAM headers under {SH4ZAM}')
        with tempfile.TemporaryDirectory() as scratch:
            program = Path(scratch) / 'kernels'
            compile_host(program, *HOST_FLAGS, 'tests/kernels/kernels.c', 'tests/kernels/console.c', *KERNELS, '-lm')
            ran = subprocess.run([str(program)], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                 text=True)
            self.assertEqual(ran.returncode, 0, ran.stdout)


def scales(name, vector, pos=None):
    """The scale of each float of name's result, which NEAR is a fraction of, as kernels.c's turn_scales gives it: the
    largest magnitude among the floats of vector, as bits, that feed it, plus pos's float for a place."""
    magnitudes = [abs(value(word)) for word in vector]
    kept = KEPT.get(name)
    found = [max(magnitude for j, magnitude in enumerate(magnitudes) if (i == kept) == (j == kept)) for i in range(3)]
    if name.startswith('zam_vec3_place'):
        found = [scale + abs(value(word)) for scale, word in zip(found, pos)]
    return found


def bits(value):
    """A float's bits, as a single float holds it."""
    return struct.unpack('<I', struct.pack('<f', value))[0]


def value(word):
    """The float whose bits are word."""
    return struct.unpack('<f', struct.pack('<I', word))[0]


class Console:
    """console.c's FIPR, FTRV and FSCA for tests/sh4.py, and the C models beside them, in one host library."""

    def __init__(self, library):
        self.library = ctypes.CDLL(str(library))
        self.library.console_fipr.restype = ctypes.c_uint32
        self.xmtrx = (ctypes.c_uint32 * 16).in_dll(self.library, 'dc_xmtrx')

    def fsca(self, angle):
        pair = (ctypes.c_uint32 * 2)()
        self.library.console_fsca(ctypes.c_uint32(angle), pair)
        return pair[0], pair[1]

    def fipr(self, m, n):
        return self.library.console_fipr((ctypes.c_uint32 * 4)(*m), (ctypes.c_uint32 * 4)(*n))

    def ftrv(self, xmtrx, v):
        vector = (ctypes.c_uint32 * 4)(*v)
        self.library.console_ftrv((ctypes.c_uint32 * 16)(*xmtrx), vector)
        return list(vector)

    def model(self, name, *arguments):
        """Run the kernel model in round-toward-zero mode and restore the host's previous rounding mode.
        Each list supplies writable float bits. Passing the same list twice passes one array."""
        arrays = {}
        passed = [arrays.setdefault(id(argument), (ctypes.c_uint32 * len(argument))(*argument))
                  if isinstance(argument, list) else
                  ctypes.c_int32(argument - (1 << 32) if argument >= 1 << 31 else argument)
                  for argument in arguments]
        mode = self.library.console_toward_zero()
        try:
            returned = getattr(self.library, name)(*passed)
        finally:
            self.library.console_rounding(mode)
        for argument, given in zip(arguments, passed):
            if isinstance(argument, list):
                argument[:] = list(given)
        return returned


class Watched(sh4.Machine):
    """tests/sh4.py's machine, which records in read each address a load reads, as written records each address a
    store writes."""

    def __init__(self, fpu):
        super().__init__(fpu)
        self.read = set()

    def load(self, address):
        self.read.update(range(address, address + 4))
        return super().load(address)


def floats(start, stride, count):
    """The ranges of addresses of count points' three floats, the first at start and each stride bytes past the
    last."""
    return [(start + i * stride, start + i * stride + 12) for i in range(count)]


class Assembly(unittest.TestCase):
    """Each asm body of engine/dc, as make dc's GCC compiles it at each of LEVELS, against its model."""

    @classmethod
    def setUpClass(cls):
        gcc, objdump = SH_ELF / 'bin/sh-elf-gcc', SH_ELF / 'bin/sh-elf-objdump'
        if not gcc.is_file() or not objdump.is_file() or not (SH4ZAM / 'include/sh4zam').is_dir():
            raise unittest.SkipTest(f'need SH-4 GCC and objdump under {SH_ELF} and SH4ZAM headers under {SH4ZAM}')
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        library = Path(scratch.name) / 'console.so'
        compile_host(library, *HOST_FLAGS, 'tests/kernels/console.c', *KERNELS, '-lm', shared=True)
        cls.console = Console(library)
        flags = ['-Isdk/include', '-isystem', str(SH4ZAM / 'include'), *gcc_flags(SH_ELF)]
        cls.code = {}
        for level in LEVELS:
            cls.code[level] = {}
            for source in KERNELS:
                obj = Path(scratch.name) / level / Path(source).with_suffix('.o').name
                obj.parent.mkdir(exist_ok=True)
                built = subprocess.run([str(gcc), *flags, level, '-c', '-o', str(obj), source], cwd=ROOT,
                                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                if built.returncode or built.stdout:
                    raise AssertionError(f'{source} at {level}:\n{built.stdout}')
                cls.code[level].update(sh4.functions(objdump, obj))

    def setUp(self):
        self.random = random.Random(0x5ca1ab1e)

    def float_bits(self, low, high):
        """A float of either sign whose magnitude lies from low to high, or now and then 0."""
        if self.random.random() < 1 / 16:
            return self.random.choice((0, sh4.SIGN))
        return bits(self.random.uniform(low, high)) ^ self.random.choice((0, sh4.SIGN))

    def angle(self):
        return self.random.choice(ANGLES) if self.random.random() < 0.25 else self.random.getrandbits(32)

    def matrix(self):
        return [self.float_bits(0.01, 4.0) for _ in range(16)]

    def machine(self, xmtrx, entry_fr):
        """A machine as GCC's code calls a function: every register but R15 and XMTRX holds junk, the floats NaNs,
        and FPSCR's PR and SZ are clear. FR selects either bank."""
        machine = Watched(self.console)
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        machine.fr = entry_fr
        machine.xmtrx[:] = xmtrx
        self.callers = (machine.r[8:], machine.front[12:])
        return machine

    def put(self, machine, address, words):
        for i, word in enumerate(words):
            machine.memory.update(zip(range(address + 4 * i, address + 4 * i + 4), word.to_bytes(4, 'little')))

    def got(self, machine, address, count):
        return [machine.load(address + 4 * i) for i in range(count)]

    def call(self, level, name, machine, *arguments, stacked=(), writes=(), reads=None):
        """Call name's code at level on machine, and check what GCC's callers rely on: R8 to R15 and the front
        bank's FR12 to FR15 as they were, SZ clear, and no store outside writes, ranges of addresses, but to the 64
        bytes below the stack, where the code may keep what it saves, and to its stacked arguments. Where reads
        gives ranges too, no load may read outside them, that frame, or the code's own object, which lies below
        IN."""
        machine.read.clear()
        returned = machine.call(self.code[level][name], arguments, stacked)
        self.assertEqual((machine.r[8:], machine.front[12:]), self.callers, 'a register GCC keeps')
        self.assertEqual(machine.sz, 0, 'FPSCR.SZ')
        frame = range(STACK - 64, STACK + 4 * len(stacked))
        stray = {address for address in machine.written if address not in frame and
                 not any(start <= address < end for start, end in writes)}
        self.assertFalse(stray, 'a store outside the outputs')
        if reads is not None:
            loose = {address for address in machine.read if address >= IN and address not in frame and
                     not any(start <= address < end for start, end in reads)}
            self.assertFalse(loose, 'a load outside the inputs')
        return returned

    def test_call_fails_a_store_outside_the_frame_and_the_outputs(self):
        # a function that stores its first argument where its second points
        self.code = {'any': {'store': [(0, 'mov.l', ['r4', '@r5']), (2, 'rts', []), (4, 'nop', [])]}}
        for address, fails in ((STACK - 64, False), (STACK, False), (OUT, False), (STACK - 68, True),
                               (STACK + 4, True), (STACK + 0x100, True)):
            with self.subTest(address=f'{address:#x}'):
                machine = self.machine(self.matrix(), 0)
                call = functools.partial(self.call, 'any', 'store', machine, 1, address, stacked=[2],
                                         writes=[(OUT, OUT + 12)])
                if fails:
                    self.assertRaisesRegex(AssertionError, 'a store outside the outputs', call)
                else:
                    call()

    def test_call_fails_a_load_outside_the_inputs(self):
        # a function that loads the word its first argument points to
        self.code = {'any': {'load': [(0, 'mov.l', ['@r4', 'r0']), (2, 'rts', []), (4, 'nop', [])]}}
        for address, fails in ((IN, False), (IN + 8, False), (STACK - 64, False), (0, False), (IN + 12, True),
                               (OUT, True), (STACK + 4, True)):
            with self.subTest(address=f'{address:#x}'):
                machine = self.machine(self.matrix(), 0)
                call = functools.partial(self.call, 'any', 'load', machine, address, reads=[(IN, IN + 12)])
                if fails:
                    self.assertRaisesRegex(AssertionError, 'a load outside the inputs', call)
                else:
                    call()

    def test_points(self):
        """The batch against its model, at counts of 0 to 9 and strides of 12 to 24 bytes. It loads each point's
        three floats and no more, and stores each result's three, none between them. In place, the points start at
        out or up to three floats past it, in out's own words."""
        for level in LEVELS:
            for case in range(CASES):
                entry_fr = (case // 10) % 2
                with self.subTest(level=level, case=case):
                    count = case % 10
                    in_stride, out_stride = (12 + 4 * self.random.randrange(4) for _ in range(2))
                    in_place = out_stride <= in_stride and case % 3 == 0
                    shift = 4 * self.random.randrange(4) if in_place else 0
                    xmtrx = self.matrix()
                    points = [self.float_bits(0.001, 1000.0) for _ in range(60)]
                    out = list(points) if in_place else [self.float_bits(0.001, 1000.0) for _ in range(60)]
                    machine = self.machine(xmtrx, entry_fr)
                    self.put(machine, IN, points)
                    self.put(machine, OUT, out)
                    source = OUT + shift if in_place else IN
                    self.call(level, 'zam_xmtrx_transform_points', machine, source, in_stride, OUT, out_stride,
                              stacked=[count], writes=floats(OUT, out_stride, count),
                              reads=floats(source, in_stride, count))
                    self.console.xmtrx[:] = xmtrx
                    # with out at or before the points and out_stride no more than in_stride, no result lands on a
                    # point not yet read, as xmtrx.h says, so the model reads a copy of them
                    given = (out if in_place else points)[shift // 4:]
                    self.console.model('zam_xmtrx_transform_points', given, in_stride, out, out_stride, count)
                    self.assertEqual(self.got(machine, OUT, 60), out)
                    self.assertEqual((machine.fr, machine.xmtrx), (entry_fr, xmtrx))

    def test_turns(self):
        """Each turn and place kernel as GCC compiles turn.c, near its host model for a vector and a move each shorter
        than 10^38, leaving what GCC's calls expect and XMTRX alone."""
        for level in LEVELS:
            for case in range(CASES):
                entry_fr = (case // 6) % 2
                xmtrx = self.matrix()
                vector = [self.float_bits(0.001, 1000.0) for _ in range(3)]
                pos = [self.float_bits(0.001, 1000.0) for _ in range(3)]
                x, y, z = (self.angle() for _ in range(3))
                for name, arguments, stacked, model in (
                        ('zam_vec3_turn_x', (x, IN, OUT), (), (x,)),
                        ('zam_vec3_turn_y', (y, IN, OUT), (), (y,)),
                        ('zam_vec3_turn_z', (z, IN, OUT), (), (z,)),
                        ('zam_vec3_turn_yxz', (x, y, z, IN), (OUT,), (x, y, z)),
                        ('zam_vec3_turn_zxy', (x, y, z, IN), (OUT,), (x, y, z)),
                        ('zam_vec3_place_y', (POS, y, IN, OUT), (), (pos, y)),
                        ('zam_vec3_place_xyz', (POS, x, y, z), (IN, OUT), (pos, x, y, z))):
                    with self.subTest(level=level, kernel=name, case=case):
                        machine = self.machine(xmtrx, entry_fr)
                        self.put(machine, IN, vector)
                        self.put(machine, POS, pos)
                        inputs = [(IN, IN + 12), *([(POS, POS + 12)] if name.startswith('zam_vec3_place') else [])]
                        self.call(level, name, machine, *arguments, stacked=stacked, writes=[(OUT, OUT + 12)],
                                  reads=inputs)
                        expected = [0, 0, 0]
                        self.console.model(name, *model, list(vector), expected)
                        for got, want, scale in zip(self.got(machine, OUT, 3), expected, scales(name, vector, pos)):
                            self.assertLessEqual(abs(value(got) - value(want)), NEAR * scale)
                        self.assertEqual((machine.fr, machine.xmtrx), (entry_fr, xmtrx))


def shipped_window(console, turns, vector):
    """vector, three floats' bits, as a window's shipped calls turn it: the unit matrix, each turn of turns, an
    (axis, angle) pair, as njRotateX, njRotateY or njRotateZ runs it with a null matrix, and njCalcVector's FTRV of
    the vector and 0. Both FTRVs of a turn read the matrix before either row is replaced."""
    matrix = list(UNIT)
    for axis, angle in turns:
        sine, cosine = console.fsca(angle & 0xffffffff)
        floats = {'zero': 0, 'sin': sine, '-sin': sine ^ sh4.SIGN, 'cos': cosine}
        vectors, rows = TURNED[axis]
        products = [console.ftrv(matrix, [floats[source] for source in sources]) for sources in vectors]
        for row, product in zip(rows, products):
            matrix[4 * row:4 * row + 4] = product
    return console.ftrv(matrix, [*vector, 0])[:3]


class Windows(unittest.TestCase):
    """Each function of WINDOWED that is a window and no more, as make dc's GCC compiles its source, linked with
    turn.c as GCC compiles it at each of LEVELS, against its shipped instructions on console.c's FSCA and FTRV. The
    run goes through the call to the kernel. For a vector and a move each shorter than 10^38, the function comes within
    NEAR of the shipped floats."""

    @classmethod
    def setUpClass(cls):
        tools = {name: SH_ELF / f'bin/sh-elf-{name}' for name in ('gcc', 'ld', 'objdump')}
        if not all(tool.is_file() for tool in tools.values()) or not (SH4ZAM / 'include/sh4zam').is_dir():
            raise unittest.SkipTest(f'no SH-4 GCC, ld and objdump under {SH_ELF}, or no SH4ZAM at {SH4ZAM}: SH_ELF '
                                    'names a toolchain, and SH4ZAM its headers')
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        library = Path(scratch.name) / 'console.so'
        compile_host(library, *HOST_FLAGS, 'tests/kernels/console.c', *KERNELS, '-lm', shared=True)
        cls.console = Console(library)
        flags = gcc_flags(SH_ELF)
        cls.code = {}
        for level in LEVELS:
            objects = []
            for source in (*WINDOWED, 'engine/dc/turn.c'):
                obj = Path(scratch.name) / level / Path(source).with_suffix('.o').name
                obj.parent.mkdir(exist_ok=True)
                own = ((WINDOWED_LEVEL, '-isystem', str(SH4ZAM / 'include'), *INCLUDES) if source in WINDOWED else
                       (level, '-isystem', str(SH4ZAM / 'include'), '-Isdk/include'))
                built = subprocess.run([str(tools['gcc']), *flags, *own, '-c', '-o', str(obj), source], cwd=ROOT,
                                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                if built.returncode or built.stdout:
                    raise AssertionError(f'{source} at {level}:\n{built.stdout}')
                objects.append(str(obj))
            # the sources' other names are left at 0: no function run here reaches one
            linked = Path(scratch.name) / level / 'linked.elf'
            built = subprocess.run([str(tools['ld']), '-EL', f'-Ttext={TEXT:#x}', '--unresolved-symbols=ignore-all',
                                    '-e', '0', '-nostdlib', '-o', str(linked), *objects],
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if built.returncode:
                raise AssertionError(f'the link at {level}:\n{built.stdout}')
            cls.code[level] = (sh4.functions(tools['objdump'], linked), sh4.image(tools['objdump'], linked))

    def test_functions_come_near_the_shipped_floats(self):
        chosen = random.Random(0x7e57ab1e)
        for level in LEVELS:
            functions, image = self.code[level]
            for name, (vector, turns) in WHOLE.items():
                self.assertIn(name, functions, 'GCC kept no code of its own for it')
                for case in range(CASES // 4):
                    with self.subTest(level=level, function=name, case=case):
                        angles = [chosen.choice(ANGLES) if chosen.random() < 0.25 else chosen.getrandbits(32)
                                  for _ in range(3)]
                        machine = sh4.Machine(self.console)
                        machine.r[15] = STACK
                        machine.banks[1][:] = xmtrx = [bits(chosen.uniform(-4.0, 4.0)) for _ in range(16)]
                        machine.memory.update(image)
                        if vector == 'work':
                            given = [bits(chosen.uniform(-1000.0, 1000.0)) for _ in range(3)]
                            for i, word in enumerate(angles + given):
                                machine.store((WORK + 8 if i < 3 else IN - 12) + 4 * i, word)
                        else:
                            given = [bits(1.0), 0, 0]
                            for i, word in enumerate(angles):
                                machine.store(WORK + 4 * i, word)
                        machine.call(functions[name], (WORK, IN), linked=functions.values())
                        turned = [(axis, -angles[i] if negated else angles[i]) for axis, i, negated in turns]
                        got = [value(machine.load(IN + 4 * i)) for i in range(3)]
                        want = [value(word) for word in shipped_window(self.console, turned, given)]
                        for got_float, want_float, scale in zip(got, want, scales(name, given)):
                            self.assertLessEqual(abs(got_float - want_float), NEAR * scale)
                        self.assertEqual((machine.fr, machine.xmtrx), (0, xmtrx))
                        self.assertEqual(machine.r[15], STACK)


def written(lines, start=0):
    """lines, each an instruction as sh-elf-objdump spells it, as sh4.functions() gives a function at start."""
    return [(start + 2 * i, mnemonic, sh4.OPERANDS.split(operands) if operands else [])
            for i, (mnemonic, operands) in enumerate(line.partition(' ')[::2] for line in lines)]


class Interpreter(unittest.TestCase):
    """tests/sh4.py's reading of what an instruction does."""

    def run_code(self, lines, machine=None, linked=()):
        machine = machine or sh4.Machine(None)
        machine.call(written(lines), linked=linked)
        return machine

    def test_rounds_toward_zero_and_flushes_a_denormal(self):
        # each exact result lies past half a step, where rounding to nearest would give the float above
        self.assertEqual(sh4.fmul(0x3f800001, bits(1.5)), 0x3fc00001)
        self.assertEqual(sh4.fadd(bits(1.0), bits(-1.25 * 2 ** -24)), 0x3f7ffffe)
        # a product under the least normal is 0, and so is a denormal operand
        self.assertEqual(sh4.fmac(bits(2.0 ** -100), bits(-(2.0 ** -30)), sh4.SIGN), sh4.SIGN)
        self.assertEqual(sh4.fmul(1, bits(2.0 ** 100)), 0)

    def test_runs_a_slot_whether_a_branch_takes_it_or_not(self):
        # T is clear, so BT/S falls through, and BF/S branches past the ADD of 4. both slots run
        machine = self.run_code(['mov #1,r1', 'tst r1,r1', 'bt.s c', 'add #1,r2', 'bf.s e', 'add #2,r2',
                                 'add #4,r2', 'rts ', 'nop '])
        self.assertEqual(machine.r[2], 3)

    def test_refuses_a_branch_a_jump_a_call_a_return_or_a_trap_in_a_slot_taken_or_not(self):
        # BRA's slot holds each, with T clear and then set. the SH-4 takes a slot illegal instruction exception at
        # each, whether or not it would branch
        for count, slot in product((1, 0), ('bt 8', 'bf 8', 'bt.s 8', 'bf.s 8', 'bra 8', 'rts ', 'jsr @r1', 'jmp @r1',
                                            'trapa #0xc3')):
            with self.subTest(t=int(not count), slot=slot), self.assertRaisesRegex(sh4.SlotIllegal, '0x6: '):
                self.run_code([f'mov #{count},r1', 'tst r1,r1', 'bra a', slot, 'nop ', 'rts ', 'nop '])

    def test_rts_returns_to_pr_as_it_found_it(self):
        # a restore of PR in RTS's slot reaches no branch of the RTS's: the call returns, and PR holds the word
        machine = sh4.Machine(None)
        machine.r[15] = STACK - 4
        machine.store(STACK - 4, 0x100)
        self.run_code(['rts ', 'lds.l @r15+,pr'], machine)
        self.assertEqual((machine.pr, machine.r[15]), (0x100, STACK))

    def test_names_xd_pairs_as_objdump_prints_them_while_sz_is_set(self):
        machine = sh4.Machine(None)
        machine.r[4] = 0x100
        machine.banks[1][0:2] = [11, 12]
        machine.banks[0][0:2] = [21, 22]
        self.run_code(['fschg ', 'fmov fr1,@-r4', 'fmov fr0,@-r4', 'fschg ', 'rts ', 'nop '], machine)
        self.assertEqual([machine.load(0xf0 + 4 * i) for i in range(4)], [21, 22, 11, 12])

    def test_names_a_pair_spelled_dr_or_xd_by_its_bank(self):
        # DR4 is FR4 and FR5, and XD4 is XF4 and XF5, which a run must not take for FR4
        machine = sh4.Machine(None)
        machine.r[4] = 0x100
        machine.store(0x108, 5)
        machine.store(0x10c, 6)
        machine.banks[0][4:6] = [1, 2]
        machine.banks[1][4:6] = [3, 4]
        self.run_code(['fschg ', 'fmov xd4,@r4', 'fmov dr4,xd2', 'add #8,r4', 'fmov @r4,xd6', 'fschg ', 'rts ',
                       'nop '], machine)
        self.assertEqual([machine.load(0x100), machine.load(0x104)], [3, 4])
        self.assertEqual(machine.banks[0], [0] * 4 + [1, 2] + [0] * 10)
        self.assertEqual(machine.banks[1], [0, 0, 1, 2, 3, 4, 5, 6] + [0] * 8)
        # an odd pair is no register, and with SZ clear FMOV moves one float, which DRn and XDn don't name
        for lines in (['fschg ', 'fmov xd5,@r4'], ['fschg ', 'fmov dr3,fr0'], ['fmov @r4,xd4'], ['fmov dr4,fr0']):
            with self.subTest(lines=lines), self.assertRaises(sh4.Unmodeled):
                self.run_code([*lines, 'rts ', 'nop '])

    def test_moves_a_pair_on_8_alone_and_one_float_on_4(self):
        # with SZ set FMOV moves a pair, which the SH-4 takes on 8 alone: off 8 it takes an address error. with SZ
        # clear the same FMOV moves one float, which lies on 4
        for line in ('fmov @r4,fr0', 'fmov fr0,@r4', 'fmov @r4+,fr0', 'fmov fr0,@-r4', 'fmov @(r0,r4),fr0',
                     'fmov fr0,@(r0,r4)'):
            for sz in (0, 1):
                with self.subTest(line=line, sz=sz):
                    machine = sh4.Machine(None)
                    machine.r[4] = 0x1004
                    run = functools.partial(self.run_code, [*['fschg '] * sz, line, *['fschg '] * sz, 'rts ', 'nop '],
                                            machine)
                    if sz:
                        self.assertRaisesRegex(sh4.Unmodeled, 'a pair off 8, at 0x', run)
                    else:
                        run()

    def test_jsr_sets_pr_before_its_slot(self):
        # the caller saves its PR, and JSR's slot pushes PR, which JSR has set to the address past the slot. the
        # callee at 0x20 returns there
        machine = sh4.Machine(None)
        machine.r[15] = STACK
        self.run_code(['sts.l pr,@-r15', 'mov #32,r1', 'jsr @r1', 'sts.l pr,@-r15', 'add #4,r15', 'lds.l @r15+,pr',
                       'rts ', 'nop '], machine, [written(['rts ', 'nop '], 0x20)])
        self.assertEqual([machine.load(STACK - 4), machine.load(STACK - 8)], [sh4.RETURNED, 8])

    def test_rts_returns_to_pr_as_it_found_it(self):
        # a load of PR in RTS's slot changes no RTS's target: the first function's RTS ends the run, and the callee's
        # returns to its caller, which goes on to set R0
        machine = sh4.Machine(None)
        machine.r[15] = STACK - 4
        machine.store(STACK - 4, 0x20)
        self.run_code(['rts ', 'lds.l @r15+,pr'], machine)
        self.assertEqual((machine.pr, machine.r[15]), (0x20, STACK))
        machine = sh4.Machine(None)
        machine.r[15] = STACK - 4
        machine.store(STACK - 4, sh4.RETURNED)
        self.run_code(['mov #32,r1', 'jsr @r1', 'nop ', 'mov #7,r0', 'rts ', 'nop '], machine,
                      [written(['rts ', 'lds.l @r15+,pr'], 0x20)])
        self.assertEqual(machine.r[0], 7)

    def test_refuses_two_functions_at_one_address_before_it_runs(self):
        # functions() counts each function of an unlinked object from its section's start, where another starts too
        machine = sh4.Machine(None)
        with self.assertRaisesRegex(ValueError, 'two functions at 0x0'):
            self.run_code(['mov #1,r0', 'rts ', 'nop '], machine, [written(['mov #2,r0', 'rts ', 'nop '])])
        self.assertEqual(machine.counted, 0)

    @unittest.skipUnless((SH_ELF / 'bin/sh-elf-as').is_file() and (SH_ELF / 'bin/sh-elf-objdump').is_file(),
                         f'no sh-elf-as and sh-elf-objdump under {SH_ELF}')
    def test_refuses_an_image_whose_sections_share_an_address(self):
        # two functions of their own sections, each with a pool at 4, as an unlinked object holds them
        with tempfile.TemporaryDirectory() as scratch:
            source, obj = Path(scratch) / 'two.s', Path(scratch) / 'two.o'
            source.write_text(''.join(f'\t.section .text.{name},"ax"\n_{name}:\n\tmov.l 1f,r0\n\trts\n\tnop\n'
                                      f'\t.align 2\n1:\t.long {word}\n' for name, word in (('a', 1), ('b', 2))))
            subprocess.run([str(SH_ELF / 'bin/sh-elf-as'), '-little', '-o', str(obj), str(source)], check=True)
            found = sh4.functions(SH_ELF / 'bin/sh-elf-objdump', obj)
            self.assertEqual([found[name][0][0] for name in ('a', 'b')], [0, 0])
            with self.assertRaisesRegex(ValueError, 'two sections at 0x0'):
                sh4.image(SH_ELF / 'bin/sh-elf-objdump', obj)

    def test_stops_at_an_instruction_it_does_not_know(self):
        with self.assertRaisesRegex(sh4.Unmodeled, 'fsqrt'):
            self.run_code(['fsqrt fr0', 'rts ', 'nop '])

    def test_addresses_r0_plus_rn_and_a_displacement_plus_rn(self):
        # each load and store reaches R0 + R5 or a displacement + R5, and none R0 or R5 alone, which hold other words
        machine = sh4.Machine(None)
        machine.r[0], machine.r[5] = 0x40, 0x100
        for address, word in ((0x40, 1), (0x100, 2), (0x140, 0x3f800000), (0x108, 0x12345678)):
            machine.store(address, word)
        machine.written.clear()
        self.run_code(['fmov.s @(r0,r5),fr1', 'mov.l @(r0,r5),r2', 'mov.l @(8,r5),r3', 'add #4,r0',
                       'fmov.s fr1,@(r0,r5)', 'mov.l r3,@(12,r5)', 'add #4,r0', 'mov.l r2,@(r0,r5)', 'rts ', 'nop '],
                      machine)
        self.assertEqual((machine.front[1], machine.r[2], machine.r[3]), (0x3f800000, 0x3f800000, 0x12345678))
        self.assertEqual([machine.load(0x140 + 4 * i) for i in range(3)], [0x3f800000, 0x3f800000, 0x3f800000])
        self.assertEqual(machine.load(0x10c), 0x12345678)
        self.assertEqual(sorted(machine.written), [*range(0x10c, 0x110), *range(0x144, 0x14c)])
        self.assertEqual([machine.load(0x40), machine.load(0x100)], [1, 2])

    def test_reads_and_writes_fpscr_as_the_model_fixes_it(self):
        # STS reads RM = 1 and DN, which the model fixes, and SZ and FR. LDS sets SZ, FR and the flag and cause fields,
        # and refuses a word under which the model computes nothing: another RM, DN clear, PR, or an enable
        machine = self.run_code(['sts fpscr,r1', 'rts ', 'nop '])
        self.assertEqual(machine.r[1], 0x00040001)
        machine = sh4.Machine(None)
        machine.store(0x20, 0x00341041)
        self.run_code(['mov.l 20,r2', 'lds r2,fpscr', 'sts fpscr,r3', 'rts ', 'nop '], machine)
        self.assertEqual((machine.r[3], machine.sz, machine.fr, machine.exceptions), (0x00341041, 1, 1, 0x1040))
        for word in (0x00040000, 0x00000001, 0x000c0001, 0x00040801, 0x00440001):
            with self.subTest(word=f'{word:#010x}'), self.assertRaisesRegex(sh4.Unmodeled, 'FPSCR'):
                machine = sh4.Machine(None)
                machine.store(0x20, word)
                self.run_code(['mov.l 20,r2', 'lds r2,fpscr', 'rts ', 'nop '], machine)

    def test_runs_the_integer_steps_of_a_soft_float_compare(self):
        # SHLD shifts left by a count of 0 or more, and right by a negative count's magnitude, zeros in. MUL.L leaves
        # the low word of its product in MACL. MOV.W loads a pool's half sign-extended
        machine = sh4.Machine(None)
        machine.memory.update({0x40: 0xff, 0x41: 0x80})
        machine.r[1], machine.r[2] = 0xff7fffff, 0x80000001
        self.run_code(['mov #-23,r6', 'mov r1,r3', 'shld r6,r3', 'mov #4,r6', 'mov r2,r4', 'shld r6,r4',
                       'extu.b r3,r5', 'mov r1,r7', 'and r2,r7', 'mov r1,r8', 'or r2,r8', 'mov r1,r9', 'xor r2,r9',
                       'cmp/hi r2,r1', 'movt r10', 'mul.l r2,r1', 'sts macl,r11', 'mov.w 40,r12', 'rts ', 'nop '],
                      machine)
        self.assertEqual([machine.r[n] for n in (3, 4, 5, 7, 8, 9, 10, 11, 12)],
                         [0x1fe, 0x10, 0xfe, 0x80000001, 0xff7fffff, 0x7f7ffffe, 1, 0x7f7fffff, 0xffff80ff])

    @unittest.skipUnless((SH_ELF / 'bin/sh-elf-ar').is_file() and (SH_ELF / 'bin/sh-elf-objdump').is_file(),
                         f'no sh-elf-ar and sh-elf-objdump under {SH_ELF}')
    def test_runs_libgccs_unordered_compare(self):
        # GCC's code calls libgcc's __unordsf2 for __builtin_isunordered of two floats. it reads FPSCR, and
        # writes it back with the cause cleared and, for a signaling NaN, whose fraction's top bit the SH-4 sets,
        # the invalid operation's cause and flag
        library = next((SH_ELF / 'lib/gcc/sh-elf').glob('*/libgcc.a'))
        objdump = SH_ELF / 'bin/sh-elf-objdump'
        quiet, signaling, infinite, one = 0x7fbfffff, 0x7fc00000, 0x7f800000, 0x3f800000
        invalid = 0x00010040
        with tempfile.TemporaryDirectory() as scratch:
            subprocess.run([str(SH_ELF / 'bin/sh-elf-ar'), 'x', str(library), 'unordsf2.o'], cwd=scratch, check=True)
            obj = Path(scratch) / 'unordsf2.o'
            code, memory = sh4.functions(objdump, obj)['__unordsf2'], sh4.image(objdump, obj)
        for a, b, unordered, raised in ((one, infinite, 0, 0), (infinite, infinite | sh4.SIGN, 0, 0),
                                        (quiet, one, 1, 0), (one, quiet | sh4.SIGN, 1, 0), (quiet, quiet, 1, 0),
                                        (signaling, one, 1, invalid), (one, signaling, 1, invalid),
                                        (sh4.SIGN, 0, 0, 0)):
            with self.subTest(a=f'{a:#010x}', b=f'{b:#010x}'):
                machine = sh4.Machine(None)
                machine.memory = dict(memory)
                machine.exceptions = 0x00002004
                machine.front[4], machine.front[5] = a, b
                self.assertEqual(machine.call(code), unordered)
                self.assertEqual(machine.fpscr, 0x00040005 | raised)

    def test_stops_at_an_operand_it_does_not_address_or_that_names_no_register(self):
        # a load at GBR, and an operand that names FPUL where an instruction takes a register of the file
        for line, said in (('mov.l @(4,gbr),r0', 'a memory operand: @(4,gbr)'),
                           ('add fpul,r1', 'an operand that names no register: fpul'),
                           ('fmov.s @(r0,r5),fpul', 'an operand that names no register: fpul')):
            with self.subTest(line=line), self.assertRaisesRegex(sh4.Unmodeled, re.escape(said)):
                self.run_code([line, 'rts ', 'nop '])


# a program that stores floats through shz_vec3_deref and reads them by their own structure, as math.c does an
# NJS_POINT3's, and the other way about, each through another pointer. It exits 0 where each read sees the store
ALIASED = """typedef struct {
    float x, y, z;
} point;

__attribute__((noinline)) static point stored(point *p, float *floats, shz_vec3_t v)
{
    point before = *p;
    point after;

    shz_vec3_deref(floats) = v;
    after = *p;
    after.x -= before.x;
    return after;
}

__attribute__((noinline)) static shz_vec3_t loaded(float *floats, point *p, point v)
{
    shz_vec3_t before = shz_vec3_deref(floats);
    shz_vec3_t after;

    *p = v;
    after = shz_vec3_deref(floats);
    after.x -= before.x;
    return after;
}

int main(void)
{
    point p = {1.0F, 2.0F, 3.0F};
    point moved = stored(&p, &p.x, shz_vec3_init(5.0F, 6.0F, 7.0F));
    shz_vec3_t seen;

    p.x = 1.0F;
    seen = loaded(&p.x, &p, moved);
    return !(moved.x == 4.0F && moved.y == 6.0F && seen.x == 3.0F && seen.y == 6.0F);
}
"""


class HostBuild(unittest.TestCase):
    """support.compile_host's build of the tree's C for the host, and tests/kernels/zam_host.h's stand-ins for
    SH4ZAM, which a non-matching build includes."""

    def test_keeps_assert_where_a_caller_defines_ndebug(self):
        with tempfile.TemporaryDirectory() as scratch:
            source, program = Path(scratch) / 'fails.c', Path(scratch) / 'fails'
            source.write_text('#include <assert.h>\n\nint main(void)\n{\n    assert(0);\n    return 0;\n}\n')
            compile_host(program, str(source), '-DNDEBUG', nonmatching=False)
            self.assertNotEqual(subprocess.run([str(program)], stderr=subprocess.DEVNULL).returncode, 0)

    def test_stands_in_for_sh4zam_whatever_the_host_holds(self):
        # a sh4zam/shz_sh4zam.h on the host's include path, which a build that doesn't ask for SH4ZAM never reads
        with tempfile.TemporaryDirectory() as scratch:
            ambient = Path(scratch) / 'ambient/sh4zam'
            ambient.mkdir(parents=True)
            (ambient / 'shz_sh4zam.h').write_text('#error the host\'s SH4ZAM\n')
            source, program = Path(scratch) / 'shim.c', Path(scratch) / 'shim'
            source.write_text('int main(void)\n{\n    return shz_fmaf(2.0F, 3.0F, 1.0F) != 7.0F;\n}\n')
            compile_host(program, '-isystem', str(ambient.parent), str(source))
            self.assertEqual(subprocess.run([str(program)]).returncode, 0)

    def test_reaches_floats_through_shz_vec3_deref_beside_their_own_type(self):
        # a store through shz_vec3_deref, then a read of the floats' structure through another pointer, and the other
        # way about. a deref that may not alias the structure lets GCC at -O2 read the floats from before the store
        with tempfile.TemporaryDirectory() as scratch:
            source, program = Path(scratch) / 'alias.c', Path(scratch) / 'alias'
            source.write_text(ALIASED)
            compile_host(program, '-std=gnu17', '-O2', '-Wall', '-Wextra', '-Werror', str(source))
            self.assertEqual(subprocess.run([str(program)]).returncode, 0)

    def checks(self, body, *flags):
        """Build a main of body's statements, after <assert.h> and <limits.h>, with flags, and run it."""
        with tempfile.TemporaryDirectory() as scratch:
            source, program = Path(scratch) / 'checks.c', Path(scratch) / 'checks'
            source.write_text(f'#include <assert.h>\n#include <limits.h>\n\nint main(void)\n{{\n{body}'
                              '    return 0;\n}\n')
            compile_host(program, '-std=gnu17', '-O2', '-Wall', '-Wextra', '-Werror', *flags, str(source))
            ran = subprocess.run([str(program)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertEqual(ran.returncode, 0, ran.stdout)

    def test_takes_fsrra_of_the_square_as_sh4zam_does(self):
        # a divisor whose square is 0 gives an infinity, and one whose square is infinite gives 0
        self.checks('    volatile float tiny = 0x1p-80F;\n'
                    '    volatile float huge = 0x1p80F;\n\n'
                    '    assert(shz_invf_fsrra(tiny) == __builtin_inff());\n'
                    '    assert(shz_invf_fsrra(-huge) == 0.0F);\n'
                    '    assert(shz_divf_fsrra(-1.0F, tiny) == -__builtin_inff());\n'
                    '    assert(shz_divf_fsrra(1.0F, huge) == 0.0F);\n'
                    '    assert(shz_divf_fsrra(1.0F, -4.0F) == 0.25F);\n')

    def test_raises_to_any_whole_power_with_no_signed_overflow(self):
        # -ftrapv traps on a signed overflow, which INT_MIN's magnitude would be
        self.checks('    volatile int least = INT_MIN;\n\n'
                    '    assert(shz_powif(-1.0F, least) == 1.0F);\n'
                    '    assert(shz_powif(2.0F, least) == 0.0F);\n'
                    '    assert(shz_powif(-3.0F, 5) == -243.0F);\n'
                    '    assert(shz_powif(2.0F, -3) == 0.125F);\n'
                    '    assert(shz_powif(0.0F, 0) == 1.0F);\n', '-ftrapv')


class DirectPoints(unittest.TestCase):
    """Exercise the selected direct-point loops and their near-clip callback ABI."""

    def test_clip_masks_strip_windows_and_short_counts(self):
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / 'direct-points'
            for level in ('-Os', '-O2'):
                with self.subTest(level=level):
                    compile_host(output, '-std=gnu17', level, '-ffp-contract=off', '-frounding-math', '-Wall',
                                 '-Wextra', '-Werror', '-Iengine/dc', '-Itests/kernels', 'engine/dc/direct_points.c',
                                 'tests/kernels/console.c', 'tests/kernels/direct_points.c', '-lm')
                    subprocess.run([output], check=True, timeout=10)


if __name__ == '__main__':
    unittest.main()
