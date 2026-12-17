"""AICAflow's decoding of ADX in SH-4 assembly beside the C it stands in for. In dc.mk's AICAFLOW builds,
sdk/sofdec/adx_dcd3.c's port decodes in AICAflow's driver/sh4/src/adx_sh4.s with even input and outputs where the assembly
needs them, a cache line for ADX_DecodeSteFloat's two and a longword for ADX_DecodeMonoFloat's one, and in its C
otherwise. The assembly's sums are a fmul and two fmacs in a fixed order, and the port relies on GCC giving the C's
sum the same three steps in that order, which no flag fixes.

With an SH-4 toolchain and AICAFLOW naming an AICAflow checkout, Decode compiles adx_dcd3.c, as an AICAFLOW build
does, and adx_qtbl.c at each level under make dc's flags, links them with the assembly, as aicaflow.mk has GNU as
assemble it, and runs both decoders in tests/sh4.py. Each case runs with aligned buffers, with outputs 2 bytes on, and with input 1 byte
on. Only the aligned call reaches assembly. All three must give the same block count, PCM and predictor state,
including saturation and end markers. Each routine, called alone as GCC's code calls it, keeps
R8 to R15, FR12 to FR15, XMTRX and FPSCR, reads no float it didn't set, writes each byte of the cache lines MOVCA.L
claims, and stores nothing outside its outputs, its sums and its stack."""

import os
import random
import subprocess
import tempfile
import unittest
from pathlib import Path

from support import ROOT, SH_ELF, gcc_flags
from test_divide import Dividing
from test_zam import LEVELS, STACK, TEXT, bits, ffloat, read_linked, toolchain

# where a run's input, its left or only output, its predictor states and the assembly's sums lie. the right output
# lies 0x2020 samples after the left, as in ADXT's ring
IBUF, OBUF, DLY, SUMS = 0x10000, 0x20000, 0x30000, 0x31000
RIGHT = 0x2020 * 2
# a block's bytes and samples, and the header bit that ends the data
BLOCK, SAMPLES, END = 18, 32, 0x8000
# the 128 bytes below the stack, where a routine may push what it saves
FRAME = range(STACK - 128, STACK)
# ADX's coefficients for 500 Hz at 44100 Hz, others a file may hold, and none
COEFFICIENTS = ((7334, -3283), (7999, -3904), (6000, -2500), (0, 0))
# the cases each decoder runs at each level
CASES = 24
# the assembly's routine each decoder reaches
ROUTINES = {'ADX_DecodeSteFloat': 'afx_adx_sh4_stereo', 'ADX_DecodeMonoFloat': 'afx_adx_sh4_mono'}
# the assembly, in an AICAflow checkout, and the definition dc.mk's AICAFLOW builds give every object
ASSEMBLY, AICAFLOW_BUILD = 'driver/sh4/src/adx_sh4.s', '-DAICAFLOW_SOUND'


class Decoding(Dividing):
    """test_divide's machine, which knows SWAP.W and XTRCT, but that it keeps each address of entries it runs, and
    in claimed each byte of a cache line MOVCA.L claimed that no store has written since: a byte the cache never
    read from memory, which holds what the line held before."""

    def __init__(self, fpu):
        super().__init__(fpu)
        self.entries = frozenset()
        self.entered = set()
        self.claimed = set()

    def execute(self, pc):
        if pc in self.entries:
            self.entered.add(pc)
        return super().execute(pc)

    def do_movca_l(self, source, target):
        line = self.r[self.number(target)] & ~31
        self.claimed.update(range(line, line + 32))
        super().do_movca_l(source, target)

    def store(self, address, word):
        super().store(address, word)
        self.claimed.difference_update(range(address, address + 4))

    def store_sized(self, address, word, size):
        super().store_sized(address, word, size)
        self.claimed.difference_update(range(address, address + size))


def blocks(rolled, count):
    """count blocks: small scales, or any scale, at which the sums saturate, with the header's two spare bits set now
    and then. One case in three ends the data at one of its blocks. Returns the bytes and that block's index, or
    count."""
    limit = rolled.choice((0x200, 0x2000))
    ended = rolled.randrange(count) if count and rolled.randrange(3) == 0 else count
    data = bytearray()
    for index in range(count):
        header = rolled.randrange(limit) | rolled.choice((0, 0, 0x2000, 0x6000)) | (END if index == ended else 0)
        data += header.to_bytes(2, 'big') + rolled.randbytes(BLOCK - 2)
    return bytes(data), ended


