"""A reading of the SH-4's instruction set, enough to run engine/dc's kernels as sh-elf-objdump prints GCC's objects
of them. It is no console: it runs what the manual says each instruction does, as this file reads the manual, and a
console that does otherwise goes unseen.

It knows the moves, loads and stores of MOV, MOV.L, MOVCA.L, FMOV and FMOV.S, with FPSCR.SZ deciding whether FMOV
moves one float or a pair, which lies on 8 bytes in memory, and MOV.W's loads; MOVA, ADD, NEG, AND, OR, XOR, SHLD,
EXTU.B, MOVT, MULU.W and MUL.L, which write MACL; CMP/EQ, CMP/HI, TST and DT; the steps of a division, DIV0U, DIV0S and
DIV1, through SR's Q, M and T, and ROTCL and ROTCR, which shift a quotient's bits through T; BT, BF, BT/S, BF/S, BRA,
JSR and RTS, the last five with their delay slots; LDS and STS of FPUL and FPSCR, STS of MACL, and STS.L and LDS.L of
PR; FLDS and FSTS; FLDI0, FLDI1, FNEG, FMUL, FADD, FSUB, FDIV and FMAC; FSCA, FSRRA, FIPR and FTRV; FRCHG and FSCHG;
and NOP. That runs libgcc's __unordsf2, which GCC's code calls for __builtin_isunordered. Any other instruction stops
a run, and names itself. A load or a store addresses memory at @Rn, @-Rn, @Rn+, @(disp,Rn) or
@(R0,Rn), or at the address objdump gives a load from a pool. Any other memory operand stops a run, and so does an
operand that names no register where an instruction takes one. A call by JSR runs the function that starts at its
target, of those a run is given, and RTS returns to PR. JSR sets PR before its slot runs, and RTS reads PR before its
slot runs. A branch, a jump, a call, a return or TRAPA in a slot stops a run, taken or not, as the SH-4 takes its slot
illegal instruction exception there.

This model fixes FPSCR.RM = 1 and DN = 1. FMUL, FADD, FSUB, FDIV and FMAC round toward zero and flush denormals. They
work in exact fractions and stop a run at an infinite or NaN operand, whose rules they don't model. Nor do they keep a
flag or a cause: on the SH-4 each rewrites FPSCR's cause field, and sets I, the inexact cause and flag, where its result
is inexact. So STS of FPSCR reads RM and DN as this model fixes them, PR clear, SZ and FR, and the flag and cause fields
as the last LDS left them. __unordsf2's result reads none of those fields. LDS to FPSCR sets SZ, FR and the flag and
cause fields, and stops a run at a word that sets another RM, clears DN, sets PR or enables an exception, under which
the model computes nothing. A caller gives FSCA, FSRRA, FIPR and FTRV: tests/kernels/console.c's, which sh4_fpu_approx.h
models as the silicon computes them. MOVCA.L fills the line it claims with H'A5 bytes, as a cache line it claimed would
hold what the cache held. FPSCR.PR stays clear: no instruction this file knows sets it."""

import re
import subprocess
from fractions import Fraction

