"""Check the asm statements the port wrote for GCC: each is volatile, names
its registers, and names or clobbers memory, as its template needs and no
further, so that GCC schedules its own code around it.

    python3 tools/asms.py [--allow TABLE] [--all] FILE...

FILE is each C source and header to check, by its path from the root, where
a run starts, as make lint runs it on all of them, with --all to say so. A
statement is a GNU asm that names no declaration's symbol or register: an
asm that follows a declarator names one, where it has no qualifier and no
colon. SHC reads no GNU asm, so its own assembly holds no statement: a body
under a #pragma inline_asm, or a #pragma asm block. A statement belongs to
the function whose body holds it, or to the macro that defines it. One at
file scope belongs to neither. It is code of its own, with none of GCC's
around it, so the notes alone read it. One in a body whose function's name
the check can't read fails as another does, and no row answers it.

The check reads a file as make dc's GCC compiles it, where a guard decides
(PORTS.md#switches). It leaves out each group after the first of an #ifdef
NONMATCHING or an #ifdef DREAMCAST, and the first group of an #ifdef
__LP64__, which a host alone compiles, and no part of a statement and no
#pragma lies in a group it leaves out. It resolves no other conditional.
So it reads each group of an #if, an #ifndef or another #ifdef, by the
SH-4's rules, whichever of them GCC compiles.

A template is the instructions a statement writes, as its strings spell
them. A rule reads them one to a line or between ;s, less each comment,
label and directive, and takes %0 or %[name] for the register GCC picks for
an operand. This fails, naming each statement's path:line, on:

- macro: a statement that a macro supplies in part, which the check can't
  read: a name among its qualifiers or in its template, an operand without a
  constraint of its own, a clobber that is no string, or the keyword with no
  parenthesis after it, as it ends the text of a macro that stands for it. A
  # before a macro's parameter is such a part of a template. The other rules
  read the statement without that part. A conditional that the check doesn't
  resolve parts a statement too, where a directive of it lies between the
  keyword and the parenthesis that closes the statement. GCC takes one of
  its groups, which the check can't tell, so no row answers such a statement
  and the other rules don't read it: each group holds a statement whole;
- volatile: an asm with outputs that is volatile without cause, or has cause
  and is not. GCC keeps an asm for its outputs: it may drop one whose
  outputs nothing reads, merge two alike, and lift one out of a loop.
  volatile stops all three, and keeps the volatile asms in their order. The
  cause is state GCC can't see, which the template touches. That is XMTRX,
  the FPU's other bank and its mode: FTRV, FRCHG, FSCHG, XMTRX, an XF or XD
  register, or FPSCR. It is the processor's state: STC, LDC, SLEEP, TRAPA,
  RTE, or SR, VBR, GBR, SSR, SPC, SGR or DBR. It is the cache and the store
  queues: PREF, MOVCA.L, OCBI, OCBP or OCBWB. It is a lock's TAS.B, and a
  call by JSR, BSR or BSRF, whose callee does what GCC can't see. A MOVCA.L,
  or FSCHGs that come in pairs in a template without a branch, allow
  volatile and ask for none: a MOVCA.L claims a line that the asm's own
  stores fill, and the pairs leave the transfer size as they found it on the
  template's one path, so GCC loses nothing where it drops such an asm with
  its outputs. A PREF asks for volatile: at a store queue's address it sends
  the queue to memory, which GCC would drop with the asm, "memory" clobber
  and all. A row answers a PREF that asks the cache for a line ahead, and a
  pair that every path runs whole past a branch. A volatile asm that the operands rule names
  stands until its registers are named: volatile keeps GCC from dropping,
  merging or lifting its read, though it ties the read to nothing GCC's code
  writes there. An asm without outputs is volatile whether it says so or
  not, and so is an asm goto, so either may say so. The rule reads no
  operand's type. So it names a volatile asm that reads a hardware register
  through an operand, and a row answers it;
- operands: a template that names a register which no operand and no clobber
  of the statement names: R0 to R15 or SP, a float register as FRn, DRn or
  FVn, or FPUL, PR, MACH, MACL or the T bit; or that takes an operand in a
  register against its direction. GCC takes an asm to read its inputs and to
  change its outputs and its clobbers, and nothing else. So it may merge or
  move a read of a register the statement doesn't name, and it keeps its own
  values in one the template changes. It takes an input to come out as it
  went in, so the rule names one that the template writes, but where its
  constraint ties it to an output, as "0" or "[name]" does. The rule follows
  no value, so it names an input that the template puts back as it found it
  before it ends, as an @-rN undoes an @rN+, and a row answers it. It gives
  an output of = no value, so the rule names one that the template reads
  before it writes it, but where an input is tied to it. And it may put an
  output in an input's register, unless the output says &: one of = where it
  likes, and one of + where the input holds the value it does. It may base a
  memory operand's address on the output's register too. So the rule names
  an output that the template writes before it reads an input, or before it
  takes a memory operand. And it takes an output of = to be written, so the
  rule names one that the template writes nowhere, or past a branch alone,
  since the rule follows none, and a row answers one that every path writes.
  A branch's delay slot runs before it, but a BT's or a BF's, whose /s the
  check doesn't read. The rule reads an operand in a register that the
  template names bare, as %0 or %[name], or by the register the statement
  picks for it, and none that a constant gives. It reads %R0, %S0 and %T0
  too, which print a register of the operand's pair. A register variable
  names its register to the operand that takes it: after register void *sp
  __asm__("r15"), the input "r"(sp) is R15. The check takes an operand whose
  value is the variable's name alone, and the declaration of the name that
  is in scope at the statement by C's braces, where GCC compiles it: a plain
  declaration of the name nearer the statement hides the variable, as x in
  int n, x does. A declaration in a group of a conditional that the check
  doesn't resolve names its register to a statement in that group alone,
  with no directive of a conditional between them: GCC may take another
  group. A label on a declaration that doesn't say register names a symbol,
  and no register. A constraint of z names R0 too, one of w FR0, and one of
  y FPUL. A clobber names a register that the template writes before it
  reads it. One that it reads first holds what GCC's code left there, which
  the clobber doesn't name. An instruction reads each register that an
  operand but its last names or that an address names, and its last
  operand's too, but where it moves, loads, sets or converts a value into
  it. It writes its last operand's register, but where it compares, tests or
  multiplies, or a BSRF or a BRAF goes by it, and the register of an @rN+ or
  an @-rN. A FIPR writes the last float of its vector register alone. A
  template names what its instructions do too, though no operand of theirs
  names it: a multiply writes MACH and MACL, and a MAC adds to them, so it
  reads and then writes them. A call writes PR, and what its callee may
  change: under GCC's convention, R0 to R7, FR0 to FR11, FPUL, MACH, MACL
  and T. A row answers a call to a callee that keeps more, as a convention
  of its own may say. A BSR to a label of the template's own, as 1f, writes
  PR and T alone. An instruction that sets T, as CMP, TST, DT, a shift or
  SETT does, writes it, and an LDC to SR writes it with the rest of SR; BT,
  BF and MOVT read it, and ADDC, ROTCL and their like read and then write
  it. GCC keeps a comparison's T in place across an asm that names none. The
  rule reads the template in its order, and follows no branch. A DRn names
  its two FRn and an FVn its four, in a template as in a clobber. XMTRX and
  the volatile rule's other registers are no operand's and no clobber's to
  name, and this rule passes them. But GCC's code takes FPSCR as it left it,
  and the front bank's floats as its own. So the rule names a template that
  may leave FPSCR changed: one that runs an FSCHG an odd number of times, or
  where a branch may part its FSCHGs, or that loads FPSCR by an LDS. A row
  answers one that puts FPSCR back. And an FRCHG that may run alone, as an
  FSCHG may, leaves the other bank in the front one's place, so it writes
  each FRn, which an operand or a clobber names. A row answers what a
  statement can't name: a register read whatever it holds, as the R0 a
  MOVCA.L stores to claim a cache line; and PR, MACH, MACL or T, read in a
  volatile asm where GCC's own code left it. No operand gives a template T,
  so one that needs a comparison's T runs the comparison itself;
- memory: a "memory" clobber the template doesn't need, or memory the
  template reaches that the statement names neither by a memory operand nor
  by the clobber. The clobber tells GCC the asm may read and write memory
  that no operand names: GCC finishes its stores to memory the asm could
  reach before the asm, and reads that memory again after it. It orders
  GCC's code, and none of the processor's own loads and stores. A memory
  operand names what a template reads and writes through an operand's
  register, as @%0 or @(r0,%[in]), and GCC schedules the rest: "m"(*p) for
  what p points at, "=m"(*(float (*)[3])out) for three floats, and an array
  without a bound for a run whose length the caller gives. GCC reads an
  input and an output of +, and takes an output to be written, so what a
  template loads needs a memory input or an output of +, and what it stores
  a memory output: "m"(*p) names no store to *p. An instruction stores
  through an address that is its last operand, after another, as mov.l
  r0,@%0 does, but a MAC or a TST, and loads through any other; an AND.B, an
  OR.B or an XOR.B loads and stores through it. Which object a memory
  operand names is its author's to say: the check reads no C. A template
  reaches memory through its operands too where it takes a memory operand as
  %1, which GCC prints as the operand's address, and through a register
  variable's register: after register int *a __asm__("r4") and the input
  "r"(a), @r4 is an operand's. So the clobber fails on a template that
  reaches no memory, or reaches it through its operands alone. It stands
  where the template reaches memory no operand names: through a register no
  operand names, as @r1 or @(8,r15), or through GBR or PC, as @(4,gbr),
  whatever gives the 4; or by OCBI, OCBP or OCBWB, which drop a cache line
  or write it to the memory another address reads. A memory operand names
  such memory too, as its author takes it, as an input or an output as the
  template loads or stores it. An OCBP or an OCBWB loads, as GCC's stores
  must reach the line before it, and an OCBI stores, as the memory may read
  otherwise after it. The clobber alone names what the callee of a JSR, BSR
  or BSRF or the handler of a TRAPA does, what a lock's TAS.B guards, and
  what an interrupt's handler does once an LDC to SR changes the mask, or a
  SLEEP waits: the loads and stores that stay on their side. It alone names
  what a PREF does at a store queue's address too, which sends the queue to
  the address QACR gives, and a row answers a PREF that asks the cache for a
  line ahead. A template that reaches memory, through its operands or not,
  fails too where the statement names it neither way: GCC then moves its own
  loads and stores across the asm's. A JMP reaches no memory through the
  register it takes, nor a MOVA at the address it computes. An operand that
  the template names with a letter but R, S or T, as %O0, prints a constant,
  as an offset, and gives an address no base. A memory operand is one whose
  constraint holds m, o, V, < or >, or one of SH's memory constraints, an S
  and two letters more. One that names what the template reaches through a
  register allows memory alone, as rm doesn't: GCC may give rm a register in
  the object's place, and then takes the asm to load or store none of the
  object, and stores an output's register to it after the asm. A memory
  operand that the template takes as %1 names what it reaches there, and GCC
  reads its direction from its constraint: an input or an output of + for a
  load, and an output for a store. SH's other constraints of three letters,
  as Jmb or Pso, give a constant or a scratch register, and their letters
  count for none. A template with no instruction is a barrier, the clobber
  is its whole use, and the rule passes it. The rule follows no value from
  one register to another: a clobber stands on a template that copies an
  operand's register and loads through the copy;
- a line of TABLE that is no row, a row that repeats another, and a row
  that answers nothing: one of a file the run reads that no statement of
  the file needs, and one that names no file. A run given some of the
  files passes over a row of a file it isn't given, where that file is. A
  run with --all is given every file a row may name, so a row of any other
  file answers nothing.

It prints a note, and fails on none, for:

- registers: a clobber list that names more than FLOATS float registers,
  each once, where FRn is one, DRn two and FVn four. GCC can't pick a
  vector register's floats: FIPR and FTRV read FV0, FV4, FV8 or FV12
  whole. One FIPR reads two of them, and so do two FTRVs that run by
  turns. That is 8 floats, which FLOATS is. A list past it names a third
  vector register's worth, and GCC can keep no value of its own in any of
  them across a copy of the asm;
- shuffle: a template that runs a FIPR, in which the moves outnumber the
  other instructions by more than RATIO to one. A move loads, stores or
  copies a value, or sets a constant: MOV, FMOV, FLDI0, FLDI1, FLDS, FSTS,
  LDS or STS. A vector register holds 4 floats, which RATIO is. So such a
  template moves more than a vector register's worth for each instruction
  that computes: it brings a FIPR its floats from where they lay.

TABLE, config/asms.txt unless --allow names another, holds the exceptions. A
row is PATH FUNCTION RULE REASON: a file as its path from the root, a
function or macro of it, one of the six rules above by its name, and the
rest of the line, which says in plain words why the statement stands. A row
answers each statement of FUNCTION in PATH that RULE names, a failure or a
note, but one that a conditional parts, and nothing else silences one. A #
starts a comment. A run with an empty TABLE names every statement a rule
does.
"""