class Decode(unittest.TestCase):
    """adx_dcd3.c's port at each level, linked with adx_qtbl.c and AICAflow's assembly at TEXT, run in
    tests/sh4.py."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        checkout = os.environ.get('AICAFLOW')
        if not checkout or not (Path(checkout).resolve() / ASSEMBLY).is_file():
            raise unittest.SkipTest(f'no AICAflow checkout that holds {ASSEMBLY} at AICAFLOW')
        work = tempfile.TemporaryDirectory()
        cls.addClassCleanup(work.cleanup)
        work = Path(work.name)
        tools = SH_ELF / 'bin'
        # the assembly's object, as engine/dc/aicaflow/aicaflow.mk builds it
        assembly = work / 'adx_sh4.o'
        subprocess.run([tools / 'sh-elf-as', *gcc_flags(SH_ELF, 'GAS_CHECKS'), '--little', '-o', assembly,
                        Path(checkout).resolve() / ASSEMBLY], check=True)
        libgcc = subprocess.run([tools / 'sh-elf-gcc', '-ml', '-m4-single-only', '-print-libgcc-file-name'],
                                stdout=subprocess.PIPE, text=True, check=True).stdout.strip()
        script = work / 'link.ld'
        script.write_text(f'SECTIONS {{ . = {TEXT:#x}; .text : {{ *(.text*) *(P) }} .rodata : {{ *(.rodata*) }} '
                          '.data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } }')
        cls.linked = {}
        for level in LEVELS:
            objects = []
            for name in ('adx_dcd3', 'adx_qtbl'):
                objects.append(work / f'{name}{level}.o')
                built = subprocess.run([tools / 'sh-elf-gcc', *gcc_flags(SH_ELF), AICAFLOW_BUILD, level,
                                        '-Isdk/include', '-I.', '-c', '-o', objects[-1], f'sdk/sofdec/{name}.c'],
                                       cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                if built.returncode or built.stdout:
                    raise AssertionError(f'sdk/sofdec/{name}.c at {level}:\n{built.stdout}')
            elf = work / f'adx{level}.elf'
            subprocess.run([tools / 'sh-elf-gcc', '-ml', '-m4-single-only', '-nostdlib', f'-Wl,-T,{script}',
                            '-Wl,-e,_ADX_DecodeSteFloat', '-Wl,--no-warn-rwx-segments', '-o', elf, *objects,
                            assembly, libgcc], check=True)
            cls.linked[level] = read_linked(elf, {})

    def machine(self, level):
        code, image, names = self.linked[level]
        machine = Decoding(None)
        machine.code, machine.memory = code, dict(image)
        machine.entries = frozenset(names[routine] for routine in ROUTINES.values())
        machine.r[15] = STACK
        return machine

    def decoded(self, level, decoder, data, count, out, states, k0, k1, source=IBUF):
        """One call of decoder on count blocks of data, its left or only output at out: the count it returns, each
        output's bytes, each predictor state after it, the routines of the assembly it reached, by address, and
        the machine."""
        machine = self.machine(level)
        machine.memory.update(enumerate(data, source))
        for i, state in enumerate(states):
            for j, sample in enumerate(state):
                machine.store_sized(DLY + 4 * i + 2 * j, sample, 2)
        outs = (out, out + RIGHT)[:len(states)]
        # ADX_DecodeSteFloat takes ibuf, nblk, obufl and dlyl in registers, and obufr, dlyr, k0 and k1 on the stack.
        # ADX_DecodeMonoFloat's stack holds k0 and k1 alone
        stacked = (outs[1], DLY + 4, k0, k1) if len(states) == 2 else (k0, k1)
        for i, word in enumerate(stacked):
            machine.store(STACK + 4 * i, word)
        machine.written.clear()
        returned = machine.run(self.linked[level][2][decoder], (source, count, out, DLY))
        size = count // len(states) * SAMPLES * 2
        return (returned, [bytes(machine.memory.get(at + i, 0) for i in range(size)) for at in outs],
                [machine.load_sized(DLY + 2 * i, 2) for i in range(2 * len(states))], machine.entered, machine)

    def compare(self, decoder, channels, seed):
        rolled = random.Random(seed)
        found = []
        for level in LEVELS:
            names = self.linked[level][2]
            for case in range(CASES):
                count = rolled.choice((1, 2, 3, 4, 5, 8)) if case else 0
                data, ended = blocks(rolled, count)
                states = [[rolled.randrange(0x10000) for _ in range(2)] for _ in range(channels)]
                k0, k1 = rolled.choice(COEFFICIENTS)
                said = f'{decoder} at {level}, case {case} of seed {seed}'
                # the stereo decoder takes whole pairs alone, and counts no block that lacks its pair
                whole = count - count % channels
                expected = ended if ended < whole else whole
                # the stereo port has the mono routine decode a left block whose right block ends the data
                reached = {names[ROUTINES[decoder]]}
                if channels == 2 and ended < whole and ended % 2:
                    reached.add(names['afx_adx_sh4_mono'])
                fast = self.decoded(level, decoder, data, count, OBUF, states, k0, k1)
                plain = self.decoded(level, decoder, data, count, OBUF + 2, states, k0, k1)
                odd = self.decoded(level, decoder, data, count, OBUF, states, k0, k1, IBUF + 1)
                if odd[3] or odd[:3] != plain[:3]:
                    found.append(f'{said}: odd input missed the bytewise path or gave different samples')
                if fast[3] != reached:
                    found.append(f"{said}: outputs on the assembly's boundary reach {sorted(map(hex, fast[3]))}")
                if plain[3]:
                    found.append(f'{said}: outputs off the boundary reach the assembly')
                if (fast[0], plain[0]) != (expected, expected):
                    found.append(f'{said}: the assembly returns {fast[0]} and the C {plain[0]}, for {expected}')
                if fast[1] != plain[1]:
                    at = next(i for i, (a, b) in enumerate(zip(b''.join(fast[1]), b''.join(plain[1]))) if a != b)
                    found.append(f"{said}: the outputs' bytes differ from byte {at}")
                if fast[2] != plain[2]:
                    found.append(f'{said}: the assembly leaves the states {fast[2]} and the C {plain[2]}')
                # each sample ahead of the block that ends the data is one the assembly stored
                decoded = [min(expected + channels - 1 - i, whole) // channels * SAMPLES * 2 for i in range(channels)]
                if any(at + i not in fast[4].written
                       for at, size in zip((OBUF, OBUF + RIGHT), decoded) for i in range(size)):
                    found.append(f'{said}: the assembly leaves a sample of a decoded block unwritten')
                if fast[4].claimed:
                    found.append(f'{said}: the assembly leaves bytes of a cache line it claimed unwritten, from '
                                 f'{min(fast[4].claimed):#x}')
        self.assertEqual(found[:5], [])

    def test_the_stereo_assembly_gives_the_c_s_samples_and_states(self):
        self.compare('ADX_DecodeSteFloat', 2, 91)

    def test_the_mono_assembly_gives_the_c_s_samples_and_states(self):
        self.compare('ADX_DecodeMonoFloat', 1, 92)

    def alone(self, routine, channels, count, seed):
        """Call routine alone on count blocks to a channel. Returns what the call breaks."""
        rolled = random.Random(seed)
        level = LEVELS[0]
        names = self.linked[level][2]
        machine = self.machine(level)
        data = b''.join(rolled.randrange(0x2000).to_bytes(2, 'big') + rolled.randbytes(BLOCK - 2)
                        for _ in range(count * channels))
        machine.memory.update(enumerate(data, IBUF))
        k0, k1 = COEFFICIENTS[0]
        sums = [ffloat(rolled.randrange(-0x8000, 0x8000) << 16 & 0xffffffff) for _ in range(2 * channels)]
        for i, word in enumerate([*sums, bits(k0 / 4096), bits(k1 / 4096)]):
            machine.store(SUMS + 4 * i, word)
        # words no arithmetic takes: a float the routine reads before it sets one stops the run
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        kept = (machine.r[8:], machine.banks[0][12:], machine.banks[1][:], machine.fpscr)
        if channels == 2:
            # in, npairs, outl and outr, and st on the stack
            arguments, stacked = (IBUF, count, OBUF, OBUF + RIGHT), SUMS
        else:
            # in, nblk, out and st, and stride on the stack
            arguments, stacked = (IBUF, count, OBUF, SUMS), BLOCK
        machine.store(STACK, stacked)
        machine.written.clear()
        machine.run(names[routine], arguments)
        found = []
        if (machine.r[8:], machine.banks[0][12:], machine.banks[1], machine.fpscr) != kept:
            found.append('changes a register of R8 to R15, FR12 to FR15 or XMTRX, or FPSCR')
        size = count * SAMPLES * 2
        outputs = [range(at, at + size) for at in (OBUF, OBUF + RIGHT)[:channels]]
        allowed = (*outputs, range(SUMS, SUMS + 8 * channels), FRAME)
        stray = sorted(at for at in machine.written if not any(at in span for span in allowed))
        if stray:
            found.append(f'stores at {[hex(at) for at in stray[:4]]}, outside its outputs, its sums and its stack')
        if machine.claimed:
            found.append(f'leaves bytes of a cache line it claimed unwritten, from {min(machine.claimed):#x}')
        if any(at not in machine.written for span in outputs for at in span):
            found.append('leaves a sample unwritten')
        return found

    def test_each_routine_alone_keeps_the_registers_gcc_s_code_keeps_and_stores_in_its_own_memory(self):
        for routine, channels in (('afx_adx_sh4_stereo', 2), ('afx_adx_sh4_mono', 1)):
            for count in (0, 1, 3):
                with self.subTest(routine=routine, count=count):
                    self.assertEqual(self.alone(routine, channels, count, 93 + count), [])
