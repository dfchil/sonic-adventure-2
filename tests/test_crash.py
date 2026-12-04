"""engine/dc's crash screen, two ways. The host's C compiler builds crash_report.c, whose lines the tests read from
crash_screen as text, and whose reading of a master's frame they hold to the pushes of sdk/shinobi/syIntIsr.src's two
masters. Where SH_ELF, or make dc's default tools/sh-elf, holds an SH-4 GCC, the console test compiles the screen as
make dc compiles engine/dc's C, at each optimization level. The host also exercises vector ownership and the watchdog
through ordinary mocked Shinobi calls, and runs crash.c's capture of a hang over stand-ins for the control registers,
for what Shinobi's master keeps and for main memory. That build holds crash.c's glyphs too, and every character of
the lines it draws must have one. The model of tests/sh4.py runs crash.c's vector and its entries as that GCC builds
them, to the jump to crash_exception. Register capture and scanout on Dreamcast hardware are outside these tests."""

import ctypes
import re
import string
import subprocess
import tempfile
import unittest
from pathlib import Path

import sh4
from support import ROOT, SH4ZAM, SH_ELF, compile_host, gcc_flags

REPORT = 'engine/dc/crash_report.c'
HANG = 'tests/crash/hang.c'
CONSOLE = ('engine/dc/crash.c', 'engine/dc/crash_watch.c', REPORT)
HOST_FLAGS = ('-std=gnu17', '-O1', '-Wall', '-Wextra', '-Werror')
LEVELS = ('-Os', '-O2')
# the include directories make dc gives engine/'s C: the game route's, then the root
INCLUDES = ('-Isdk/include', '-Isrc', '-Imodules', '-I.')
# crash_report.h's sizes, which the tests read from the header, as the C reads them
HEADER = (ROOT / 'engine/dc/crash_report.h').read_text()
SIZES = {name: int(value) for name, value in re.findall(r'#define (CRASH_\w+) \(?(-?\d+)\)?$', HEADER, re.M)}
COLUMNS, CALLERS, LINES = SIZES['CRASH_COLUMNS'], SIZES['CRASH_CALLERS'], SIZES['CRASH_LINES']
SR_RB = 0x20000000
SR_BL = 0x10000000
SR_FD = 0x00008000
# main memory in P1's view, and its bytes
MEMORY, MEMORY_SIZE = 0x8c000000, 0x01000000


class Stop(ctypes.Structure):
    """crash_report.h's struct crash_stop, as the host lays it out."""
    _fields_ = [('what', ctypes.c_char_p), ('number', ctypes.c_uint32), ('name', ctypes.c_char_p),
                ('code', ctypes.c_uint32), ('address', ctypes.c_uint32), ('pc', ctypes.c_uint32),
                ('sr', ctypes.c_uint32), ('sp', ctypes.c_uint32), ('registers', ctypes.c_int),
                ('pr', ctypes.c_uint32), ('r', ctypes.c_uint32 * 15), ('fpscr', ctypes.c_uint32), ('mode', ctypes.c_int32),
                ('stage', ctypes.c_int32), ('slot', ctypes.c_char * SIZES['CRASH_NAME_BYTES']), ('callers', ctypes.c_int),
                ('caller_offset', ctypes.c_uint32 * CALLERS), ('caller', ctypes.c_uint32 * CALLERS)]


def stopped(**given):
    """A crash_stop: a crash of an address error on a write, with registers, during the card warning, unless
    given says otherwise."""
    stop = Stop(what=b'CRASH', number=0x100, code=0x100, address=0x8c0fffff, pc=0x8c500a2e, sr=0x40000001,
                sp=0x8c27f000, registers=1, pr=0x8c0123ab, mode=20, stage=0, slot=b'MCWARN  ', callers=0)
    for i in range(15):
        stop.r[i] = 0x01010101 * i
    for name, value in given.items():
        setattr(stop, name, value)
    return stop


def pushes(source, start):
    """The registers a master of source pushes as its frame, from the label start: each STC.L, STS.L or MOV.L to
    @-R15 after the pop of the stub's R1 or the label, up to FPSCR's, by word from the frame's lowest address."""
    lines = source[source.index(f'\n{start}:\n'):].splitlines()[1:]
    pushed = []
    for line in lines:
        found = re.match(r'\s+(?:STC\.L|STS\.L|MOV\.L)\s+(\w+),@-R15\b', line)
        if found:
            pushed.append(found[1])
            if found[1] == 'FPSCR':
                return pushed[::-1]
        elif pushed and not line.strip().startswith(';'):
            raise AssertionError(f'{start}: the pushes break at {line.strip()!r}')
    raise AssertionError(f'{start}: no push of FPSCR')


def floats(source, start):
    """The words of the floats the master at start pushes by FMOV pairs to @-R15 before it calls a handler."""
    body = source[source.index(f'\n{start}:\n'):]
    body = body[:body.index('JSR')]
    return 2 * len(re.findall(r'^\s+FMOV\s+(?:DR|XD)\d+,@-R15$', body, re.M))


# the instructions of syIntIsr.src that write the general register they name last, those that only read it, and
# those that leave T as it was
WRITERS = {'ADD', 'AND', 'DT', 'MOV', 'MOV.L', 'MOVA', 'OR', 'SHAR', 'SHLL8', 'SHLL16', 'STC', 'XOR'}
READERS = {'CMP/GE', 'TST'}
T_KEEPERS = {'ADD', 'MOV', 'MOV.L', 'MOVA', 'NOP'}


def moved(held, by):
    """What a register holds once by is added to held, as kept_stacks describes the two."""
    return held and (held[0], 0 if held[0] == 'stack' else held[1] + by)