import argparse
import os
import re
from collections import namedtuple

from csource import GCC, KEYWORDS, LATER, OPENING, code, compiled, parse

# a tree keeps fail() and content() in tools/tool.py, or in tools/config.py where it has no such module
try:
    from tool import content, fail
except ImportError:
    from config import content, fail

# the table of exceptions a run reads unless --allow names another
ALLOWED = 'config/asms.txt'
# the rules a statement fails, and those a statement earns a note by, each in the order a run gives them
FAILURES = ('macro', 'volatile', 'operands', 'memory')
NOTES = ('registers', 'shuffle')
# the float registers a clobber list may name before the registers rule notes it: two vector registers' floats
FLOATS = 8
# the moves a template may run for each other instruction before the shuffle rule notes it: a vector register's
# floats
RATIO = 4

# the keyword that opens an asm, and the qualifiers GCC takes after it, volatile's spellings first
ASM = ('__asm__', '__asm', 'asm')
VOLATILE = ('volatile', '__volatile__', '__volatile')
QUALIFIERS = (*VOLATILE, 'inline', '__inline__', '__inline', 'goto')
# the parts of a statement that a macro can supply, in a statement's order: all of it past its keyword, a
# qualifier, some of its template, an operand's constraint, and a clobber
PARTS = ('statement', 'qualifiers', 'template', 'operands', 'clobbers')
# what a statement's unread holds where a conditional that the check doesn't resolve parts it
PARTED = 'conditional'
# the keywords whose parentheses, in a function's head, hold no name of the function's: an attribute's, and an asm
# label's
ATTRIBUTES = ('__attribute__', '__attribute', *ASM)
# the keywords whose parentheses a statement can follow, where an asm after a declarator's names its symbol
CONTROLS = ('if', 'while', 'for', 'switch')
# the keywords a statement can follow, where an asm after any other name is that declarator's
OPENERS = ('else', 'do')
BRACKETS = {'(': 1, '[': 1, '{': 1, ')': -1, ']': -1, '}': -1}
# what a template takes for each escape a string spells, by the character after the backslash, where it isn't
# that character. an escape by number, octal or hexadecimal, gives the character of that number
ESCAPES = {'n': '\n', 't': '\t', 'r': '\r'}
ESCAPE = re.compile(r'\\([0-7]{1,3}|x[0-9A-Fa-f]+|.)', re.S)
# a raw string, as GCC reads one in GNU C: its prefix, its delimiter and its text
RAW = re.compile(r'(?:u8|[uUL])?R"([^()\\\s]{0,16})\((.*)\)\1"', re.S)