# the bits of a single float's sign and of its exponent and fraction
SIGN = 0x80000000
MAGNITUDE = 0x7fffffff
# the largest finite float, which an overflow rounds toward zero to
LARGEST = 0x7f7fffff
# the byte a claimed cache line holds where nothing stored it
CLAIMED = 0xa5
# PR's value while a run's first function runs, which its RTS returns to
RETURNED = 0xfffffffe
# an instruction's line in sh-elf-objdump's output: its address, its two bytes, its mnemonic and its operands
LINE = re.compile(r'\s*([0-9a-f]+):\t([0-9a-f]{2}) ([0-9a-f]{2})\s*\t(\S+)\s*(.*)')
FUNCTION = re.compile(r'[0-9a-f]+ <_(\w+)>:')
# a comma between operands, not one inside @(disp,Rn)
OPERANDS = re.compile(r',(?![^(]*\))')
# an operand that names a register, R4, FR4, DR4, XD4 or FV4, or as @R4 the address a jump, a call, a prefetch or
# MOVCA.L takes
REGISTER = re.compile(r'@?(?:r|fr|dr|xd|fv)(\d+)')
# an operand that names a float or a pair: FR4, DR4 or XD4
FLOATS = re.compile(r'(fr|dr|xd)(\d+)')
# the memory operands a load or a store takes: the address objdump gives a load from a pool, @Rn, @-Rn or @Rn+,
# @(disp,Rn) and @(R0,Rn)
POOL = re.compile(r'[0-9a-f]+')
MOVED = re.compile(r'@(-)?r(\d+)|@r(\d+)(\+)?')
DISPLACED = re.compile(r'@\((\d+),r(\d+)\)')
INDEXED = re.compile(r'@\(r0,r(\d+)\)')
# FPSCR's fields: the rounding mode, the exception flags, enables and cause, DN, PR, SZ and FR
FPSCR_RM = 0x00000003
FPSCR_FLAGS = 0x0000007c
FPSCR_ENABLES = 0x00000f80
FPSCR_CAUSE = 0x0003f000
FPSCR_DN = 0x00040000
FPSCR_PR = 0x00080000
FPSCR_SZ = 0x00100000
FPSCR_FR = 0x00200000
# the rounding mode this model fixes: toward zero
TOWARD_ZERO = 1
# the instructions the SH-4 refuses in a delay slot, as objdump spells them: each branch, jump, call and return,
# TRAPA, MOVA and PC-relative MOV.W / MOV.L
SLOT_ILLEGAL = frozenset(('bt', 'bf', 'bt.s', 'bf.s', 'bt/s', 'bf/s', 'bra', 'braf', 'bsr', 'bsrf', 'jmp', 'jsr', 'rts',
                          'rte', 'trapa', 'mova'))


class Unmodeled(Exception):
    """An instruction or an operand this reading doesn't cover."""


class SlotIllegal(Exception):
    """An instruction the SH-4 refuses in a delay slot, where it takes a slot illegal instruction exception."""


def slotted(address, mnemonic, operands=()):
    """Raise SlotIllegal where the instruction at address is one the SH-4 refuses in a delay slot."""
    if mnemonic in SLOT_ILLEGAL or (
            mnemonic in ('mov.w', 'mov.l') and operands and re.fullmatch(r'[0-9a-f]+', operands[0])):
        raise SlotIllegal(f'{address:#x}: {mnemonic} in a delay slot')


def functions(objdump, path):
    """Each function of the object at path, by its C name, as its instructions: (address, mnemonic, operands). In an
    object that isn't linked, each function's addresses count from its section's start, as -ffunction-sections gives
    each its own, so two functions can share an address: a run of more than one takes them from a linked object."""
    text = subprocess.run([str(objdump), '-d', str(path)], stdout=subprocess.PIPE, check=True, text=True).stdout
    found, name = {}, None
    for line in text.splitlines():
        head = FUNCTION.match(line)
        if head:
            name = head[1]
            found[name] = []
            continue
        row = LINE.match(line)
        if row and name:
            # a load from the pool shows the word it loads after a !, and each address the symbol it lies in
            operands = re.sub(r'\s*<[^>]*>', '', re.sub(r'\s*!.*', '', row[5])).strip()
            found[name].append((int(row[1], 16), row[4], [part.strip() for part in OPERANDS.split(operands)]
                                if operands else []))
    return found


def image(objdump, path):
    """The bytes of the code of the object at path, its pools' words among them, by address: what a load from a
    pool reads. Two sections at one address, as an object that isn't linked holds them, raise ValueError."""
    text = subprocess.run([str(objdump), '-d', '-z', str(path)], stdout=subprocess.PIPE, check=True, text=True).stdout
    found = {}
    for row in map(LINE.match, text.splitlines()):
        if row:
            address = int(row[1], 16)
            if address in found:
                raise ValueError(f'{path}: two sections at {address:#x}: an image takes a linked object')
            found[address], found[address + 1] = int(row[2], 16), int(row[3], 16)
    return found


