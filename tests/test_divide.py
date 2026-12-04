"""make dc's division of 32-bit integers beside SHC's. GCC's code divides by a call of libgcc's __sdivsi3_i4i or
__udivsi3_i4i, which take the dividend in R4 and the divisor in R5 and return the quotient in R0, and each image's link
wraps both, as config/gcc.mk's GCC_WRAPPED names them: a call reaches engine/dc/divide.s's wrapper, which gives 0 for a
divisor of 0 and otherwise jumps to libgcc's routine. SHC's code calls sdk/runtime's __divls or __divlu, which divide
R1 by R0 into R0, and give 0 for a divisor of 0 and set errno.

Steps runs the manual's divisions in tests/sh4.py's reading of DIV0U, DIV0S and DIV1. With an SH-4 toolchain, Divide
links GCC's divisions with the wrappers' archive and libgcc.a under GCC_LTO_LINK, as each image's census links them,
with SHC's routines, as build/shckit translates them and GNU as assembles them for make dc, and runs each in
tests/sh4.py. Each call of GCC's names its wrapper, and only a wrapper names libgcc's routine. libgcc's routines take an
address error for a divisor of 0. For each pair of words, 0 and the ends of the range among them, each wrapper gives
SHC's quotient, 0 for a divisor of 0, and for any other divisor gives libgcc's quotient in 5 instructions more. GCC
takes the call to change R0, R1, T, PR, MACH and MACL alone, so each run keeps R2 to R15, the floats and FPUL, returns
to its caller and stores nothing outside its stack."""

import random
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

import sh4
from support import CC, ROOT, SH_ELF, gcc_flags
from test_zam import STACK, TEXT, Machine, read_linked, signed, toolchain