# an assembler's comment in a template: between its marks, or from a ! to the line's end
COMMENT = re.compile(r'/\*.*?\*/|![^\n]*', re.S)
# the labels before an instruction, where %= gives a label the number GCC gives the asm
LABELS = re.compile(r'\s*(?:(?:[\w.$]|%=)+:\s*)*')
# an operand of the statement, as its template names one, with the letter that picks its form, if any
OPERAND = re.compile(r'%[A-Za-z]?(?:\d+|\[\w+\])')
# the instructions whose state GCC can't see, each by its mnemonic without its size: XMTRX and the FPU's mode, the
# processor's state, the cache and the store queues, a lock, and a call
BANK = ('ftrv', 'frchg', 'fschg')
SYSTEM = ('stc', 'ldc', 'sleep', 'trapa', 'rte')
CACHE = ('pref', 'movca', 'ocbi', 'ocbp', 'ocbwb')
LOCK = ('tas',)
CALLS = ('jsr', 'bsr', 'bsrf')
UNSEEN = (*BANK, *SYSTEM, *CACHE, *LOCK, *CALLS)
# those of them that leave GCC nothing to mistake where it drops an asm with its outputs, or merges two alike: a
# MOVCA.L that claims a line the asm's own stores fill. a PREF may send a store queue, which must go
SPARED = ('movca',)
# the instructions that may go elsewhere than the next, past which the check can't tell which FSCHGs run
BRANCHES = ('bt', 'bf', 'bra', 'braf', 'jmp', 'rts', 'rte')
# a register whose state GCC can't see, as a template names one
HIDDEN = re.compile(r'(?<![\w$])(?:xmtrx|x[df]\d+|fpscr|sr|vbr|gbr|ssr|spc|sgr|dbr)(?!\w)', re.I)
# a register that an operand or a clobber can name, as a template names one: a general register, a float register
# by each of its names, FPUL, PR, MACH or MACL
NAMED = re.compile(r'(?<![\w$.])(?:r1[0-5]|r\d|sp|fr1[0-5]|fr\d|dr1[0-4]|dr\d|fv(?:12|[048])|fpul|pr|mach|macl)'
                   r'(?![\w$.])', re.I)
# the instructions by which a template reaches memory that only a "memory" clobber names: a call's callee, a
# trap's handler, a lock's TAS.B, which guards memory no operand names, and a PREF, which may send a store queue to
# the address QACR gives. an LDC to SR is one too, by the interrupts' handlers that a change of the mask lets run,
# and a SLEEP, by the handler of the interrupt it waits for
CLOBBERED = (*CALLS, 'trapa', *LOCK, 'pref', 'sleep')
# those by which it reaches memory no operand names, besides its own loads and stores, each with what it does to
# the memory, as a memory operand names it: those that part a cache line from its memory. an OCBP and an OCBWB
# write the line back, so GCC's stores must reach it first, and an OCBI drops it, so the memory may read otherwise
# after. MOVCA.L is none: an operand names the line it claims
REACH = {'ocbi': ('stores',), 'ocbp': ('loads',), 'ocbwb': ('loads',)}
# the instructions that load through an address after another operand, where others store: a MAC and a TST.B; and
# those that load and store through it: an AND.B, an OR.B and an XOR.B
LOADING = ('mac', 'tst')
CHANGING = ('and', 'or', 'xor')
# the instructions that take an address and reach no memory there: a jump takes its target, and a MOVA computes
# the address
ADDRESSED = ('jmp', 'mova')
# an operand of the statement as its template names it to print a register: bare, or with R, S or T, which print
# a register of the pair that holds a value of two words. another letter prints it as a constant or an address
BARE = re.compile(r'%[RST]?(?:\d+|\[\w+\])')
# the registers an address can be based on that no operand can name: GBR and PC
BASES = re.compile(r'(?<![\w$.])(?:gbr|pc)(?![\w$.])', re.I)
# the letters of a constraint that make its operand memory
MEMORY = 'moV<>'
# the letters that open SH's constraints of three letters: B, C, I, J, K and P give a scratch register or a
# constant, and S memory
LONG = 'BCIJKPS'
SH_MEMORY = 'S'
# the letters of a constraint that pick one register, each with the register it picks
FIXED = {'z': 'r0', 'w': 'fr0', 'y': 'fpul'}
# the marks of a constraint that say how an operand is used, not where it lies
MODIFIERS = '=+&%'
# the letters of a constraint, and those that open SH's of three letters, that give a constant, which no register
# holds
CONSTANTS = 'inEFGHsIJKP'
# the instructions that move a value and compute none
MOVES = ('mov', 'fmov', 'fldi0', 'fldi1', 'flds', 'fsts', 'lds', 'sts')
# the instructions that write their last operand and read none of it: they move, load, set or convert a value
SETS = ('mov', 'fmov', 'mova', 'movt', 'exts', 'extu', 'swap', 'not', 'neg', 'negc', 'lds', 'ldc', 'sts', 'stc',
        'fldi0', 'fldi1', 'flds', 'fsts', 'float', 'ftrc', 'fsca', 'fcnvsd', 'fcnvds')
# the instructions that read their last operand and write none of it: a compare or a test sets T, a multiply MACH
# and MACL, and a BSRF or a BRAF goes by it
READING = ('cmp', 'fcmp', 'tst', 'mul', 'muls', 'mulu', 'dmuls', 'dmulu', 'mac', 'bsrf', 'braf')
# the instructions that set the T bit, and those that take it: a compare's, a test's, a shift's or a step's
# result, a carry, and a call's, whose callee may change it
SETS_T = ('cmp', 'fcmp', 'tst', 'tas', 'dt', 'div0s', 'div0u', 'div1', 'addc', 'addv', 'subc', 'subv', 'negc', 'rotl',
          'rotr', 'rotcl', 'rotcr', 'shal', 'shar', 'shll', 'shlr', 'sett', 'clrt', 'jsr', 'bsr', 'bsrf')
TAKES_T = ('bt', 'bf', 'movt', 'addc', 'subc', 'negc', 'rotcl', 'rotcr', 'div1')
# the registers that GCC's calling convention lets a callee change, but T, which SETS_T gives
CALLED = (*(f'r{number}' for number in range(8)), *(f'fr{number}' for number in range(12)), 'fpul', 'mach', 'macl')
# the registers an instruction writes that no operand of its names: a multiply's MACH and MACL, a MAC's, and a
# call's PR and what its callee may change, and T. and those it reads: a MAC adds to MACH and MACL
IMPLIED = {'mul': ('macl',), 'muls': ('macl',), 'mulu': ('macl',), 'dmuls': ('mach', 'macl'),
           'dmulu': ('mach', 'macl'), 'clrmac': ('mach', 'macl'), 'mac': ('mach', 'macl'), 'jsr': ('pr', *CALLED),
           'bsr': ('pr', *CALLED), 'bsrf': ('pr', *CALLED)}
# a label of the template's own, by its number, which a BSR may take: what it runs there is the template's
LOCAL = re.compile(r'\d+[bf]')
IMPLIED_READS = {'mac': ('mach', 'macl')}
# the keywords that a plain declaration's type may hold before the name it declares. A name no keyword is takes a
# type's place too, as a typedef's or a tag's
TYPES = {'auto', 'char', 'const', 'double', 'enum', 'extern', 'float', 'int', 'long', 'register', 'short', 'signed',
         'static', 'struct', 'union', 'unsigned', 'void', 'volatile'}
# what a plain declaration's name stands before, and what its type stands after
DECLARED = (';', '=', ',', '[', ')')
OPENED = (';', '{', '}', '(', ',')
# the floats of the bank that GCC's code names, which an FRCHG swaps for the other bank's
FRONT = tuple(f'fr{number}' for number in range(16))
# a float register, as a clobber, a template or a register variable names one: its kind and its number. And the
# floats each kind holds
FLOAT = re.compile(r'(fr|dr|fv)(\d+)', re.I)
HELD = {'fr': 1, 'dr': 2, 'fv': 4}


class Asm(namedtuple('Asm', 'line name volatile goto template outputs inputs names clobbers bound unread')):
    """An asm statement: the line its keyword is on, counting from 1; the function or macro it belongs to, None at
    file scope, or '' in braces whose function's name the check can't read; whether it says it is volatile, and
    whether it is an asm goto; its template, each string of it as GCC reads it, and nothing for what a macro puts
    between them; its outputs' and its inputs' constraints, in order, each '' where no string of the operand's own
    gives it; the name in brackets of each of its outputs and then its inputs, or ''; its clobbers; the register
    that each operand's register variable names, in the same order, or '' where the operand takes none; and each
    of PARTS that a macro supplies, in their order, then PARTED where a conditional that the check doesn't resolve
    parts it."""