def exact(bits):
    """The value of a float's bits, a denormal as 0."""
    exponent = bits >> 23 & 0xff
    if exponent == 0xff:
        raise Unmodeled(f'an infinite or NaN operand, {bits:#010x}')
    if exponent == 0:
        return Fraction(0)
    value = Fraction((bits & 0x7fffff) | 0x800000) * Fraction(2) ** (exponent - 150)
    return -value if bits & SIGN else value


def toward_zero(value, zero):
    """The float nearest value toward zero, as bits: zero, a 0 of either sign, where value is 0, and the 0 of
    value's sign where it lies below the least normal."""
    if value == 0:
        return zero
    sign = SIGN if value < 0 else 0
    value = abs(value)
    exponent = value.numerator.bit_length() - value.denominator.bit_length()
    while Fraction(2) ** exponent > value:
        exponent -= 1
    while Fraction(2) ** (exponent + 1) <= value:
        exponent += 1
    if exponent < -126:
        return sign
    if exponent > 127:
        return sign | LARGEST
    return sign | (exponent + 127) << 23 | int(value / Fraction(2) ** (exponent - 23)) & 0x7fffff


def fmul(a, b):
    return toward_zero(exact(a) * exact(b), (a ^ b) & SIGN)


def fadd(a, b):
    # an exact zero sum is +0, but -0 for two zeros of sign -
    return toward_zero(exact(a) + exact(b), a & b & SIGN)


def fmac(f0, fm, fn):
    """FR0 * FRm + FRn, rounded once."""
    return toward_zero(exact(f0) * exact(fm) + exact(fn), (f0 ^ fm) & fn & SIGN)