# the words a pair takes now and then: the ends of the range, the words beside them and beside 0, and small divisors
WORDS = (0, 1, 2, 3, 7, 10, 0x7fffffff, 0x80000000, 0x80000001, 0xfffffffe, 0xffffffff)
# the pairs of words each division runs
PAIRS = 800
# the 128 bytes below the stack, where a run may push what it saves
FRAME = range(STACK - 128, STACK)
# each kind of division: SHC's routine, libgcc's and its wrapper, by the names read_linked gives them, and the
# quotient of C's division of two words, which truncates toward 0
KINDS = {
    'signed': ('_divls', '__sdivsi3_i4i', '__wrap___sdivsi3_i4i',
               lambda a, b: abs(signed(a)) // abs(signed(b)) * (-1 if (signed(a) < 0) != (signed(b) < 0) else 1)),
    'unsigned': ('_divlu', '__udivsi3_i4i', '__wrap___udivsi3_i4i', lambda a, b: a // b),
}
# GCC's divisions, whose calls the link binds to the wrappers, and errno, which SHC's routines set
CALLERS = """int _errno;

int signed_quotient(int a, int b)
{
    return a / b;
}

int signed_remainder(int a, int b)
{
    return a % b;
}

unsigned unsigned_quotient(unsigned a, unsigned b)
{
    return a / b;
}

unsigned unsigned_remainder(unsigned a, unsigned b)
{
    return a % b;
}
"""
# the wrapper each caller's division calls
CALLED = {'signed_quotient': '__wrap___sdivsi3_i4i', 'signed_remainder': '__wrap___sdivsi3_i4i',
          'unsigned_quotient': '__wrap___udivsi3_i4i', 'unsigned_remainder': '__wrap___udivsi3_i4i'}


class Dividing(Machine):
    """test_zam's machine, taught the rest of what libgcc's divisions run: CLRT, SWAP.W, XTRCT, DMULU.L, whose product
    MACH and MACL take, and STS of MACH."""

    def __init__(self, fpu):
        super().__init__(fpu)
        self.mach = 0

    def do_clrt(self):
        self.t = 0

    def do_swap_w(self, source, target):
        value = self.value(source)
        self.arithmetic(target, value >> 16 | value << 16)

    def do_xtrct(self, source, target):
        # the middle 32 bits of Rm and Rn, Rm's above Rn's
        self.arithmetic(target, self.value(source) << 16 | self.r[self.number(target)] >> 16)

    def do_dmulu_l(self, source, target):
        product = self.value(source) * self.r[self.number(target)]
        self.mach, self.macl = product >> 32, product & 0xffffffff

    def do_sts(self, source, target):
        if source == 'mach':
            self.r[self.number(target)] = self.mach
        else:
            super().do_sts(source, target)


def written(lines):
    """lines, each an instruction as sh-elf-objdump spells it, as a Machine's code from TEXT."""
    return {TEXT + 2 * i: (mnemonic, operands.split(',') if operands else [])
            for i, (mnemonic, operands) in enumerate(line.partition(' ')[::2] for line in lines)}


def pairs(seed):
    """PAIRS pairs of words: any words, words of WORDS, a divisor of 1 to 65536 of either sign, and a divisor of 0."""
    rolled = random.Random(seed)
    for case in range(PAIRS):
        a, b = (rolled.choice(WORDS) if case % 2 else rolled.getrandbits(32) for _ in range(2))
        if case % 4 == 1:
            b = rolled.randint(1, 0x10000) * rolled.choice((1, -1)) & 0xffffffff
        if case % 16 == 3:
            b = 0
        yield a, b


class Steps(unittest.TestCase):
    """tests/sh4.py's DIV0U, DIV0S and DIV1, on the manual's divisions of R1 by R0, 32 bits each, into R1: unsigned
    after DIV0U, with R2 the remainder's register, and signed after DIV0S, as SHC's __divls divides, where a negative
    dividend divides as its one's complement, R3 holding its sign, and ADDC takes a negative quotient back to its
    two's complement. Each gives C's quotient."""

    def test_divides_by_div0u_div0s_and_div1(self):
        steps = ['rotcl r1', 'div1 r0,r2'] * 32 + ['rotcl r1']
        codes = {'unsigned': written(['mov #0,r2', 'div0u', *steps, 'rts', 'nop']),
                 'signed': written(['mov #0,r2', 'div0s r2,r1', 'subc r3,r3', 'subc r2,r1', 'div0s r0,r3',
                                    *(line.replace('r2', 'r3') for line in steps), 'addc r2,r1', 'rts', 'nop'])}
        found = []
        for kind, code in codes.items():
            quotient = KINDS[kind][3]
            for a, b in pairs(83):
                if not b or kind == 'signed' and (a, b) == (0x80000000, 0xffffffff):
                    continue
                machine = Dividing(None)
                machine.code = code
                machine.r[0], machine.r[1] = b, a
                machine.run(TEXT)
                if machine.r[1] != quotient(a, b) & 0xffffffff:
                    found.append(f'{a:#x} / {b:#x}, {kind}: {machine.r[1]:#x}')
        self.assertEqual(found[:5], [])


class Divide(unittest.TestCase):
    """CALLERS' divisions, linked as an image's census links them, with libgcc's routines, their wrappers and SHC's
    __divls and __divlu, at TEXT, run in tests/sh4.py."""

    @classmethod
    def setUpClass(cls):
        toolchain()
        work = tempfile.TemporaryDirectory()
        cls.addClassCleanup(work.cleanup)
        work = Path(work.name)
        tools = SH_ELF / 'bin'
        # this checkout's translator, never a build/shckit an older checkout may have left
        shckit = work / 'shckit'
        subprocess.run([*CC, '-std=c11', ROOT / 'tools/shckit/main.c', ROOT / 'tools/shckit/shckit.c', '-o', shckit],
                       check=True)
        objects = []
        for name in ('__divls', '__divlu'):
            translated, obj = work / f'{name}.s', work / f'{name}.o'
            subprocess.run([shckit, 'translate', '-o', translated, ROOT / f'sdk/runtime/{name}.src'], check=True)
            subprocess.run([tools / 'sh-elf-as', *gcc_flags(SH_ELF, 'GASFLAGS'), '-o', obj, translated], check=True)
            objects.append(obj)
        # the wrappers' object and archive, as make dc builds them
        divide, archive = work / 'divide.o', work / 'libdivide.a'
        subprocess.run([tools / 'sh-elf-as', *gcc_flags(SH_ELF, 'GAS_CHECKS'), '--little', '-o', divide,
                        ROOT / 'engine/dc/divide.s'], check=True)
        subprocess.run([tools / 'sh-elf-ar', 'rcsD', archive, divide], check=True)
        source, callers = work / 'callers.c', work / 'callers.o'
        source.write_text(CALLERS)
        subprocess.run([tools / 'sh-elf-gcc', *gcc_flags(SH_ELF), *gcc_flags(SH_ELF, 'GCC_LTO'), '-Os', '-c', '-o',
                        callers, source], cwd=ROOT, check=True)
        libgcc = subprocess.run([tools / 'sh-elf-gcc', '-ml', '-m4-single-only', '-print-libgcc-file-name'],
                                stdout=subprocess.PIPE, text=True, check=True).stdout.strip()
        script = work / 'link.ld'
        script.write_text(f'SECTIONS {{ . = {TEXT:#x}; .text : {{ *(.text*) *(P) }} .rodata : {{ *(.rodata*) }} '
                          '.data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } }')
        elf = work / 'divide.elf'
        subprocess.run([tools / 'sh-elf-gcc', *gcc_flags(SH_ELF, 'GCC_LTO_LINK'), '-nostdlib', f'-Wl,-T,{script}',
                        '-Wl,-e,_signed_quotient', '-Wl,--no-warn-rwx-segments',
                        *(f'-Wl,-u,_{name}' for name in CALLED), '-o', elf, callers, *objects, archive, libgcc],
                       cwd=ROOT, check=True)
        cls.code, cls.image, cls.names = read_linked(elf, {})

    def own_code(self, name):
        """The addresses of name's own code: from its name to the next name, or to the code's end."""
        start = self.names[name]
        return range(start, min((address for address in self.names.values() if start < address <= max(self.code)),
                                default=max(self.code) + 2))

    def word(self, address):
        return int.from_bytes(bytes(self.image.get(address + i, 0) for i in range(4)), 'little')

    def pooled(self, addresses):
        """The word each MOV.L from a pool at addresses loads, which objdump gives as the pool's address."""
        return [self.word(int(operands[0], 16))
                for mnemonic, operands in (self.code[at] for at in addresses if at in self.code)
                if mnemonic == 'mov.l' and re.fullmatch(r'[0-9a-f]+', operands[0])]

    def machine(self):
        machine = Dividing(None)
        machine.code, machine.memory = self.code, dict(self.image)
        machine.r = [0xdead0000 + n for n in range(15)] + [STACK]
        machine.banks = [[0x7fc10000 + 16 * bank + n for n in range(16)] for bank in range(2)]
        machine.fpul = 0x7fc20000
        return machine

    def test_each_call_of_a_division_names_its_wrapper_and_only_a_wrapper_names_libgcc_s_routine(self):
        for caller, wrapper in CALLED.items():
            with self.subTest(caller=caller):
                self.assertIn(self.names[wrapper], self.pooled(self.own_code(caller)))
        # each word of the image that holds a routine's address lies in that routine's wrapper, its pool's
        for _, routine, wrapper, _ in KINDS.values():
            held = [at for at in range(TEXT, max(self.image) - 2, 4) if self.word(at) == self.names[routine]]
            self.assertEqual(len(held), 1, routine)
            self.assertIn(held[0], self.own_code(wrapper))

    def test_libgcc_s_routines_take_an_address_error_for_a_divisor_of_0(self):
        # each reads its table's byte for the divisor, -6 for 0, and loads a word 6 bytes below a table on 4, in the
        # member that holds both routines
        member = range(self.names['__udivsi3_i4i'], self.own_code('__sdivsi3_i4i').stop)
        for kind, (_, routine, _, _) in KINDS.items():
            for dividend in (0, 1, 0x7fffffff, 0x80000000, 0xffffffff):
                with self.subTest(kind=kind, dividend=f'{dividend:#x}'):
                    with self.assertRaisesRegex(sh4.Unmodeled, r'^a load off 4, at 0x([0-9a-f]+)$') as caught:
                        self.machine().run(self.names[routine], (dividend, 0))
                    address = int(str(caught.exception).rpartition('0x')[2], 16)
                    self.assertEqual(address % 4, 2)
                    self.assertIn(address, member)

    def quotients(self, kind, seed):
        shc, routine, wrapper, _ = KINDS[kind]
        found = []
        for a, b in pairs(seed):
            said = f'{wrapper}({a:#x}, {b:#x})'
            run = self.machine()
            run.r[0], run.r[1] = b, a
            run.run(self.names[shc])
            port = self.machine()
            kept = (port.r[2:], [bank[:] for bank in port.banks], port.fpul)
            try:
                quotient = port.run(self.names[wrapper], (a, b))
            except sh4.Unmodeled as error:
                found.append(f'{said}: {error}')
                continue
            if quotient != run.r[0]:
                found.append(f'{said}: SHC gives {run.r[0]:#x}, the wrapper {quotient:#x}')
            if b:
                libgcc = self.machine()
                if libgcc.run(self.names[routine], (a, b)) != quotient or port.counted != libgcc.counted + 5:
                    found.append(f"{said}: {quotient:#x} in {port.counted} instructions, where libgcc's routine "
                                 f'gives {libgcc.r[0]:#x} in {libgcc.counted}')
            elif (quotient, port.counted) != (0, 4):
                found.append(f'{said}: {quotient:#x} in {port.counted} instructions for a divisor of 0')
            kept[0][2:4] = [a, b]
            if (port.r[2:], port.banks, port.fpul) != kept:
                found.append(f'{said}: changes a register of R2 to R15, a float or FPUL')
            stray = sorted(at for at in port.written if at not in FRAME)
            if stray:
                found.append(f'{said}: stores at {[hex(at) for at in stray[:4]]}, outside its stack')
        return found

    def test_signed_division_gives_shc_s_quotient_and_0_for_a_divisor_of_0(self):
        self.assertEqual(self.quotients('signed', 84)[:5], [])

    def test_unsigned_division_gives_shc_s_quotient_and_0_for_a_divisor_of_0(self):
        self.assertEqual(self.quotients('unsigned', 85)[:5], [])