class Hit(namedtuple('Hit', 'path line name rule text answered', defaults=(True,))):
    """A statement a rule names: its file as the run was given it, its line, the function or macro it belongs to,
    the rule, what the rule says of it, and whether a row may answer it."""


class Row(namedtuple('Row', 'line path name rule')):
    """A row of the table of exceptions: its line, counting from 1, and its fields before the reason."""


def spelled(literal):
    """The text that a string literal gives a template, where literal is the string as C spells it."""
    raw = RAW.fullmatch(literal)
    if raw:
        return raw[2]

    def escaped(escape):
        spelling = escape[1]
        if spelling[0] in '01234567':
            return chr(int(spelling, 8))
        if spelling[0] == 'x' and len(spelling) > 1:
            return chr(int(spelling[1:], 16))
        return ESCAPES.get(spelling, spelling)
    return ESCAPE.sub(escaped, literal[literal.index('"') + 1:-1])


def closing(tokens, at):
    """The index of the bracket that closes the one at tokens[at], or the number of tokens where none does."""
    depth = 0
    for index in range(at, len(tokens)):
        depth += BRACKETS.get(tokens[index].text, 0)
        if not depth:
            return index
    return len(tokens)


def opening(tokens, at):
    """The index of the bracket that the one at tokens[at] closes, or -1 where it closes none."""
    depth = 0
    for index in range(at, -1, -1):
        depth += BRACKETS.get(tokens[index].text, 0)
        if not depth:
            return index
    return -1


def parts(tokens, separator):
    """tokens split at each separator among them that lies inside no bracket of theirs."""
    found, depth = [[]], 0
    for token in tokens:
        depth += BRACKETS.get(token.text, 0)
        if token.text == separator and not depth:
            found.append([])
        else:
            found[-1].append(token)
    return found


def label(tokens, at, first):
    """Whether the asm at tokens[at], which takes no qualifier, names a declaration's symbol or register: it
    follows a declarator's name, ] or ), where a statement follows none. first is the index of the first token a
    statement can open at."""
    if at == first:
        return False
    before = tokens[at - 1]
    if before.text == ')':
        opened = opening(tokens, at - 1)
        return opened < 1 or tokens[opened - 1].text not in CONTROLS
    return before.text == ']' or (before.kind == 'name' and before.text not in OPENERS)


def registered(tokens, at, first):
    """Whether the declaration that tokens[at], a declarator's name, is of says register, among C's tokens without
    comments, outside the brackets of an earlier declarator. first is the index of the first token a statement can
    open at."""
    depth = 0
    for before in range(at - 1, first - 1, -1):
        text = tokens[before].text
        if text in (')', ']'):
            depth += 1
        elif text in ('(', '['):
            if not depth:
                return False
            depth -= 1
        elif not depth and text in (';', '{', '}'):
            return False
        elif not depth and text == 'register':
            return True
    return False


def variables(tokens, first):
    """Each register variable that tokens declare, a run of C's tokens without comments, as (the index of the
    token of its name, its register as its asm label spells it, in strings that may part it), in order: a
    declarator that an asm label follows, in a declaration that says register. Another's label names a symbol.
    first is the index of the first token a statement can open at."""
    found = []
    for at in range(first + 1, len(tokens) - 3):
        if (tokens[at].text in ASM and tokens[at - 1].kind == 'name' and tokens[at + 1].text == '('
                and label(tokens, at, first) and registered(tokens, at - 1, first)):
            end = at + 2
            while end < len(tokens) and tokens[end].kind == 'string':
                end += 1
            if at + 2 < end < len(tokens) and tokens[end].text == ')':
                found.append((at - 1, ''.join(spelled(token.text) for token in tokens[at + 2:end])))
    return found


def nesting(tokens, directives):
    """The braces among tokens, a run of C's tokens without comments: for each token, the index of the opening
    brace that holds it, innermost, or None outside each; and for each opening brace's index, the index of the
    brace that closes it, or the number of tokens where none does. directives are those of the text the tokens are
    of. Each later group of a conditional opens with the braces open at its #if, and after its #endif the braces
    stand as its first group left them."""
    inner, closes, stack, groups, at = [], {}, [], [], 0
    for index, token in enumerate(tokens):
        while at < len(directives) and directives[at].start < token.start:
            directive = directives[at]
            at += 1
            if directive.name in OPENING:
                groups.append([list(stack), None])
            elif directive.name in LATER and groups:
                if groups[-1][1] is None:
                    groups[-1][1] = list(stack)
                stack = list(groups[-1][0])
            elif directive.name == 'endif' and groups:
                left = groups.pop()[1]
                stack = stack if left is None else left
        inner.append(stack[-1] if stack else None)
        if token.text == '{':
            stack.append(index)
            closes[index] = len(tokens)
        elif token.text == '}' and stack:
            closes[stack.pop()] = index
    return inner, closes


def declares(tokens, at, first):
    """Whether tokens[at], a name, is the one a plain declaration declares: one of DECLARED follows it, and a type
    before it, names and *s, follows one of OPENED or opens the run at first; or a comma and *s alone come before
    it, as a later declarator's. The check can't tell that from a call's argument, but such a name's scope is the
    call's parentheses, by extent()."""
    if at + 1 < len(tokens) and tokens[at + 1].text not in DECLARED:
        return False
    before = at - 1
    while before >= first and (tokens[before].text == '*' or tokens[before].text in ('const', 'volatile')):
        before -= 1
    typed = before
    while before >= first and tokens[before].kind == 'name' and (tokens[before].text not in KEYWORDS
                                                                  or tokens[before].text in TYPES):
        before -= 1
    if before == typed:
        return before >= first and tokens[before].text == ','
    return before < first or tokens[before].text in OPENED


def extent(tokens, at, inner, closes):
    """Where the scope of the name that tokens[at] declares ends, as an offset in the text: at the brace that
    closes the braces that hold it, or past the text at file scope. A parameter's scope is the body that follows
    its parentheses, or the parentheses where no body follows. inner and closes are nesting()'s."""
    opened, depth, before = inner[at], 0, at - 1
    while before > (-1 if opened is None else opened):
        if tokens[before].text == ')':
            depth += 1
        elif tokens[before].text == '(':
            if not depth:
                break
            depth -= 1
        before -= 1
    else:
        return tokens[closes[opened]].start if opened is not None and closes[opened] < len(tokens) else float('inf')
    shut = closing(tokens, before)
    after = shut + 1
    while after + 1 < len(tokens) and tokens[after].text in ATTRIBUTES and tokens[after + 1].text == '(':
        after = closing(tokens, after + 1) + 1
    if after < len(tokens) and tokens[after].text == '{':
        return tokens[closes[after]].start if closes[after] < len(tokens) else float('inf')
    return tokens[shut].start if shut < len(tokens) else float('inf')


def held(tokens, first, directives, taken):
    """A function that gives the register of the register variable a token names, or None where it names none:
    that of the declaration of its name among tokens, a run of C's tokens without comments, that is in scope at
    the token and nearest above it, where no plain declaration of the name is nearer. first is the index of the
    first token a statement can open at, and directives are those of the text the tokens are of. A declaration on
    a line that taken, compiled()'s, gives as False is none, and one on a line it gives as None names its register
    to no token past a conditional's directive."""
    registers = dict(variables(tokens, first))
    names = {tokens[at].text for at in registers}
    if not names:
        return lambda token: None
    inner, closes = nesting(tokens, directives)
    # where each conditional's directive lies: GCC may take another group past it
    parting = [directive.start for directive in directives if directive.name in (*OPENING, *LATER, 'endif')]
    declared = [(tokens[at].text, tokens[at].start, extent(tokens, at, inner, closes), registers.get(at),
                 taken[tokens[at].line - 1] is None)
                for at in range(first, len(tokens))
                if tokens[at].text in names and tokens[at].kind == 'name' and taken[tokens[at].line - 1] is not False
                and (at in registers or declares(tokens, at, first))]

    def register(token):
        found = [each for each in declared if each[0] == token.text and each[1] < token.start < each[2]]
        if not found:
            return None
        _, start, _, named, unresolved = max(found, key=lambda each: each[1])
        return None if unresolved and any(start < at < token.start for at in parting) else named
    return register