def kept_stacks(source):
    """Each store of source, syIntIsr.src, to syIntLastStack: what it stores, as the stopped code's R15 plus that many
    bytes, or None for anything else.

    This reads every instruction in the file's order. It forgets what the registers hold at each label, where a
    branch may arrive. It places every store: on a stack, at a label's own word, or at one of the master's words,
    which end the file. It fails on a store it can't place. It fails on a store to syIntLastStack that a run inside
    another reaches: any but one past a BF or BF/S whose T says that syIntNestCount was 0 at the master's entry, past
    a BF/S's delay slot, and before the next label. Each stub enters the master with one change to the stopped code's
    R15, its push of R1, or this fails.

    What a register holds is None where this doesn't know, or a kind and a number: 'word', the address that many
    bytes past syIntLastStack; 'stopped', the address that many bytes past the stopped code's R15; 'stack', another
    address on a stack; 'label', a label's own word; 'count', syIntNestCount's value at the master's entry plus that
    many; and 'const', the number."""
    for stub in ('_syIntExpISRTop', '?int_latch'):
        entry = source[source.index(f'\n{stub}:\n'):]
        if re.findall(r'^\s+\S+\s+(\S*R15\S*)', entry[:entry.index('JMP')], re.M) != ['R1,@-R15']:
            raise AssertionError(f'{stub}: the stub does more to R15 than push R1')
    lines = [line.split(';')[0].rstrip() for line in source.splitlines()]
    # the master's words by their bytes from syIntLastStack, and each pool word that holds the address of one
    words, size = {}, 0
    for line in lines[lines.index('_syIntLastStack:'):]:
        name, *operands = line.split() or ['']
        if name.endswith(':'):
            words[name[:-1]] = size
        elif name in ('.DATA.L', '.RES.L'):
            size += 4 * (int(operands[0]) if name == '.RES.L' else 1)
        elif name not in ('', '.END'):
            raise AssertionError(f'{line.strip()!r} lies among the master\'s words')
    pools = {label[:-1]: words[found[1]] for label, line in zip(lines, lines[1:])
             if label.endswith(':') and (found := re.fullmatch(r'\s+\.DATA\.L\s+(\w+)', line)) and found[1] in words}
    last_stack, nest_count = ('word', words['_syIntLastStack']), ('word', words['_syIntNestCount'])
    # count is what syIntNestCount holds, less its value at the master's entry. flag is the 'count' that T says is 0.
    # past the branch only an outermost run falls through, shared counts the instructions that every run still
    # executes: the delay slot
    holds, count, flag, shared, stores = {}, None, None, None, []

    def hold(register):
        return holds.get(register) or (('stack', 0) if register == 'R15' else None)

    for line in lines:
        name, *operands = line.split() or ['']
        if not line[:1].isspace():
            if line:
                holds, count, flag, shared = {}, None, None, None
                if name == '_syIntMasterISR_2:':
                    holds, count = {'R15': ('stopped', -4)}, 0
            continue
        if name.startswith('.'):
            continue
        *sources, last = re.split(r',(?![^(]*\))', ''.join(operands))
        source = sources[0] if sources else ''
        if name in ('BF', 'BF/S') and flag == ('count', 0):
            shared = 1 if name == 'BF/S' else 0
            continue
        if name == 'JSR':
            holds = {}
        kept = hold(source)
        if popped := re.fullmatch(r'@(R\d+)\+', source):
            holds[popped[1]] = moved(hold(popped[1]), 4)
        if last.startswith('@') and name not in ('JMP', 'JSR'):
            found = re.fullmatch(r'@(-?)(R\d+)', last)
            at = found and moved(hold(found[2]), -4 if found[1] else 0)
            if found and found[1]:
                holds[found[2]] = at
            if not at or not (at[0] in ('stack', 'stopped') or at == ('label', 0) or
                              (at[0] == 'word' and at[1] in words.values())):
                raise AssertionError(f'{line.strip()!r} stores where this can\'t place')
            if at == last_stack:
                if shared != 0:
                    raise AssertionError(f'{line.strip()!r} stores to syIntLastStack on a run inside another')
                stores.append(kept[1] if kept and kept[0] == 'stopped' else None)
            elif at == nest_count:
                count = kept[1] if kept and kept[0] == 'count' else None
        elif re.fullmatch(r'R\d+', last) and name not in READERS:
            if name not in WRITERS:
                raise AssertionError(f'{line.strip()!r}: this doesn\'t read {name}')
            new = None
            if name == 'MOVA':
                new = ('word', words[source]) if source in words else ('label', 0)
            elif name == 'MOV.L' and not source.startswith('@'):
                new = ('word', pools[source]) if source in pools else None
            elif name == 'MOV.L' and re.fullmatch(r'@R\d+', source):
                new = ('count', count) if hold(source[1:]) == nest_count and count is not None else None
            elif name == 'MOV':
                new = ('const', int(source[1:])) if re.fullmatch(r'#-?\d+', source) else kept
            elif name == 'ADD' and re.fullmatch(r'#-?\d+', source):
                new = moved(hold(last), int(source[1:]))
            elif name == 'AND':
                # a copy of R15 under a negative number is R15 rounded down, so still on its stack
                pair = {kept, hold(last)}
                rounds = any(held and held[0] == 'const' and held[1] < 0 for held in pair)
                new = ('stack', 0) if ('stack', 0) in pair and rounds else None
            elif name == 'DT':
                held = hold(last)
                new = flag = moved(held, -1) if held and held[0] == 'count' else None
            holds[last] = new
        if name not in T_KEEPERS and name != 'DT':
            flag = None
        if shared:
            shared -= 1
    return stores


def screen_lines(case):
    """The lines of case's screen, case.screen, as crash_draw last drew them. case fails where case.library's
    crash_draw has been called for a line off the screen since the last call."""
    off = ctypes.c_int.in_dll(case.library, 'crash_off_screen')
    count, off.value = off.value, 0
    case.assertEqual(count, 0, 'crash_draw was called for a line off the screen')
    return [bytes(line).split(b'\0')[0].decode() for line in case.screen]