class Machine:
    """One SH-4 core's registers and memory. banks[0] and banks[1] are the FPU's two banks of sixteen floats, as
    bits: FPSCR.FR, fr, names banks[fr] FR0 to FR15, and the other bank XF0 to XF15, which is XMTRX. memory maps
    each byte's address to the byte, and written records each address a store wrote. fpu gives FSCA, FSRRA, FIPR
    and FTRV, as fsca(angle) -> (sine, cosine), fsrra(x) -> bits, fipr(m, n) -> bits and ftrv(xmtrx, v) -> v, all
    bits."""

    def __init__(self, fpu):
        self.fpu = fpu
        self.r = [0] * 16
        self.banks = [[0] * 16, [0] * 16]
        self.fr = 0
        self.sz = 0
        self.fpul = 0
        # FPSCR's flag and cause fields, as the last LDS to FPSCR left them
        self.exceptions = 0
        self.macl = 0
        self.pr = RETURNED
        self.t = 0
        # SR's Q and M, which the steps of a division keep
        self.q = 0
        self.m = 0
        self.memory = {}
        self.written = set()
        self.counted = 0

    @property
    def front(self):
        return self.banks[self.fr]

    @property
    def xmtrx(self):
        return self.banks[1 - self.fr]

    @property
    def fpscr(self):
        """FPSCR, as STS reads it."""
        return TOWARD_ZERO | self.exceptions | FPSCR_DN | self.sz * FPSCR_SZ | self.fr * FPSCR_FR

    @fpscr.setter
    def fpscr(self, word):
        if word & FPSCR_RM != TOWARD_ZERO or not word & FPSCR_DN or word & (FPSCR_PR | FPSCR_ENABLES) or word >> 22:
            raise Unmodeled(f'FPSCR {word:#010x}, which this model fixes otherwise')
        self.exceptions = word & (FPSCR_FLAGS | FPSCR_CAUSE)
        self.sz, self.fr = int(bool(word & FPSCR_SZ)), int(bool(word & FPSCR_FR))

    def load(self, address):
        if address % 4:
            raise Unmodeled(f'a load off 4, at {address:#x}')
        return int.from_bytes(bytes(self.memory.get(address + i, 0) for i in range(4)), 'little')

    def store(self, address, word):
        if address % 4:
            raise Unmodeled(f'a store off 4, at {address:#x}')
        for i, byte in enumerate((word & 0xffffffff).to_bytes(4, 'little')):
            self.memory[address + i] = byte
            self.written.add(address + i)

    def call(self, code, arguments=(), stacked=(), linked=()):
        """Run code, a function as functions() gives it, from its first instruction to the RTS that returns from it,
        and that RTS's slot. R4 to R7 take arguments, and the stack at R15 takes stacked, as GCC's calls pass them.
        linked holds each other function a JSR may reach, as functions() gives it, at its own addresses: two
        functions at one address raise ValueError before the run. Returns R0."""
        for i, argument in enumerate(arguments):
            self.r[4 + i] = argument & 0xffffffff
        for i, argument in enumerate(stacked):
            self.store(self.r[15] + 4 * i, argument)
        self.pr = RETURNED
        # each instruction of each function the run may reach, by its address: its function and its place there
        at = {}
        for function in (code, *linked):
            for i, (address, _, _) in enumerate(function):
                if at.setdefault(address, (function, i))[0] is not function:
                    raise ValueError(f'two functions at {address:#x}: a run of more than one takes them linked')
        pc = 0
        while True:
            taken = self.step(code[pc])
            if taken is None:
                pc += 1
            elif taken[0] == 'now':
                code, pc = at[taken[1]]
            else:
                # JSR sets PR to its own address plus 4 before its slot runs, and RTS goes to PR as it found it,
                # whatever its slot loads
                if taken[0] == 'call':
                    self.pr = (code[pc][0] + 4) & 0xffffffff
                slotted(*code[pc + 1])
                self.step(code[pc + 1])
                if taken[0] == 'past':
                    pc += 2
                    continue
                if taken[0] == 'return' and taken[1] == RETURNED:
                    return self.r[0]
                if taken[1] not in at:
                    raise Unmodeled(f'a jump to {taken[1]:#x}, where no function it was given starts')
                code, pc = at[taken[1]]

    def step(self, instruction):
        """Run one instruction. Returns None to go on, ('now', target) for a branch with no slot, and ('slot',
        target), ('call', target), ('return', target) or ('past',) for one whose slot runs first."""
        address, mnemonic, operands = instruction
        self.counted += 1
        run = getattr(self, 'do_' + re.sub(r'\W', '_', mnemonic), None)
        if run is None:
            raise Unmodeled(f'{address:#x}: {mnemonic} {",".join(operands)}')
        return run(*operands)

    @staticmethod
    def number(register):
        """The number of the register an operand names: 4 for R4, FR4, DR4, XD4, FV4 or @R4. Any other operand
        stops a run: address() gives a memory operand's address."""
        named = REGISTER.fullmatch(register)
        if not named:
            raise Unmodeled(f'an operand that names no register: {register}')
        return int(named[1])

    def address(self, operand, size):
        """The address a memory operand names, after the change @-Rn or @Rn+ makes to Rn by size bytes: @Rn, @-Rn,
        @Rn+, @(disp,Rn), @(R0,Rn), or a bare address, objdump's spelling of a load from a pool. Any other operand
        stops a run."""
        if POOL.fullmatch(operand):
            return int(operand, 16)
        moved = MOVED.fullmatch(operand)
        if moved:
            n = int(moved[2] or moved[3])
            if moved[1]:
                self.r[n] = (self.r[n] - size) & 0xffffffff
            found = self.r[n]
            if moved[4]:
                self.r[n] = (self.r[n] + size) & 0xffffffff
            return found
        indexed = INDEXED.fullmatch(operand)
        if indexed:
            return (self.r[0] + self.r[int(indexed[1])]) & 0xffffffff
        displaced = DISPLACED.fullmatch(operand)
        if displaced:
            return (int(displaced[1]) + self.r[int(displaced[2])]) & 0xffffffff
        raise Unmodeled(f'a memory operand: {operand}')

    # integer moves and arithmetic
    def do_mov(self, source, target):
        self.r[self.number(target)] = (int(source[1:]) if source.startswith('#') else
                                       self.r[self.number(source)]) & 0xffffffff

    def do_mova(self, address, target):
        # objdump has resolved the aligned PC-relative address.
        if target != 'r0' or not re.fullmatch(r'[0-9a-f]+', address):
            raise Unmodeled(f'mova {address},{target}')
        self.r[0] = int(address, 16)

    def do_mov_l(self, source, target):
        # a store takes Rm as it was before @-Rn moves Rn, which the manual's MOV.L Rm,@-Rn stores where m is n
        if target.startswith('@'):
            word = self.r[self.number(source)]
            self.store(self.address(target, 4), word)
        else:
            self.r[self.number(target)] = self.load(self.address(source, 4))

    def do_pref(self, target):
        # A RAM prefetch only affects the cache. P4 includes the store queues.
        if self.r[self.number(target)] >= 0xe0000000:
            raise Unmodeled(f'pref {target} in P4')

    def do_movca_l(self, source, target):
        address = self.r[self.number(target)]
        for i in range(32):
            self.memory[(address & ~31) + i] = CLAIMED
            self.written.add((address & ~31) + i)
        self.store(address, self.r[self.number(source)])

    def do_add(self, source, target):
        value = int(source[1:]) if source.startswith('#') else self.r[self.number(source)]
        self.r[self.number(target)] = (self.r[self.number(target)] + value) & 0xffffffff

    def do_neg(self, source, target):
        self.r[self.number(target)] = -self.r[self.number(source)] & 0xffffffff

    def value(self, operand):
        """An operand's value: #imm, or a register's."""
        return int(operand[1:], 0) & 0xffffffff if operand.startswith('#') else self.r[self.number(operand)]

    def do_and(self, source, target):
        self.r[self.number(target)] &= self.value(source)

    def do_or(self, source, target):
        self.r[self.number(target)] |= self.value(source)

    def do_xor(self, source, target):
        self.r[self.number(target)] ^= self.value(source)

    def do_shld(self, source, target):
        # a count's sign picks the way: a negative count shifts right, zeros in, by its magnitude's low 5 bits, and
        # -32 shifts by 32
        count, n = self.r[self.number(source)], self.number(target)
        if count & SIGN:
            self.r[n] >>= 1 + (~count & 31)
        else:
            self.r[n] = self.r[n] << (count & 31) & 0xffffffff

    def do_extu_b(self, source, target):
        self.r[self.number(target)] = self.r[self.number(source)] & 0xff

    def do_movt(self, target):
        self.r[self.number(target)] = self.t

    def do_mul_l(self, source, target):
        self.macl = self.r[self.number(source)] * self.r[self.number(target)] & 0xffffffff

    def do_mulu_w(self, source, target):
        self.macl = (self.r[self.number(source)] & 0xffff) * (self.r[self.number(target)] & 0xffff)

    def do_mov_w(self, source, target):
        # a load, sign-extended: from a pool, whose address objdump gives in place of @(disp,PC), or as MOV.L addresses
        if target.startswith('@'):
            raise Unmodeled(f'mov.w {source},{target}: a store')
        address = self.address(source, 2)
        if address % 2:
            raise Unmodeled(f'a load off 2, at {address:#x}')
        half = self.memory.get(address, 0) | self.memory.get(address + 1, 0) << 8
        self.r[self.number(target)] = (half ^ 0x8000) - 0x8000 & 0xffffffff

    def do_cmp_eq(self, first, second):
        self.t = int(self.value(first) == self.r[self.number(second)])

    def do_cmp_hi(self, first, second):
        self.t = int(self.r[self.number(second)] > self.r[self.number(first)])

    def do_tst(self, first, second):
        self.t = int(self.r[self.number(first)] & self.r[self.number(second)] == 0)

    def do_dt(self, register):
        n = self.number(register)
        self.r[n] = (self.r[n] - 1) & 0xffffffff
        self.t = int(self.r[n] == 0)

    # the steps of a division, as the manual gives them. DIV0U and DIV0S set Q, M and T for a division of unsigned or
    # signed numbers, and each DIV1 Rm,Rn shifts T into Rn, subtracts the divisor Rm where Q and M are alike and adds it
    # where they differ, and sets Q and T, the quotient's next bit, from the carry or the borrow
    def do_div0u(self):
        self.q = self.m = self.t = 0

    def do_div0s(self, source, target):
        self.q, self.m = self.r[self.number(target)] >> 31, self.r[self.number(source)] >> 31
        self.t = self.q ^ self.m

    def do_div1(self, source, target):
        n, divisor = self.number(target), self.r[self.number(source)]
        top = self.r[n] >> 31
        shifted = (self.r[n] << 1 | self.t) & 0xffffffff
        if self.q == self.m:
            self.r[n] = (shifted - divisor) & 0xffffffff
            carried = int(self.r[n] > shifted)
        else:
            self.r[n] = (shifted + divisor) & 0xffffffff
            carried = int(self.r[n] < shifted)
        self.q = top ^ carried ^ self.m
        self.t = int(self.q == self.m)

    def do_rotcl(self, register):
        n = self.number(register)
        self.r[n], self.t = (self.r[n] << 1 | self.t) & 0xffffffff, self.r[n] >> 31

    def do_rotcr(self, register):
        n = self.number(register)
        self.r[n], self.t = self.r[n] >> 1 | self.t << 31, self.r[n] & 1

    def do_nop(self):
        pass

    # branches: BT and BF have no slot, and the others run theirs first
    def do_bt(self, target):
        return ('now', int(target, 16)) if self.t else None

    def do_bf(self, target):
        return None if self.t else ('now', int(target, 16))

    def do_bt_s(self, target):
        return ('slot', int(target, 16)) if self.t else ('past',)

    def do_bf_s(self, target):
        return ('past',) if self.t else ('slot', int(target, 16))

    def do_bra(self, target):
        return ('slot', int(target, 16))

    def do_jsr(self, target):
        return ('call', self.r[self.number(target)])

    def do_rts(self):
        return ('return', self.pr)

    # FPUL, FPSCR and MACL
    def do_lds(self, source, target):
        if target == 'fpul':
            self.fpul = self.r[self.number(source)]
        elif target == 'fpscr':
            self.fpscr = self.r[self.number(source)]
        else:
            raise Unmodeled(f'lds {source},{target}')

    def do_sts(self, source, target):
        if source not in ('fpul', 'fpscr', 'macl'):
            raise Unmodeled(f'sts {source},{target}')
        self.r[self.number(target)] = getattr(self, source)

    # PR, to and from the stack
    def do_sts_l(self, source, target):
        if source != 'pr':
            raise Unmodeled(f'sts.l {source},{target}')
        self.store(self.address(target, 4), self.pr)

    def do_lds_l(self, source, target):
        if target != 'pr':
            raise Unmodeled(f'lds.l {source},{target}')
        self.pr = self.load(self.address(source, 4))

    def do_flds(self, source, target):
        self.fpul = self.front[self.number(source)]

    def do_fsts(self, source, target):
        self.front[self.number(target)] = self.fpul

    # floats
    def do_fldi0(self, target):
        self.front[self.number(target)] = 0

    def do_fldi1(self, target):
        self.front[self.number(target)] = 0x3f800000

    def do_fneg(self, target):
        self.front[self.number(target)] ^= SIGN

    def do_fmul(self, source, target):
        n = self.number(target)
        self.front[n] = fmul(self.front[n], self.front[self.number(source)])

    def do_fadd(self, source, target):
        n = self.number(target)
        self.front[n] = fadd(self.front[n], self.front[self.number(source)])

    def do_fsub(self, source, target):
        n = self.number(target)
        self.front[n] = fadd(self.front[n], self.front[self.number(source)] ^ SIGN)

    def do_fdiv(self, source, target):
        n = self.number(target)
        a, b = self.front[n], self.front[self.number(source)]
        if not exact(b):
            raise Unmodeled('FDIV with zero divisor')
        self.front[n] = toward_zero(exact(a) / exact(b), (a ^ b) & SIGN)

    def do_fmac(self, f0, source, target):
        n = self.number(target)
        self.front[n] = fmac(self.front[0], self.front[self.number(source)], self.front[n])

    def do_fsca(self, source, target):
        n = self.number(target)
        self.front[n], self.front[n + 1] = self.fpu.fsca(self.fpul)

    def do_fsrra(self, target):
        n = self.number(target)
        self.front[n] = self.fpu.fsrra(self.front[n])

    def do_fipr(self, first, second):
        m, n = self.number(first), self.number(second)
        self.front[n + 3] = self.fpu.fipr(self.front[m:m + 4], self.front[n:n + 4])

    def do_ftrv(self, matrix, vector):
        n = self.number(vector)
        self.front[n:n + 4] = self.fpu.ftrv(self.xmtrx, self.front[n:n + 4])

    def do_frchg(self):
        self.fr ^= 1

    def do_fschg(self):
        self.sz ^= 1

    def pair(self, register):
        """The bank and first float of a pair FMOV names while SZ is set: FRn or DRn, n even, in the front bank, and
        FRn+1 or XDn in XMTRX. sh-elf-objdump prints DRn as FRn and XDn as FRn+1."""
        named = FLOATS.fullmatch(register)
        if not named or named[1] != 'fr' and int(named[2]) % 2:
            raise Unmodeled(f'an operand that names no pair: {register}')
        n = int(named[2])
        return (self.xmtrx, n & ~1) if named[1] == 'xd' or n % 2 else (self.front, n)

    def pair_address(self, operand):
        """The address of the pair a memory operand names, which the SH-4 takes on 8 bytes alone: one off 8 takes
        its address error, and stops a run."""
        address = self.address(operand, 8)
        if address % 8:
            raise Unmodeled(f'a pair off 8, at {address:#x}')
        return address

    def do_fmov(self, source, target):
        if self.sz:
            self.fmov_pair(source, target)
        elif {source[:2], target[:2]} & {'dr', 'xd'}:
            raise Unmodeled(f'fmov {source},{target}: a pair, while SZ is clear')
        elif source.startswith('@'):
            self.front[self.number(target)] = self.load(self.address(source, 4))
        elif target.startswith('@'):
            self.store(self.address(target, 4), self.front[self.number(source)])
        else:
            self.front[self.number(target)] = self.front[self.number(source)]

    do_fmov_s = do_fmov

    def fmov_pair(self, source, target):
        if source.startswith('@'):
            bank, i = self.pair(target)
            address = self.pair_address(source)
            bank[i], bank[i + 1] = self.load(address), self.load(address + 4)
        elif target.startswith('@'):
            bank, i = self.pair(source)
            self.store_pair(self.pair_address(target), bank[i], bank[i + 1])
        else:
            (to, j), (bank, i) = self.pair(target), self.pair(source)
            to[j], to[j + 1] = bank[i], bank[i + 1]

    def store_pair(self, address, first, second):
        """Store a pair of floats, as an FMOV does while SZ is set."""
        self.store(address, first)
        self.store(address + 4, second)