def constraint(operand):
    """The constraint of operand, the tokens of one of an asm's outputs or inputs: its strings before the
    parenthesis that opens its value, past the name it has in brackets. None where no string is there, or a token
    that is no string, which a macro supplies."""
    at = closing(operand, 0) + 1 if operand[0].text == '[' else 0
    value = next((index for index in range(at, len(operand)) if operand[index].text == '('), len(operand))
    if value in (at, len(operand)) or any(token.kind != 'string' for token in operand[at:value]):
        return None
    return ''.join(spelled(token.text) for token in operand[at:value])


def value(operand):
    """The token of the variable that operand's value is, the tokens of one of an asm's outputs or inputs, or None
    where its value is more than a name: the lone token in the parentheses that end it, inside any more that hold
    it alone, as (y) is y."""
    opened = opening(operand, len(operand) - 1) if operand[-1].text == ')' else -1
    inside = operand[opened + 1:-1]
    while len(inside) > 2 and inside[0].text == '(' and closing(inside, 0) == len(inside) - 1:
        inside = inside[1:-1]
    return inside[0] if opened > 0 and len(inside) == 1 and inside[0].kind == 'name' else None


def read(tokens, first, named, register, parting=()):
    """Each asm statement among tokens, a run of C's tokens without comments, in order. first is the index of the
    first token a statement can open at. named gives the function or macro that a statement belongs to, from the
    token of its keyword. register gives the register of the register variable that a token names, or None.
    parting is where each conditional directive lies that the check doesn't resolve, as an offset in the text."""
    found = []
    for at in range(first, len(tokens)):
        if tokens[at].kind != 'name' or tokens[at].text not in ASM:
            continue
        # a name between the keyword and its parenthesis that is no qualifier is a macro's
        opened = at + 1
        while opened < len(tokens) and tokens[opened].kind == 'name' and tokens[opened].text not in ASM:
            opened += 1
        qualifiers = [token.text for token in tokens[at + 1:opened]]
        volatile, goto = any(text in VOLATILE for text in qualifiers), 'goto' in qualifiers
        unread = {'qualifiers'} if any(text not in QUALIFIERS for text in qualifiers) else set()
        if opened == len(tokens) or tokens[opened].text != '(':
            # the keyword alone, as the text of a macro that stands for it ends
            found.append(Asm(tokens[at].line, named(tokens[at]), volatile, goto, '', (), (), (), (), (),
                             ('statement',)))
            continue
        shut = closing(tokens, opened)
        inside = tokens[opened + 1:shut]
        template, *lists = parts(inside, ':')
        # an asm label takes no qualifier, and its parentheses hold its name alone
        if not inside or (not qualifiers and not lists and label(tokens, at, first)):
            continue
        end = tokens[shut].start if shut < len(tokens) else float('inf')
        if any(tokens[at].start < start < end for start in parting):
            unread.add(PARTED)
        if not template or any(token.kind != 'string' for token in template):
            unread.add('template')
        # its outputs, its inputs and its clobbers, each as its tokens
        outputs, inputs, clobbers = ([each for each in parts(listed, ',') if each]
                                     for listed in [*lists, [], [], []][:3])
        constraints = [[constraint(operand) for operand in listed] for listed in (outputs, inputs)]
        if any(given is None for listed in constraints for given in listed):
            unread.add('operands')
        if any(token.kind != 'string' for clobber in clobbers for token in clobber):
            unread.add('clobbers')
        bound = [(register(token) if token else None) or '' for token in map(value, outputs + inputs)]
        names = tuple(operand[1].text if operand[0].text == '[' and len(operand) > 1 else ''
                      for operand in outputs + inputs)
        found.append(Asm(tokens[at].line, named(tokens[at]), volatile, goto,
                         ''.join(spelled(token.text) for token in template if token.kind == 'string'),
                         *(tuple(given or '' for given in listed) for listed in constraints), names,
                         tuple(filter(None, (''.join(spelled(token.text) for token in clobber if token.kind == 'string')
                                             for clobber in clobbers))),
                         tuple(bound), tuple(part for part in (*PARTS, PARTED) if part in unread)))
    return found


def function(head):
    """The name of the function that head declares, the tokens of the head of a function's block: of the names a (
    follows, but a keyword, outside the parentheses of an attribute or of an asm label, the last of those inside the
    fewest parentheses, since a macro's call before the declarator may give the function's type. None where it gives
    none."""
    kept, at = [], 0
    while at < len(head):
        if head[at].text in ATTRIBUTES and at + 1 < len(head) and head[at + 1].text == '(':
            at = closing(head, at + 1) + 1
        else:
            kept.append(head[at])
            at += 1
    # each such name, with the parentheses it lies in
    found, depth = [], 0
    for token, after in zip(kept, kept[1:]):
        if token.kind == 'name' and token.text not in KEYWORDS and after.text == '(':
            found.append((depth, token.text))
        depth += BRACKETS.get(token.text, 0)
    return min(reversed(found), key=lambda each: each[0])[1] if found else None


def assembly(directives, bodies, end, taken):
    """Where SHC's own assembly lies in a C text that ends at end, as (start, end) of each run: the lines of each
    #pragma asm block, and the body of the first function below each #pragma inline_asm. directives are the
    text's, and bodies each of its functions' braces, as (start, end, name). A #pragma on a line that taken,
    compiled()'s, gives as False is none."""
    found, opened = [], None
    for directive in directives:
        word = (directive.words[0].text if directive.name == 'pragma' and directive.words
                and taken[directive.line - 1] is not False else None)
        if word == 'asm' and opened is None:
            opened = directive.end
        elif word == 'endasm' and opened is not None:
            found.append((opened, directive.start))
            opened = None
        elif word == 'inline_asm':
            found += [body[:2] for body in bodies if body[0] > directive.end][:1]
    return found + ([(opened, end)] if opened is not None else [])


def statements(text):
    """Each asm statement in text, C as code() gives it for GCC, that lies where make dc's GCC compiles, as far as
    compiled() tells, by its line."""
    source = parse(text)
    # each function's braces, by where they lie in text, with its name
    bodies = [(block.opening.start, block.closing.start if block.closing else len(text),
               function(block.head) or block.name) for block in source.blocks if block.name is not None]
    taken = compiled(text.split('\n'))
    skipped = assembly(source.directives, bodies, len(text), taken)
    # a group that GCC skips is no part of a statement
    tokens = [token for token in source.tokens if token.kind != 'comment' and taken[token.line - 1] is not False
              and not any(start <= token.start < end for start, end in skipped)]
    parting = [directive.start for directive in source.directives
               if directive.name in (*OPENING, *LATER, 'endif') and taken[directive.line - 1] is None]
    found, outside, at = [], [], 0
    for directive in source.directives:
        while at < len(tokens) and tokens[at].start < directive.end:
            if tokens[at].start < directive.start:
                outside.append(tokens[at])
            at += 1
        if directive.name == 'define' and directive.words:
            words = list(directive.words)
            # a function-like macro's parameters open right after its name
            listed = len(words) > 1 and words[1].text == '(' and words[1].start == words[0].end
            first = closing(words, 1) + 1 if listed else 1
            found += read(words, first, lambda token, name=words[0].text: name, held(words, first, (), taken))
    outside += tokens[at:]
    # each pair of braces at file scope, a function's or not
    braces = [(block.opening.start, block.closing.start if block.closing else len(text)) for block in source.blocks]

    def named(token):
        # '' in braces that no function's name is read from
        scope = next((each for each in braces if each[0] < token.start < each[1]), None)
        return next((name for start, end, name in bodies if start < token.start < end), scope and '')
    found += read(outside, 0, named, held(outside, 0, source.directives, taken), parting)
    return sorted((each for each in found if taken[each.line - 1] is not False), key=lambda each: each.line)