class Host(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        library = Path(scratch.name) / 'crash_report.so'
        compile_host(library, *HOST_FLAGS, REPORT, shared=True)
        cls.library = ctypes.CDLL(str(library))
        cls.screen = (ctypes.c_char * (COLUMNS + 1) * LINES).in_dll(cls.library, 'crash_screen')
        # the frame's words, as crash_report.h's enum crash_frame counts them
        cls.frame_words = ctypes.c_int.in_dll(cls.library, 'crash_frame_words').value

    def lines(self):
        return screen_lines(self)

    def stop(self, **given):
        return stopped(**given)

    def show(self, stop):
        self.library.crash_show(ctypes.byref(stop))
        return self.lines()

    def test_a_crash_draws_each_line_in_order_and_blanks_the_rest(self):
        stop = self.stop(callers=4)
        for i, (offset, word) in enumerate(((0, 0x8c012344), (12, 0x8c50001c), (40, 0x0c9c0100), (2044, 0x8c0abcde))):
            stop.caller_offset[i], stop.caller[i] = offset, word
        self.assertEqual(self.show(stop), [
            'CRASH 00000100',
            'PC 8c500a2e PR 8c0123ab SR 40000001',
            'SP 8c27f000 ADDR 8c0fffff',
            'MODE 20 STAGE 0 SLOT MCWARN  ',
            'R0 00000000 01010101 02020202 03030303',
            'R4 04040404 05050505 06060606 07070707',
            'R8 08080808 09090909 0a0a0a0a 0b0b0b0b',
            'R12 0c0c0c0c 0d0d0d0d 0e0e0e0e',
            '000 8c012344  00c 8c50001c  028 0c9c0100',
            '7fc 8c0abcde',
        ] + [''] * (LINES - 10))

    def test_the_sp_line_draws_tea_for_an_access_trapas_number_and_fpscr_for_the_fpu(self):
        # TEA for each TLB exception and address error, and FPSCR's cause bits for an FPU exception's
        for code, where in ((0x040, 'SP 8c27f000 ADDR 0000002c'), (0x080, 'SP 8c27f000 ADDR 0000002c'),
                            (0x0c0, 'SP 8c27f000 ADDR 0000002c'), (0x0e0, 'SP 8c27f000 ADDR 0000002c'),
                            (0x100, 'SP 8c27f000 ADDR 0000002c'), (0x160, 'SP 8c27f000 TRAPA 0000002c'),
                            (0x120, 'SP 8c27f000 FPSCR 00041000'), (0x180, 'SP 8c27f000'), (0x1a0, 'SP 8c27f000'),
                            (0x1e0, 'SP 8c27f000'), (0x800, 'SP 8c27f000'), (0x360, 'SP 8c27f000'),
                            (0, 'SP 8c27f000')):
            with self.subTest(code=hex(code)):
                self.assertEqual(self.show(self.stop(code=code, address=0x2c, fpscr=0x00041000))[2], where)

    def test_each_code_names_its_cause(self):
        cause = self.library.crash_cause
        cause.argtypes, cause.restype = [ctypes.c_uint32], ctypes.c_char_p
        named = {0x020: 'EXCEPTION', 0x040: 'TLB MISS ON A READ OR A FETCH', 0x060: 'TLB MISS ON A WRITE',
                 0x080: 'FIRST WRITE TO A PAGE',
                 0x0a0: 'TLB PROTECTION ON A READ OR A FETCH', 0x0c0: 'TLB PROTECTION ON A WRITE',
                 0x0e0: 'ADDRESS ERROR ON A READ OR A FETCH', 0x100: 'ADDRESS ERROR ON A WRITE',
                 0x120: 'FPU EXCEPTION', 0x140: 'TLB MULTIPLE HIT', 0x160: 'TRAPA INSTRUCTION',
                 0x180: 'ILLEGAL INSTRUCTION', 0x1a0: 'ILLEGAL INSTRUCTION IN A DELAY SLOT', 0x1c0: 'NMI',
                 0x1e0: 'USER BREAK', 0x200: 'IRL INTERRUPT WITH NO HANDLER', 0x3a0: 'IRL INTERRUPT WITH NO HANDLER',
                 0x3c0: 'IRL INTERRUPT WITH NO HANDLER', 0x3e0: 'INTERRUPT WITH NO HANDLER',
                 0x420: 'TIMER INTERRUPT WITH NO HANDLER', 0x4a0: 'RTC INTERRUPT WITH NO HANDLER',
                 0x500: 'SCI INTERRUPT WITH NO HANDLER', 0x560: 'WATCHDOG INTERRUPT WITH NO HANDLER',
                 0x5a0: 'REFRESH INTERRUPT WITH NO HANDLER', 0x5c0: 'INTERRUPT WITH NO HANDLER',
                 0x600: 'H-UDI INTERRUPT WITH NO HANDLER', 0x620: 'GPIO INTERRUPT WITH NO HANDLER',
                 0x680: 'DMA INTERRUPT WITH NO HANDLER', 0x6c0: 'DMA INTERRUPT WITH NO HANDLER',
                 0x6e0: 'INTERRUPT WITH NO HANDLER', 0x760: 'SCIF INTERRUPT WITH NO HANDLER',
                 0x800: 'FPU DISABLED', 0x820: 'FPU DISABLED IN A DELAY SLOT'}
        self.assertEqual({code: cause(code).decode() for code in named}, named)
        # every code's cause fits its line
        self.assertLessEqual(max(len(cause(code)) for code in range(0, 0x840, 0x20)), COLUMNS)

    def test_the_longest_crash_fills_the_screen_and_no_more(self):
        # a crash's cause on its line, and the most callers. lines() fails on a draw past the last line
        stop = self.stop(name=b'ADDRESS ERROR ON A WRITE', callers=CALLERS)
        for i in range(CALLERS):
            stop.caller_offset[i], stop.caller[i] = 4 * i, 0x8c010000 + 4 * i
        lines = self.show(stop)
        self.assertEqual(lines[:2], ['CRASH 00000100', 'ADDRESS ERROR ON A WRITE'])
        self.assertEqual(lines[-1], '054 8c010054  058 8c010058  05c 8c01005c')

    def test_a_stop_draws_its_name_in_capitals_and_no_registers(self):
        lines = self.show(self.stop(what=b'read runs on', number=0xfffffffd, name=b'stg13.prs', code=0,
                                    registers=0, callers=-1, mode=-1, stage=13, slot=b'STG13   '))
        self.assertEqual(lines[:6], ['READ RUNS ON fffffffd', 'STG13.PRS', 'PC 8c500a2e SR 40000001', 'SP 8c27f000',
                                     'MODE -1 STAGE 13 SLOT STG13   ', 'NO STACK AT SP'])
        self.assertEqual(lines[6:], [''] * (LINES - 6))

    def test_slot_shows_an_overlays_name_and_a_question_mark_for_other_bytes(self):
        # names as the disc's heads give them, and what the slot holds between overlays or under another file
        for slot, shown in ((b'EMBLEM_G', 'EMBLEM_G'), (b'STG13   ', 'STG13   '), (b'LASTBS2 ', 'LASTBS2 '),
                            (b'', '?'), (b'stg13   ', '?'), (b'1STG    ', '?'), (b' STG13  ', '?'),
                            (b'STG13\x00\x00\x00', '?'), (b'\x10\x00\x00\x00\x48\x01\x00\x00', '?')):
            with self.subTest(slot=slot):
                self.assertEqual(self.show(self.stop(slot=slot))[3], f'MODE 20 STAGE 0 SLOT {shown}')

    def test_a_line_stops_at_the_columns(self):
        lines = self.show(self.stop(name=b'x' * 60))
        self.assertEqual(lines[1], 'X' * COLUMNS)

    def test_a_line_off_the_screen_draws_nothing_and_fails_the_read(self):
        before = self.show(self.stop())
        for line in (-1, LINES):
            with self.subTest(line=line):
                self.library.crash_draw(line, b'X' * COLUMNS)
                with self.assertRaises(AssertionError):
                    self.lines()
                self.assertEqual(self.lines(), before)

    def test_decimal_takes_the_least_and_the_most_of_an_int32(self):
        self.assertEqual(self.show(self.stop(mode=-2 ** 31, stage=2 ** 31 - 1))[3],
                         'MODE -2147483648 STAGE 2147483647 SLOT MCWAR')

    def test_the_most_callers_fill_the_screen_three_to_a_line(self):
        stop = self.stop(callers=CALLERS)
        for i in range(CALLERS):
            stop.caller_offset[i], stop.caller[i] = 4 * i, 0x8c010000 + 4 * i
        lines = self.show(stop)
        self.assertEqual(lines[8:], [f'{12 * n:03x} {0x8c010000 + 12 * n:08x}  {12 * n + 4:03x} {0x8c010004 + 12 * n:08x}'
                                     f'  {12 * n + 8:03x} {0x8c010008 + 12 * n:08x}' for n in range(CALLERS // 3)] + [''])
        # a screen drawn again keeps none of the last one's lines
        self.assertEqual(self.show(self.stop(registers=0))[4:], [''] * (LINES - 4))

    def test_a_report_that_faulted_draws_the_first_exception_then_the_second(self):
        self.show(self.stop(callers=-1))
        self.library.crash_show_fault(ctypes.byref(self.stop(name=b'NOT DRAWN')), ctypes.c_uint32(0x0e0),
                                      ctypes.c_uint32(0x8c010abc))
        self.assertEqual(self.lines()[:5], ['CRASH 00000100', 'PC 8c500a2e PR 8c0123ab SR 40000001',
                                            'SP 8c27f000 ADDR 8c0fffff', 'REPORT FAULTED 000000e0 PC 8c010abc',
                                            'R0 00000000 01010101 02020202 03030303'])

    def test_an_unknown_stop_draws_its_name_and_no_pc_sr_or_sp(self):
        self.show(self.stop(callers=4))
        self.library.crash_show_unknown(ctypes.byref(self.stop(what=b'HANG', number=1800, name=b'a name')))
        self.assertEqual(self.lines(), ['HANG 00000708', 'A NAME', 'PC SR AND SP NOT KNOWN',
                                        'MODE 20 STAGE 0 SLOT MCWARN  '] + [''] * (LINES - 4))

    def test_the_frame_is_the_one_each_master_pushes(self):
        source = (ROOT / 'sdk/shinobi/syIntIsr.src').read_text()
        for master, start in (('syIntMasterISR', '_syIntMasterISR'), ('syIntMasterISR_2', '?nested_entry')):
            words = pushes(source, start)
            self.assertEqual(len(words), self.frame_words, master)
            self.assertEqual(floats(source, start), SIZES['CRASH_FLOAT_WORDS'], master)
            frame = (ctypes.c_uint32 * len(words))(*(0x1000 * (i + 1) for i in range(len(words))))
            bank = (ctypes.c_uint32 * 8)(*(0xbbbb0000 + i for i in range(8)))
            at = {name: frame[i] for i, name in enumerate(words)}
            for rb in (0, SR_RB):
                with self.subTest(master=master, rb=rb):
                    frame[words.index('SSR')] = rb | 0x1f0
                    stop = Stop()
                    self.library.crash_read_frame(ctypes.byref(stop), frame, bank)
                    own = [at[f'R{i}'] for i in range(8)] if rb else list(bank)
                    self.assertEqual((stop.pc, stop.sr, stop.pr, list(stop.r), stop.registers),
                                     (at['SPC'], rb | 0x1f0, at['PR'], own + [at[f'R{i}'] for i in range(8, 15)], 1))


class Hang(unittest.TestCase):
    """crash.c's capture of a hang on the host. tests/crash/hang.c includes its text over stand-ins for the control
    registers, for what syIntMasterISR_2 keeps and for main memory. Each test lays out the code a vblank stopped, runs
    the capture, and reads the screen."""
    # where the stopped code's stack pointer is, where the master's stack ends, and a handler's stack pointer on it
    STACK, MASTER_END, HANDLER_STACK = 0x8c27f000, 0x8c2e8000, 0x8c2e7e00
    # the stopped code's PC, SR and PR, and its callers by their offsets from its stack pointer
    PC, SR, PR = 0x8c500a2e, 0x40000001, 0x8c0123ab
    CALLERS = ((0x000, 0x8c012344), (0x00c, 0x8c50001c), (0x028, 0x0c9c0100))
    # what an interrupt leaves in SGR, SPC and SSR where it stops a handler of the vblank chain, which runs in
    # bank 1 under mask 6, and that handler's callers
    LEFT = {'sgr': HANDLER_STACK, 'spc': 0x8c10f9a2, 'ssr': 0x60000060}
    HANDLER_CALLERS = ((0x000, 0x8c10f9b4), (0x008, 0x8c14d22a))
    WHERE = ['PC 8c500a2e PR 8c0123ab SR 40000001', 'SP 8c27f000', 'MODE 0 STAGE 0 SLOT ?',
             'R0 00000000 01010101 02020202 03030303', 'R4 04040404 05050505 06060606 07070707',
             'R8 08080808 09090909 0a0a0a0a 0b0b0b0b', 'R12 0c0c0c0c 0d0d0d0d 0e0e0e0e',
             '000 8c012344  00c 8c50001c  028 0c9c0100']
    # the name line of a report whose vblank stopped another event's handler
    UNDER = 'CODE UNDER A HANDLER WHOSE PC IS NOT KNOWN'
    # hang.c's hang_switch: a handler asks for a switch of fibers while the capture reads the frame, and the words of
    # the frame that crash_read_frame had read by then
    SWITCH, READ_PC, READ_SR = 1, 2, 4

    @classmethod
    def setUpClass(cls):
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        library = Path(scratch.name) / 'hang.so'
        # a Uint32 keeps the low 32 bits of a host's pointer, where the SH-4's address fills it. make dc compiles
        # crash.c without strict aliasing too
        compile_host(library, *HOST_FLAGS, '-fno-strict-aliasing', '-Wno-pointer-to-int-cast', '-I.', '-Isrc', HANG,
                     REPORT, shared=True)
        cls.library = ctypes.CDLL(str(library))
        cls.screen = (ctypes.c_char * (COLUMNS + 1) * LINES).in_dll(cls.library, 'crash_screen')
        cls.memory = (ctypes.c_uint32 * (MEMORY_SIZE // 4)).in_dll(cls.library, 'crash_memory')
        cls.code = (ctypes.c_uint16 * (MEMORY_SIZE // 2)).from_buffer(cls.memory)
        # the frame's registers from its lowest address, as syIntMasterISR_2 pushes them
        cls.frame = pushes((ROOT / 'sdk/shinobi/syIntIsr.src').read_text(), '?nested_entry')

    def setUp(self):
        """The machine as a vblank that stopped the code alone leaves it, before any later interrupt: the master's
        outermost run holds the code's frame and stack pointer, bank 0 its R0 to R7, and SGR, SPC and SSR its stack
        pointer, PC and SR. The frame's R0 to R7 are bank 1's, which aren't the code's."""
        ctypes.memset(self.memory, 0, ctypes.sizeof(self.memory))
        self.set(ctypes.c_void_p, syIntIntStack=self.MASTER_END, syIntLastStack=self.STACK)
        self.set(ctypes.c_int32, syIntNestCount=1, hang_switch=0)
        self.set(ctypes.c_uint32, isr_pc=0, isr_sr=0, crash_sgr=self.STACK, crash_spc=self.PC, crash_ssr=self.SR,
                 **{f'crash_r{n}_bank': 0x01010101 * n for n in range(8)})
        self.put_frame(SPC=self.PC, SSR=self.SR, PR=self.PR, **{f'R{n}': 0xb1b1b100 + n for n in range(8)},
                       **{f'R{n}': 0x01010101 * n for n in range(8, 15)})
        self.put_callers(self.STACK, self.CALLERS)
        self.put_callers(self.HANDLER_STACK, self.HANDLER_CALLERS)

    def set(self, kind, **values):
        """Set each of hang.c's variables of ctypes type kind that values names."""
        for name, value in values.items():
            kind.in_dll(self.library, name).value = value

    def put_frame(self, end=MASTER_END, **registers):
        """Write registers into the frame that ends at end: MASTER_END, the outermost run's, unless end says
        otherwise."""
        base = end - 4 * len(self.frame)
        for name, value in registers.items():
            self.memory[(base - MEMORY) // 4 + self.frame.index(name)] = value

    def frame_word(self, name):
        """The word of the outermost run's frame that holds the register name."""
        return self.memory[(self.MASTER_END - 4 * len(self.frame) - MEMORY) // 4 + self.frame.index(name)]

    def put_callers(self, stack, callers):
        """Write each of callers at its offset from stack, and the JSR @R0 it returns from, 4 bytes before it in
        either view of main memory."""
        for offset, address in callers:
            self.memory[(stack + offset - MEMORY) // 4] = address
            self.code[((address & 0x1fffffff) - (MEMORY & 0x1fffffff) - 4) // 2] = 0x400b

    def hang(self):
        """The screen's lines after the capture of a hang 1,800 vblanks long."""
        self.library.crash_capture_hang(ctypes.c_uint32(1800))
        return screen_lines(self)

    def test_a_hang_reports_the_stopped_codes_stack_and_callers_whatever_a_later_interrupt_left(self):
        # an interrupt that came and went before the watch ran leaves SGR, SPC and SSR at the handler it stopped
        for later, registers in (('none', {}), ('came and went', self.LEFT)):
            with self.subTest(later=later):
                self.set(ctypes.c_uint32, **{f'crash_{name}': value for name, value in registers.items()})
                self.assertEqual(self.hang(), ['HANG 00000708'] + self.WHERE + [''] * (LINES - 9))

    def test_a_vblank_that_stopped_a_handler_reports_the_code_under_the_handlers(self):
        # SGR, SPC and SSR are then the handler's at best, and the outermost run still holds the code's
        self.set(ctypes.c_uint32, **{f'crash_{name}': value for name, value in self.LEFT.items()})
        for count in (2, 3):
            with self.subTest(count=count):
                self.set(ctypes.c_int32, syIntNestCount=count)
                self.assertEqual(self.hang(), ['HANG 00000708', self.UNDER] + self.WHERE + [''] * (LINES - 10))

    def test_the_longest_report_of_a_hang_fills_the_screen_and_no_more(self):
        # the name line of a vblank that stopped a handler, and the most callers
        self.put_callers(self.STACK, [(4 * i, 0x8c010000 + 4 * i) for i in range(CALLERS)])
        self.set(ctypes.c_int32, syIntNestCount=2)
        report = ['HANG 00000708', self.UNDER] + self.WHERE[:-1] + [
            '  '.join(f'{4 * i:03x} {0x8c010000 + 4 * i:08x}' for i in range(first, first + 3))
            for first in range(0, CALLERS, 3)]
        self.assertEqual(len(report), LINES)
        self.assertEqual(self.hang(), report)

    def test_a_fiber_switch_gives_the_pc_and_sr_it_kept(self):
        # the frame as a switch leaves it, which a vblank function of the middleware's asks for before the watch
        # runs, whether or not the vblank stopped a handler
        start = ctypes.cast(self.library.syFbrSwitchToFiber_ISR_START, ctypes.c_void_p).value & 0xffffffff
        self.put_frame(SPC=start, SSR=self.SR | SR_BL)
        self.set(ctypes.c_uint32, isr_pc=self.PC, isr_sr=self.SR)
        for count, name in ((1, []), (2, [self.UNDER])):
            with self.subTest(count=count):
                self.set(ctypes.c_int32, syIntNestCount=count)
                self.assertEqual(self.hang(), ['HANG 00000708'] + name + self.WHERE + [''] * (LINES - 9 - len(name)))

    def test_a_fiber_switch_asked_for_while_the_capture_reads_the_frame_gives_the_stopped_codes_pc_and_sr(self):
        # a handler of an interrupt that the capture doesn't mask asks for the switch. crash_read_frame had read
        # neither, either or both of the frame's PC and SR by then
        start = ctypes.cast(self.library.syFbrSwitchToFiber_ISR_START, ctypes.c_void_p).value & 0xffffffff
        for read in (0, self.READ_PC, self.READ_SR, self.READ_PC | self.READ_SR):
            with self.subTest(read=read):
                self.put_frame(SPC=self.PC, SSR=self.SR)
                self.set(ctypes.c_uint32, isr_pc=0, isr_sr=0)
                self.set(ctypes.c_int32, hang_switch=self.SWITCH | read)
                self.assertEqual(self.hang(), ['HANG 00000708'] + self.WHERE + [''] * (LINES - 9))
                # the switch itself, as the capture leaves it for the interrupt's return
                self.assertEqual(self.frame_word('SPC'), start)
                self.assertEqual(self.frame_word('SSR'), self.SR | SR_BL)

    def test_a_hang_with_no_frame_to_read_says_its_pc_sr_and_sp_are_not_known(self):
        # the masters have no stack of their own, though a count says a run is under way, or have one with no run
        # under way. each case alone holds its test of the capture. the screen before is a full one
        self.set(ctypes.c_uint32, **{f'crash_{name}': value for name, value in self.LEFT.items()})
        for case, stack, count in (('no stack', None, 1), ('no run', self.MASTER_END, 0)):
            with self.subTest(case=case):
                self.set(ctypes.c_void_p, syIntIntStack=self.MASTER_END)
                self.set(ctypes.c_int32, syIntNestCount=1)
                self.hang()
                self.set(ctypes.c_void_p, syIntIntStack=stack)
                self.set(ctypes.c_int32, syIntNestCount=count)
                self.assertEqual(self.hang(), ['HANG 00000708', 'PC SR AND SP NOT KNOWN', 'MODE 0 STAGE 0 SLOT ?']
                                 + [''] * (LINES - 3))

    def test_every_character_a_report_draws_has_a_glyph(self):
        glyph = self.library.hang_glyph
        glyph.argtypes, glyph.restype = [ctypes.c_char], ctypes.c_uint32
        drawn = set()

        def read():
            drawn.update(*screen_lines(self))

        # a crash with callers under an overlay, a trap under no overlay, and a stop the game names
        crash = stopped(callers=2, mode=-1, slot=b'EMBLEM_G')
        crash.caller_offset[1], crash.caller[0], crash.caller[1] = 0x7fc, 0x8c012344, 0x0c9c0100
        named = stopped(what=b'read runs on', number=0x89abcdef, name=b'the quick brown fox jumps over a lazy dog',
                        code=0, registers=0, callers=-1, slot=b'STG13   ')
        for stop in (crash, stopped(code=0x160, address=0, slot=b''), named, stopped(what=b'PVM', name=b'al_ws_08.pvm')):
            self.library.crash_show(ctypes.byref(stop))
            read()
        # each code's cause
        cause = self.library.crash_cause
        cause.argtypes, cause.restype = [ctypes.c_uint32], ctypes.c_char_p
        for code in range(0, 0x840, 0x20):
            self.library.crash_show(ctypes.byref(stopped(code=code, name=cause(code))))
            read()
        # a report that faulted, a hang under a handler, and a hang with no frame to read
        self.library.crash_show_fault(ctypes.byref(crash), ctypes.c_uint32(0x0e0), ctypes.c_uint32(0x8c010abc))
        read()
        self.set(ctypes.c_int32, syIntNestCount=2)
        drawn.update(*self.hang())
        self.set(ctypes.c_int32, syIntNestCount=0)
        drawn.update(*self.hang())
        # the screens held every digit and letter, and each mark a line can hold: SLOT's ? among them
        self.assertEqual(''.join(sorted(drawn)), ' -.' + string.digits + '?' + string.ascii_uppercase + '_abcdef')
        glyphs = {character: glyph(character.encode()) for character in drawn}
        self.assertEqual([character for character, dots in glyphs.items() if not dots], [' '])
        # a glyph is five rows of three dots, and the ? reads as no other character
        self.assertEqual([character for character, dots in glyphs.items() if dots >> 15], [])
        self.assertEqual([character for character, dots in glyphs.items() if dots == glyphs['?']], ['?'])

    def stall(self, frame):
        """The screen's lines after the tick's capture of a stall 10 seconds long, from the frame at frame."""
        self.library.crash_capture_stall(ctypes.c_uint32(10), ctypes.c_uint32(frame))
        return screen_lines(self)

    def test_a_stall_reports_the_code_the_ticks_interrupt_stopped(self):
        # the tick stopped the code under the handlers, as the outermost run, whose frame ends at syIntIntStack
        self.assertEqual(self.stall(self.MASTER_END - 4 * len(self.frame)),
                         ['HANG 0000000a', 'SECONDS WITH NO VBLANK'] + self.WHERE + [''] * (LINES - 10))
        # the tick stopped a handler of the vblank chain, which runs in bank 1, on the master's stack. its frame
        # holds that handler's R0 to R7 and ends at the handler's R15
        handler = {'SPC': 0x8c10f9a2, 'SSR': 0x60000060, 'PR': 0x8c10f9b4,
                   **{f'R{n}': 0x02020202 * n for n in range(15)}}
        self.put_frame(self.HANDLER_STACK, **handler)
        self.set(ctypes.c_int32, syIntNestCount=2)
        self.assertEqual(self.stall(self.HANDLER_STACK - 4 * len(self.frame)), [
            'HANG 0000000a', 'SECONDS WITH NO VBLANK', 'PC 8c10f9a2 PR 8c10f9b4 SR 60000060', 'SP 8c2e7e00',
            'MODE 0 STAGE 0 SLOT ?', 'R0 00000000 02020202 04040404 06060606',
            'R4 08080808 0a0a0a0a 0c0c0c0c 0e0e0e0e', 'R8 10101010 12121212 14141414 16161616',
            'R12 18181818 1a1a1a1a 1c1c1c1c', '000 8c10f9b4  008 8c14d22a'] + [''] * (LINES - 10))

    def test_the_master_keeps_the_stopped_stack_pointer_on_its_outermost_run_alone(self):
        self.assertEqual(kept_stacks((ROOT / 'sdk/shinobi/syIntIsr.src').read_text()), [0])


class Fault(Exception):
    """An exception the entry would take. Under SR.BL, where the CPU enters the entry, it resets the console."""


class Trapped(sh4.Machine):
    """tests/sh4.py's model with what crash.c's assembly reads and writes of the CPU: SR, SSR, SPC, GBR, VBR, MACH,
    MACL and FPSCR, by their names in control, and the instructions JMP and SHLL16. It takes no exception: it runs an
    entry from where the CPU enters it, and raises Fault at an access of FPUL or FPSCR while SR.FD is set."""

    def __init__(self):
        super().__init__(None)
        self.control = {}

    def push(self, target, value):
        if not target.startswith('@-'):
            raise sh4.Unmodeled(f'a push to {target}')
        self.store(self.address(target, 4), value)

    def disabled(self, instruction, register):
        if register in ('fpul', 'fpscr') and self.control.get('sr', 0) & SR_FD:
            raise Fault(f'{instruction} {register} with SR.FD set')

    def do_stc(self, source, target):
        self.r[self.number(target)] = self.control[source]

    def do_ldc(self, source, target):
        self.control[target] = self.r[self.number(source)]

    def do_stc_l(self, source, target):
        self.push(target, self.control[source])

    def do_sts_l(self, source, target):
        if source == 'pr':
            super().do_sts_l(source, target)
        else:
            self.disabled('sts.l', source)
            self.push(target, self.fpul if source == 'fpul' else self.control[source])

    def do_lds(self, source, target):
        self.disabled('lds', target)
        if target == 'fpscr':
            self.control['fpscr'] = self.r[self.number(source)]
        else:
            super().do_lds(source, target)

    def do_shll16(self, register):
        n = self.number(register)
        self.r[n] = self.r[n] << 16 & 0xffffffff

    def do_jmp(self, target):
        return ('slot', self.r[self.number(target)])



def symbols(objdump, path):
    """Each symbol of the object at path, as its section's name and its address there."""
    text = subprocess.run([str(objdump), '-t', str(path)], stdout=subprocess.PIPE, check=True, text=True).stdout
    return {found[3]: (found[2], int(found[1], 16)) for found in
            map(re.compile(r'([0-9a-f]{8}) .{7} (\S+)\t[0-9a-f]{8} (\S+)$').match, text.splitlines()) if found}


def section(objdump, path, name):
    """The section name of the object at path, as sh-elf-objdump reads it: its instructions as (address, mnemonic,
    operands) by address, its bytes by address and its relocations, each as the symbol a word takes, by the word's
    address. The addresses count from the section's start. An instruction's operands are as sh4.functions gives
    them. A word a relocation fills holds what it adds to its symbol."""
    text = subprocess.run([str(objdump), '-d', '-z', '-r', '-j', name, str(path)], stdout=subprocess.PIPE,
                          check=True, text=True).stdout
    code, data, relocations = {}, {}, {}
    for line in text.splitlines():
        if row := sh4.LINE.match(line):
            address = int(row[1], 16)
            data[address], data[address + 1] = int(row[2], 16), int(row[3], 16)
            operands = re.sub(r'\s*<[^>]*>', '', re.sub(r'\s*!.*', '', row[5])).strip()
            code[address] = (address, row[4], [part.strip() for part in sh4.OPERANDS.split(operands)]
                             if operands else [])
        elif found := re.fullmatch(r'\s+([0-9a-f]+): R_SH_DIR32\s+(\S+)', line):
            relocations[int(found[1], 16)] = found[2]
    return code, data, relocations


def run(machine, code, start, stop):
    """Run code from start, as section gives it, until a jump to stop, and that jump's slot. A branch to an address
    code lacks stops the model."""
    pc = start
    for _ in range(1000):
        taken = machine.step(code[pc])
        if taken is None:
            pc += 2
        elif taken[0] == 'now':
            pc = taken[1]
        else:
            machine.step(code[pc + 2])
            if taken[0] == 'past':
                pc += 4
            elif taken[1] == stop:
                return
            elif taken[1] in code:
                pc = taken[1]
            else:
                raise sh4.Unmodeled(f'a jump to {taken[1]:#x}')
    raise AssertionError(f'no jump to {stop:#x}')


class Entries(unittest.TestCase):
    """crash.c's assembly as make dc's GCC builds it, run in tests/sh4.py's model: crash_vector, which crash_install
    copies over Shinobi's exception stub, crash_trap after it, and crash_entry, which a master calls for an
    interrupt. Each run stops at the jump to crash_exception, and reads what the entry left. The model runs the
    vector where the object holds it. Its copy at a vector runs as it does: the copy lies on 4 bytes, as the vector
    does, and the vector reads nothing outside its own words."""
    # where the test lays out own_stack, crash_exception and crash_tick
    OWN, EXCEPTION, TICK = 0x8c300000, 0x8c400000, 0x8c500000
    # the stopped code's R15, which addresses no word: a store through it stops the model
    STOPPED_SP = 0x8c27f003

    @classmethod
    def setUpClass(cls):
        gcc, objdump = SH_ELF / 'bin/sh-elf-gcc', SH_ELF / 'bin/sh-elf-objdump'
        if not gcc.is_file() or not objdump.is_file() or not (SH4ZAM / 'include/sh4zam').is_dir():
            raise unittest.SkipTest(f'no SH-4 GCC and objdump under {SH_ELF}, or no SH4ZAM at {SH4ZAM}')
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        cls.object = Path(scratch.name) / 'crash.o'
        subprocess.run([str(gcc), *gcc_flags(SH_ELF), '-Os', '-isystem', str(SH4ZAM / 'include'), *INCLUDES, '-c',
                        '-o', str(cls.object), 'engine/dc/crash.c'], cwd=ROOT, check=True)
        cls.objdump = objdump
        cls.master = pushes((ROOT / 'sdk/shinobi/syIntIsr.src').read_text(), '_syIntMasterISR')

    def machine(self, name):
        """A Trapped machine that holds section name's bytes, its words relocated to the test's addresses, and the
        section's symbols' addresses and its code. The section lies at its own addresses, and own_stack and
        crash_exception at the test's. A relocation may name their sections, or a symbol of the test's."""
        found = symbols(self.objdump, self.object)
        placed = {'_own_stack': self.OWN, '_crash_exception': self.EXCEPTION, '_crash_tick': self.TICK}
        bases = {name: 0, **{found[symbol][0]: address - found[symbol][1] for symbol, address in placed.items()}}
        code, data, relocations = section(self.objdump, self.object, name)
        machine = Trapped()
        machine.memory.update(data)
        for address, symbol in relocations.items():
            if symbol not in placed and symbol not in bases:
                raise AssertionError(f'{name}: a word takes {symbol}, which the test lays out nowhere')
            machine.store(address, placed.get(symbol, bases.get(symbol)) + machine.load(address))
        machine.written.clear()
        return machine, {symbol: at for symbol, (where, at) in found.items() if where == name}, code

    def test_the_vector_is_its_words_and_reads_none_past_them(self):
        machine, symbols, code = self.machine('.text.crash_vector')
        start, end = symbols['_crash_vector'], symbols['_crash_vector_end']
        self.assertEqual((start % 4, end - start), (0, 4 * SIZES['CRASH_VECTOR_WORDS']))
        for address, mnemonic, operands in (code[at] for at in range(start, end, 2) if at in code):
            if mnemonic == 'mov.l' and re.fullmatch(r'[0-9a-f]+', operands[0]):
                self.assertTrue(start <= int(operands[0], 16) < end, f'{address:#x} reads past the vector')

    def test_an_exception_reaches_crash_exception_with_the_masters_frame_on_its_own_stack(self):
        top = self.OWN + 4 * 1024
        for code in (0x040, 0x0e0, 0x120, 0x800, 0x820):
            # an FPU instruction with the FPU disabled leaves SR.FD set, in SSR and in the SR the CPU enters with
            fd = SR_FD if code in (0x800, 0x820) else 0
            stopped = {f'R{n}': 0x01010101 * (n + 1) for n in range(15)}
            stopped.update(SSR=0x40000001 | fd, SPC=0x8c500a2e, PR=0x8c0123ab, GBR=0x8c0f0000, VBR=0x8c00f400,
                           MACH=0x12345678, MACL=0x9abcdef0, SR=0x700000f0 | fd, FPUL=0x3f800000, FPSCR=0x000c0001)
            with self.subTest(code=hex(code)):
                machine, symbols, instructions = self.machine('.text.crash_vector')
                machine.store(0xff000024, code)
                machine.written.clear()
                machine.r[:15] = [stopped[f'R{n}'] for n in range(15)]
                machine.r[15] = self.STOPPED_SP
                machine.pr, machine.fpul = stopped['PR'], stopped['FPUL']
                machine.control = {name.lower(): stopped[name] for name in
                                   ('SSR', 'SPC', 'GBR', 'VBR', 'MACH', 'MACL', 'SR', 'FPSCR')}
                run(machine, instructions, symbols['_crash_vector'], self.EXCEPTION)
                frame = top - 4 * len(self.master)
                self.assertEqual((machine.r[4], machine.r[5], machine.r[15]), (code, frame, frame))
                self.assertEqual([machine.load(frame + 4 * i) for i in range(len(self.master))],
                                 [stopped[name] for name in self.master])
                # SR as the CPU entered with it but SR.FD, FPSCR as a master runs its handler, and nothing written
                # but the frame
                self.assertEqual(machine.control['sr'], 0x700000f0)
                self.assertEqual(machine.control['fpscr'], 0x00040000)
                self.assertEqual(machine.written, set(range(frame, top)))

    def test_an_interrupt_reaches_crash_exception_with_the_masters_frame(self):
        floats, frame = 0x8c2e7e00, 0x8c2e7e88
        machine, symbols, instructions = self.machine('.text.crash_entry')
        machine.store(floats + 4 * SIZES['CRASH_FLOAT_WORDS'], frame)
        machine.written.clear()
        machine.r[4], machine.r[15] = 0x3a0, floats
        run(machine, instructions, symbols['_crash_entry'], self.EXCEPTION)
        self.assertEqual((machine.r[4], machine.r[5], machine.r[15]), (0x3a0, frame, self.OWN + 4 * 1024))
        self.assertEqual(machine.written, set())

    def test_a_tick_reaches_crash_tick_with_the_masters_frame_and_returns_to_the_master(self):
        floats, frame, master = 0x8c2e7e00, 0x8c2e7e88, 0x8c0c4d00
        machine, symbols, instructions = self.machine('.text.crash_tick_entry')
        machine.store(floats + 4 * SIZES['CRASH_FLOAT_WORDS'], frame)
        machine.written.clear()
        machine.r[4], machine.r[15], machine.pr = 0x420, floats, master
        run(machine, instructions, symbols['_crash_tick_entry'], self.TICK)
        # crash_tick returns by PR, on the master's stack
        self.assertEqual((machine.r[4], machine.r[5], machine.r[15], machine.pr), (0x420, frame, floats, master))
        self.assertEqual(machine.written, set())


class Watch(unittest.TestCase):
    def test_vblank_cadence_and_vector_ownership(self):
        with tempfile.TemporaryDirectory() as scratch:
            exe = Path(scratch) / 'watch'
            # a vector word has the SH-4's 32 bits, so it keeps the low 32 of a host's handler address
            compile_host(exe, '-std=c99', '-Wall', '-Wextra', '-Werror', '-Wno-pointer-to-int-cast', '-I.',
                         'tests/crash/watch.c')
            subprocess.run([str(exe)], check=True)


class Console(unittest.TestCase):
    def test_gcc_compiles_the_screen_as_make_dc_does_and_says_nothing(self):
        gcc = SH_ELF / 'bin/sh-elf-gcc'
        if not gcc.is_file() or not (SH4ZAM / 'include/sh4zam').is_dir():
            raise unittest.SkipTest(f'no SH-4 GCC under {SH_ELF}, or no SH4ZAM at {SH4ZAM}: SH_ELF names a '
                                    'toolchain, and SH4ZAM its headers')
        flags = gcc_flags(SH_ELF)
        with tempfile.TemporaryDirectory() as scratch:
            for level in LEVELS:
                for source in CONSOLE:
                    with self.subTest(level=level, source=source):
                        built = subprocess.run([str(gcc), *flags, level, '-isystem', str(SH4ZAM / 'include'),
                                                *INCLUDES, '-c', '-o', str(Path(scratch) / 'crash.o'), source],
                                               cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                        self.assertEqual((built.returncode, built.stdout), (0, ''))


if __name__ == '__main__':
    unittest.main()