def instructions(template):
    """Each instruction of template, as (mnemonic, operands): its mnemonic in lower case, without its size or its
    delay slot's mark, and each operand's text. A directive is none."""
    found = []
    for line in re.split('[\n;]', COMMENT.sub('', template)):
        line = line[LABELS.match(line).end():].strip()
        if not line or line.startswith('.'):
            continue
        mnemonic, *rest = line.split(None, 1)
        operands, depth = [''], 0
        for character in ''.join(rest):
            depth += BRACKETS.get(character, 0)
            if character == ',' and not depth:
                operands.append('')
            else:
                operands[-1] += character
        found.append((re.split('[./]', mnemonic.lower())[0], [operand.strip() for operand in operands]))
    return found


def unseen(template, spared=()):
    """Whether template touches state GCC can't see, as the volatile rule gives it, by more than the instructions
    spared name."""
    return any((mnemonic in UNSEEN and mnemonic not in spared)
               or any(HIDDEN.search(OPERAND.sub('', operand)) for operand in operands)
               for mnemonic, operands in instructions(template))


def unpaired(template, mnemonic):
    """Whether template may run mnemonic, a toggle of FPSCR's as FSCHG or FRCHG is, an odd number of times: it runs
    it so, or takes a branch, past which the check can't tell which run."""
    mnemonics = [each for each, _ in instructions(template)]
    return mnemonics.count(mnemonic) % 2 == 1 or (mnemonic in mnemonics
                                                  and any(each in BRANCHES for each in mnemonics))


def sparing(template):
    """The instructions of UNSEEN that ask no volatile of template: SPARED's, and FSCHG where template runs it an
    even number of times and takes no branch, so that it leaves the transfer size as it found it."""
    return SPARED if unpaired(template, 'fschg') else (*SPARED, 'fschg')


def units(constraint):
    """The constraints that constraint, a string of them, holds, in order: each a letter or a mark, or one of SH's
    constraints of three letters, which a letter of LONG opens. An output's name in brackets, which ties an input to
    it, holds none."""
    found, at, constraint = [], 0, re.sub(r'\[\w*\]', '', constraint)
    while at < len(constraint):
        width = 3 if constraint[at] in LONG else 1
        found.append(constraint[at:at + width])
        at += width
    return found


def memory(constraint, alone=False):
    """Whether constraint makes its operand memory, as the memory rule gives it: where it allows memory, or where it
    allows memory alone."""
    found = [unit in MEMORY if len(unit) == 1 else unit[0] in SH_MEMORY for unit in units(constraint)
             if unit not in MODIFIERS]
    return bool(found) and all(found) if alone else any(found)


def fixed(constraint):
    """The register that constraint picks for its operand where it allows one alone, as FIXED gives it, or None."""
    letters = {unit for unit in units(constraint) if unit not in MODIFIERS}
    return FIXED[letters.pop()] if len(letters) == 1 and next(iter(letters)) in FIXED else None


def place(each, operand):
    """The index among the outputs and then the inputs of each, an Asm, of the operand that operand, an operand of an
    instruction of its template, takes as %0 or %[name], with a letter or without, or None where it takes none."""
    taken = OPERAND.fullmatch(operand.strip())
    if not taken:
        return None
    named = re.search(r'\[(\w+)\]|(\d+)', taken[0])
    if named[1] is not None:
        return each.names.index(named[1]) if named[1] in each.names else None
    return int(named[2]) if int(named[2]) < len(each.outputs) + len(each.inputs) else None


def given(each, operand):
    """The constraint of the operand of each, an Asm, that operand, an operand of an instruction of its template,
    takes as %0 or %[name], or None where it takes none. %l0 takes an asm goto's label."""
    at = place(each, operand)
    return None if at is None or operand.strip()[1] == 'l' else (*each.outputs, *each.inputs)[at]


def tied(each, constraint):
    """The index of the output of each, an Asm, that constraint, an input's, ties its operand to, by the output's
    number or its name, or None: the input then lies in the output's register."""
    tie = re.fullmatch(r'(\d+)|\[(\w+)\]', constraint.strip(MODIFIERS))
    if not tie:
        return None
    at = int(tie[1]) if tie[1] else each.names.index(tie[2]) if tie[2] in each.names else None
    return at if at is not None and at < len(each.outputs) else None


def homes(each):
    """The registers that each operand of each, an Asm, lies in where the statement picks them, as spread() spells
    them, in the order of its outputs and then its inputs: a register variable's, or one a constraint picks."""
    return [set(spread(variable or fixed(constraint))) if variable or fixed(constraint) else set()
            for variable, constraint in zip(each.bound, (*each.outputs, *each.inputs))]


def bound(each):
    """The registers that the operands of each name, an Asm, as spread() spells them: by register variables, and
    by the constraints that pick one register."""
    return set().union(*homes(each))


def way(each, operand, held):
    """How operand, an operand of an instruction of the template of each, an Asm, reaches memory: 'unnamed' as an
    address whose register no operand of each names, or GBR or PC; 'operands' as an address through an operand's
    register, which the template names bare or held, bound()'s, holds where a register variable gives it, or as a
    memory operand that GCC prints; else None."""
    if '@' not in operand:
        return 'operands' if memory(given(each, operand) or '') else None
    text = OPERAND.sub('', operand)
    if BASES.search(text):
        return 'unnamed'
    if BARE.search(operand) or any(register in held for found in NAMED.findall(text) for register in spread(found)):
        return 'operands'
    return 'unnamed'


def reach(each):
    """How the template of each, an Asm, reaches memory, as the memory rule gives it: as (how, ways, printed). how is
    'clobbered' where it reaches memory that the clobber alone names; else 'unnamed' where it reaches memory that no
    operand names; else 'operands' where it loads or stores through its operands; else None. ways holds 'loads' and
    'stores' for each that the template does through an address, or by an instruction of REACH. printed holds, for
    each memory operand that the template takes, which GCC prints, (the operand as the template names it, its index,
    'loads' or 'stores'), in the template's order."""
    hows, ways, printed, held = [None], set(), [], bound(each)
    for mnemonic, operands in instructions(each.template):
        if mnemonic in CLOBBERED or (mnemonic == 'ldc' and operands[-1].strip().lower() == 'sr'):
            hows.append('clobbered')
        elif mnemonic in REACH:
            hows.append('unnamed')
            ways |= set(REACH[mnemonic])
        elif mnemonic not in ADDRESSED:
            for at, operand in enumerate(operands):
                found = way(each, operand, held)
                hows.append(found)
                # an address that is its instruction's last operand, after another, is a store's, as LOADING and
                # CHANGING allow
                last = at and at == len(operands) - 1
                done = ((({'loads', 'stores'} if mnemonic in CHANGING else {'loads'} if mnemonic in LOADING else
                          {'stores'}) if last else {'loads'}) if found else set())
                if '@' in operand:
                    ways |= done
                else:
                    printed += [(operand.strip(), place(each, operand), kind) for kind in sorted(done)]
    return max(hows, key=(None, 'operands', 'unnamed', 'clobbered').index), ways, printed


def spread(register):
    """The registers that register names, as a template, a clobber or a register variable spells it, in lower
    case: the FRn of each float of a DRn or an FVn, R15 for SP, and else itself."""
    register = register.lower().lstrip('%#')
    wide = FLOAT.fullmatch(register)
    if wide:
        return [f'fr{int(wide[2]) + lane}' for lane in range(HELD[wide[1]])]
    return ['r15' if register == 'sp' else register]


def accesses(mnemonic, operands):
    """The registers that an instruction reads and those it writes, as the operands rule gives them, each as
    spread() spells it, and each operand of the statement that it names by its register, as %0, %[name] or %R0:
    by mnemonic, as instructions() gives it, and its operands."""
    reads = [*IMPLIED_READS.get(mnemonic, ()), *(['t'] if mnemonic in TAKES_T else [])]
    implied = ('pr',) if mnemonic == 'bsr' and LOCAL.fullmatch(operands[0].strip()) else IMPLIED.get(mnemonic, ())
    writes = [*implied, *(['t'] if mnemonic in SETS_T else [])]
    for index, operand in enumerate(operands):
        registers = [*(register for found in NAMED.findall(OPERAND.sub('', operand)) for register in spread(found)),
                     *BARE.findall(operand)]
        last = index == len(operands) - 1
        if '@' in operand:
            reads += registers
            if re.search(r'@-|\+\s*$', operand):
                writes += registers
        elif not last or mnemonic not in SETS:
            reads += registers
        if last and '@' not in operand and mnemonic not in READING:
            # a FIPR writes the last float of its vector register alone
            writes += registers[-1:] if mnemonic == 'fipr' else registers
            # an LDC to SR writes T with the rest of SR
            writes += ['t'] if operand.strip().lower() == 'sr' else []
    return reads, writes


def effects(template):
    """Each instruction of template as (mnemonic, operands, reads, writes), as instructions() and accesses() give
    them, and then, where an FRCHG may run alone, one that writes each float of FRONT: GCC's code finds the other
    bank's in their place."""
    found = [(mnemonic, operands, *accesses(mnemonic, operands)) for mnemonic, operands in instructions(template)]
    return found + ([('frchg', [''], [], list(FRONT))] if unpaired(template, 'frchg') else [])


def unlisted(each):
    """The registers that the template of each names, an Asm, and that none of its operands or clobbers names, as
    the operands rule gives them: in the template's order, each once, as spread() spells it, those an instruction
    names by its operands before those it names by what it does. A register a clobber names is one where the
    template reads it before it writes it."""
    held = bound(each)
    clobbered = {register for named in each.clobbers for register in spread(named)}
    named, loose, written = [], set(), set()
    for _, operands, reads, writes in effects(each.template):
        named += [register for operand in operands for found in NAMED.findall(OPERAND.sub('', operand))
                  for register in spread(found)] + [register for register in reads + writes if register[0] != '%']
        loose |= {register for register in reads if register not in clobbered or register not in written}
        loose |= {register for register in writes if register not in clobbered}
        written |= set(writes)
    return [register for register in dict.fromkeys(named) if register in loose and register not in held]


def misused(each):
    """What the template of each, an Asm, does to its operands in registers that GCC doesn't take it to, as the
    operands rule gives it, each operand as the template names it, by %0, %[name] or the register the statement
    picks for it, in the template's order, once: (changed, unset, outputs, inputs, unwritten). changed are the
    inputs it writes, where no output ties them; and unset the outputs of = that it reads before it writes them,
    where no input ties them. outputs are those without & that it writes before it reads inputs, which GCC may put
    in their registers, and inputs are those: an input in a register, and a memory operand that the template takes,
    whose address GCC may base on such a register. unwritten are the outputs of = that it writes nowhere, or past a
    branch alone, where no input ties them, each as %0 or %[name]: the check follows no branch, so it can't tell
    that every path writes them. A branch's delay slot runs before the branch, but a BT's or a BF's, whose /s the
    check doesn't read."""
    constraints, count = (*each.outputs, *each.inputs), len(each.outputs)
    ties = {at: tied(each, constraints[at]) for at in range(count, len(constraints))}
    places = homes(each)
    changed, unset, outputs, inputs, written = [], [], [], [], {}
    # the outputs the template writes before any branch, whether a branch has run, and whether one runs once the
    # next instruction, its delay slot, has
    settled, past, slot = set(), False, False

    def kept(at):
        # whether the operand at lies in a register
        return not memory(constraints[at]) and any(unit[0] not in CONSTANTS for unit in units(constraints[at])
                                                   if unit not in MODIFIERS)

    def taken(register):
        # the operands in registers that register, as accesses() gives it, is
        found = [place(each, register)] if register[0] == '%' else [at for at, home in enumerate(places)
                                                                    if register in home]
        return [(at, register.upper() if register[0] != '%' else register) for at in found
                if at is not None and kept(at)]
    for mnemonic, operands, reads, writes in effects(each.template):
        for at, spelled in (pair for register in reads for pair in taken(register)):
            if at < count and '=' in constraints[at] and at not in written and at not in ties.values():
                unset.append(spelled)
        # an output of + takes an input's register as one of = does, where the two hold one value
        early = [name for out, name in written.items() if '&' not in constraints[out]]
        later = [*(spelled for register in reads for at, spelled in taken(register)
                   if at >= count and ties[at] is None),
                 *(operand.strip() for operand in operands
                   if place(each, operand) is not None and memory(constraints[place(each, operand)]))]
        if early and later:
            outputs += early
            inputs += later
        for at, spelled in (pair for register in writes for pair in taken(register)):
            if at >= count and ties[at] is None:
                changed.append(spelled)
            else:
                # an input that a constraint ties to an output lies in the output's register
                written.setdefault(at if at < count else ties[at], spelled)
                settled |= set() if past else {at if at < count else ties[at]}
        past = past or slot or mnemonic in ('bt', 'bf')
        slot = mnemonic in BRANCHES
    unwritten = [f'%[{each.names[at]}]' if each.names[at] else f'%{at}' for at in range(count)
                 if '=' in constraints[at] and kept(at) and at not in settled and at not in ties.values()]
    return tuple(list(dict.fromkeys(found)) for found in (changed, unset, outputs, inputs, unwritten))


def floats(clobbers):
    """The float registers that clobbers name, each once: one for an FRn, two for a DRn and four for an FVn."""
    return len({register for named in clobbers if FLOAT.fullmatch(named) for register in spread(named)})


def shuffle(template):
    """template's moves and its other instructions, as two counts, where it runs a FIPR; else None."""
    mnemonics = [mnemonic for mnemonic, _ in instructions(template)]
    if 'fipr' not in mnemonics:
        return None
    moves = sum(mnemonic in MOVES for mnemonic in mnemonics)
    return moves, len(mnemonics) - moves


def listing(words):
    """words as a sentence lists them: with commas, and an and before the last."""
    return ' and '.join(filter(None, (', '.join(words[:-1]), words[-1])))


def hits(path, text):
    """Each statement a rule names in text, the C of the file at path as code() gives it for GCC, as a Hit, by
    line and then in the rules' order."""
    found = []
    for each in statements(text):
        said, (reached, ways, printed), hidden, loose = {}, reach(each), unseen(each.template), unlisted(each)
        changed, unset, outputs, inputs, unwritten = misused(each)
        supplied = [part for part in each.unread if part in PARTS]
        if each.unread == ('statement',):
            said['macro'] = "an asm keyword with no statement of its own, which a macro's uses supply"
        elif each.unread:
            said['macro'] = 'an asm ' + ', and '.join(
                [*([f'whose {listing(supplied)} a macro supplies in part'] if supplied else []),
                 *(["that a conditional the check doesn't resolve parts"] if PARTED in each.unread else [])]
            ) + ", which the check can't read"
        # an asm goto is volatile whether it says so or not
        if each.volatile and not each.goto and each.outputs and not hidden and not loose:
            said['volatile'] = "a volatile asm whose template touches no state GCC can't see"
        if each.outputs and unseen(each.template, sparing(each.template)) and not (each.volatile or each.goto):
            said['volatile'] = "an asm with outputs that is not volatile, whose template touches state GCC can't see"
        # GCC's code takes FPSCR as it left it
        mode = unpaired(each.template, 'fschg') or any(
            mnemonic == 'lds' and operands[-1].strip().lower() == 'fpscr'
            for mnemonic, operands in instructions(each.template))
        if loose or changed or unset or outputs or unwritten or mode:
            # a register a clobber names is loose where the template reads it first
            clobbered = {register for named in each.clobbers for register in spread(named)}
            unnamed = [register.upper() for register in loose if register not in clobbered]
            early = [register.upper() for register in loose if register in clobbered]
            said['operands'] = 'an asm whose template ' + ', and '.join(
                [*([f'names {listing(unnamed)}, which none of its operands or clobbers names'] if unnamed else []),
                 *([f'reads {listing(early)} before it writes {"it" if len(early) == 1 else "them"}, which only its '
                    'clobbers name'] if early else []),
                 *([f'writes {listing(changed)}, {"an input" if len(changed) == 1 else "inputs"} that GCC takes to '
                    'be unchanged'] if changed else []),
                 *([f'reads {listing(unset)} before it writes {"it" if len(unset) == 1 else "them"}, '
                    f'{"an output" if len(unset) == 1 else "outputs"} that GCC gives no value'] if unset else []),
                 *([f'writes {listing(outputs)} before it reads {listing(inputs)}, which may share '
                    f'{"its register" if len(outputs) == 1 else "their registers"} without an &'] if outputs else []),
                 *([f'may leave {listing(unwritten)} unset, {"an output" if len(unwritten) == 1 else "outputs"} of = '
                    'that GCC takes it to write'] if unwritten else []),
                 *(["may leave FPSCR changed, whose PR, SZ and FR GCC's code takes as it left them"] if mode else [])])
        # the memory operands that GCC reads, an input or an output of +, and those it takes to be written, each
        # memory alone, which a template may reach through a register
        reads = (any(memory(given, alone=True) for given in each.inputs)
                 or any(memory(given, alone=True) and '+' in given for given in each.outputs))
        writes = any(memory(given, alone=True) for given in each.outputs)
        # a memory operand that GCC prints names what the template reaches there, in the direction its constraint
        # gives
        backwards = list(dict.fromkeys(
            f'loads {spelled}, an output that GCC gives no value' if kind == 'loads' else
            f'stores to {spelled}, an input that GCC takes to be unchanged'
            for spelled, at, kind in printed
            if (kind == 'loads' and at < len(each.outputs) and '+' not in each.outputs[at])
            or (kind == 'stores' and at >= len(each.outputs))))
        if 'memory' in each.clobbers:
            # a template with no instruction is a barrier
            if reached in (None, 'operands') and instructions(each.template):
                said['memory'] = ('a "memory" clobber on a template that reaches memory through its operands alone, '
                                  'which memory operands can name in its place' if reached else
                                  'a "memory" clobber on a template that reaches no memory')
        elif reached == 'clobbered':
            said['memory'] = ('an asm whose template reaches memory that only a "memory" clobber names, a '
                              "callee's, a handler's, a lock's or a store queue's, without the clobber")
        elif backwards:
            said['memory'] = f'an asm whose template {", and ".join(backwards)}, with no "memory" clobber'
        elif ways and not (reads or writes):
            said['memory'] = ("an asm whose template loads or stores through an operand's register, with neither a "
                              'memory operand nor a "memory" clobber' if reached == 'operands' else
                              'an asm whose template reaches memory that no operand names, with neither a memory '
                              'operand nor a "memory" clobber')
        elif ('loads' in ways and not reads) or ('stores' in ways and not writes):
            said['memory'] = 'an asm whose template ' + ', and '.join(
                [*(['loads memory that no memory input names'] if 'loads' in ways and not reads else []),
                 *(['stores to memory that no memory output names'] if 'stores' in ways and not writes else [])]
            ) + ', with no "memory" clobber'
        if floats(each.clobbers) > FLOATS:
            said['registers'] = (f'its clobbers name {floats(each.clobbers)} float registers, more than two vector '
                                 f"registers' {FLOATS}")
        moves, others = shuffle(each.template) or (0, 0)
        if moves > RATIO * others:
            around = 'its FIPR alone' if others == 1 else f'{others} other instructions, a FIPR among them'
            said['shuffle'] = f'its template runs {moves} moves around {around}, more than {RATIO} to one'
        # an asm at file scope is code of its own, which the notes alone read
        if PARTED in each.unread and each.name is not None:
            # GCC takes one group of the conditional, which the check can't tell: no row answers the statement, and
            # the other rules read no text of it
            found.append(Hit(path, each.line, each.name, 'macro', said['macro'], answered=False))
            continue
        found += [Hit(path, each.line, each.name, rule, said[rule])
                  for rule in (*FAILURES, *NOTES) if rule in said and (each.name is not None or rule in NOTES)]
    return found


def rows(table, text, problems):
    """Each row of text, the text of the table of exceptions at the path table, as a Row, in order. A line that is
    no row goes on problems, and so does a row that repeats another."""
    found = {}
    for number, line in enumerate(text.split('\n'), 1):
        fields = line.split('#')[0].split(None, 3)
        key = tuple(fields[:3])
        if not fields:
            continue
        if len(fields) < 4:
            problems.append(f'{table}:{number}: not a row: PATH FUNCTION RULE REASON')
        elif fields[2] not in (*FAILURES, *NOTES):
            problems.append(f'{table}:{number}: {fields[2]}: no rule: one of {", ".join((*FAILURES, *NOTES))}')
        elif key in found:
            problems.append(f'{table}:{number}: {" ".join(key)}: line {found[key].line} answers it already')
        else:
            found[key] = Row(number, *key)
    return list(found.values())


def owner(name):
    """What a run calls the function or macro a statement belongs to, by name, an Asm's."""
    return name or ('file scope' if name is None else "a body whose function's name the check can't read")


def rooted(path):
    """path as a row names its file: from the root, where a run starts, however the run spells it."""
    return os.path.relpath(path).replace(os.sep, '/')


def check(found, table, allowed, read, whole=False):
    """What a run says of found, each Hit of the files it read, under allowed, the Rows of the table at the path
    table: as (problems, notes), the lines it fails with and the lines it prints. read is the paths of the files the
    run read, as it spells them, and whole whether they are every file a row may name. A row of a file the run
    didn't read answers nothing where they are, or where no file is at its path."""
    problems, notes, answered = [], [], set()
    keys = {(row.path, row.name, row.rule) for row in allowed}
    read = set(map(rooted, read))
    for hit in found:
        key = rooted(hit.path), hit.name, hit.rule
        where = f'{hit.path}:{hit.line}'
        if key in keys and hit.answered:
            answered.add(key)
        elif not hit.answered:
            problems.append(f'{where}: {owner(hit.name)}: {hit.text}, which no row answers')
        elif hit.rule in FAILURES:
            problems.append(f'{where}: {owner(hit.name)}: {hit.text}, and no row of {table} answers it')
        else:
            notes.append(f'{where}: note: {owner(hit.name)}: {hit.text}')
    for row in allowed:
        if (row.path, row.name, row.rule) in answered:
            continue
        if row.path in read:
            problems.append(f'{table}:{row.line}: {row.path} {row.name} {row.rule}: answers nothing: the rule names no '
                            f'asm of {row.name} in {row.path}')
        elif whole:
            problems.append(f'{table}:{row.line}: {row.path} {row.name} {row.rule}: answers nothing: the run reads '
                            f'no file at {row.path}')
        elif not os.path.isfile(row.path):
            problems.append(f'{table}:{row.line}: {row.path} {row.name} {row.rule}: answers nothing: no file is at '
                            f'{row.path}')
    return problems, notes


def main(argv=None):
    parser = argparse.ArgumentParser(prog='asms', description=__doc__ and __doc__.split('\n\n')[0])
    parser.add_argument('--allow', metavar='TABLE', default=ALLOWED,
                        help=f'the table of exceptions, in place of {ALLOWED}')
    parser.add_argument('--all', action='store_true',
                        help='the files are every one a row may name, so a row of another answers nothing')
    parser.add_argument('files', metavar='FILE', nargs='+', help='a C source or header')
    args = parser.parse_args(argv)
    # a file that doesn't spell asm holds no statement, and most don't
    found = [hit for path in dict.fromkeys(args.files) if b'asm' in content(path)
             for hit in hits(path, code(path, GCC))]
    problems = []
    allowed = rows(args.allow, content(args.allow).decode(errors='replace'), problems)
    faults, notes = check(found, args.allow, allowed, args.files, args.all)
    for note in notes:
        print(note)
    if problems or faults:
        fail(*problems, *faults)


if __name__ == '__main__':
    main()
