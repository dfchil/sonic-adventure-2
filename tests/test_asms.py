"""The asm statements the port wrote for GCC: which asms the tool reads as statements, what each of its six rules
names, the table of exceptions, and the tree's own statements under the tree's table."""

import os
import subprocess
import sys
import unittest

import asms
from csource import GCC, code
from support import ROOT, TreeTest, run

# the directories whose C make lint reads, as the Makefile's LINTED gives them
LINTED = ('src', 'sdk', 'modules', 'engine', 'tests/kernels')
# statements that no rule names: a volatile asm for each kind of state GCC can't see but a call's, whose clobbers earn
# the registers rule's note, and one without outputs; a "memory" clobber for each way a template reaches memory no
# operand names, a lock's among them, and a barrier's; memory operands in the clobber's place, an input for a load and
# an output for a store, through a register variable's register too; a register that a register variable names to an
# operand; a clobber list of FLOATS float registers, each written before it is read; and a FIPR with RATIO moves to
# each other instruction
SOUND = """\
static inline int get_mask(void)
{
    int sr;

    __asm__ volatile("stc sr,%0" : "=r"(sr));
    return sr;
}

/* v is aligned to 8 bytes, XMTRX holds a matrix, and FPSCR.SZ is clear, as GCC's code keeps it */
static inline void transform(float *v)
{
    register float x __asm__("fr0") = v[0];
    register float y __asm__("fr1") = v[1];
    register float z __asm__("fr2") = v[2];
    register float w __asm__("fr3") = v[3];

    __asm__ volatile("ftrv xmtrx,fv0" : "+f"(x), "+f"(y), "+f"(z), "+f"(w));
    __asm__ volatile("fschg\\n\\tfmov @%0,xd0\\n\\tfschg" : : "r"(v), "m"(*(const float (*)[2])v));
    v[0] = x;
}

static inline int claim(char *flag)
{
    int clear;

    __asm__ __volatile__("tas.b @%[flag]\\n\\tmovt %[clear]"
                         : [clear] "=r"(clear), "+m"(*flag) : [flag] "r"(flag) : "t", "memory");
    return clear;
}

static inline void flush(void *queue, int *word, int *other)
{
    register int *from __asm__("r4") = other;

    __asm__ volatile("pref @%0" : : "r"(queue) : "memory");
    __asm__ volatile("ocbwb @%0" : : "r"(queue) : "memory");
    __asm__ volatile("trapa #1" : : : "memory");
    __asm__ volatile("mov %1,r1\\n\\tmov.l @r1,r0\\n\\tmov.l r0,@%0" : : "r"(word), "r"(other) : "r0", "r1", "memory");
    __asm__ volatile("mov.l @(4,gbr),r0\\n\\tmov.l r0,@%0" : : "r"(word) : "r0", "memory");
    __asm__("mov.l @r4,r0\\n\\tmov.l r0,@%1" : "=m"(*word) : "r"(word), "r"(from), "m"(*from) : "r0");
    __asm__ volatile("");
    __asm__ volatile("" : : : "memory");
}

static inline void *stack(void)
{
    register void *sp __asm__("r15");
    void *at;

    __asm__("mov %1,%0" : "=r"(at) : "r"(sp));
    return at;
}

static inline void scale(const float *in, float *out)
{
    __asm__("fmov.s @%[in],fr0\\n\\t"
            "fadd fr0,fr0\\n\\t"
            "fmov.s fr0,@%[out]"
            : "=m"(*out)
            : [in] "r"(in), [out] "r"(out), "m"(*in)
            : "fr0");
    __asm__("lds %0,fpul\\n\\tfsca fpul,dr0\\n\\tfsca fpul,dr2\\n\\tfsca fpul,dr4\\n\\tfsca fpul,dr6\\n\\tfipr fv0,fv4"
            : : "r"(in) : "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fpul");
    __asm__("fmov.s @%0,fr0\\n\\tfldi0 fr1\\n\\tfldi0 fr2\\n\\tfldi0 fr3\\n\\tfipr fv0,fv0"
            : : "r"(in), "m"(*in) : "fr0", "fr1", "fr2", "fr3");
}
"""
# what each rule says of a statement
NEEDLESS = "a volatile asm whose template touches no state GCC can't see"
WANTING = "an asm with outputs that is not volatile, whose template touches state GCC can't see"
THROUGH = ('a "memory" clobber on a template that reaches memory through its operands alone, which memory operands '
           'can name in its place')
NONE = 'a "memory" clobber on a template that reaches no memory'
UNNAMED = ("an asm whose template loads or stores through an operand's register, with neither a memory operand nor "
           'a "memory" clobber')
REACHED = ('an asm whose template reaches memory that no operand names, with neither a memory operand nor a "memory" '
           'clobber')
CLOBBERED = ('an asm whose template reaches memory that only a "memory" clobber names, a callee\'s, a handler\'s, '
             "a lock's or a store queue's, without the clobber")
LOADED = 'an asm whose template loads memory that no memory input names, with no "memory" clobber'
STORED = 'an asm whose template stores to memory that no memory output names, with no "memory" clobber'


def supplied(parts):
    """What the macro rule says of a statement, of which a macro supplies parts in part."""
    return f"an asm whose {parts} a macro supplies in part, which the check can't read"


def loose(registers):
    """What the operands rule says of a statement whose template names registers, which nothing of it names."""
    return f'an asm whose template names {registers}, which none of its operands or clobbers names'


def early(registers, them=False):
    """What the operands rule says of a statement whose template reads registers before it writes them, which its
    clobbers alone name."""
    return (f'an asm whose template reads {registers} before it writes {"them" if them else "it"}, which only its '
            'clobbers name')


def body(statement):
    """A function f whose body is statement."""
    return f'void f(int *p, float *out)\n{{\n    {statement}\n}}\n'


def named(text, rule=None):
    """Each statement a rule names in text, as (line, function or macro, rule): under each rule, or under rule
    alone."""
    return [(hit.line, hit.name, hit.rule) for hit in asms.hits('a.c', text) if rule in (None, hit.rule)]


def said(text, rule):
    """What rule says of each statement it names in text."""
    return [hit.text for hit in asms.hits('a.c', text) if hit.rule == rule]


class Statements(TreeTest):
    def test_reads_a_statements_parts(self):
        text = body('__asm__ volatile("mov #4,r0\\n\\t"\n        "fmov.s @(r0,%[at]),fr0"\n'
                    '        : [to] "=f"(*out), "=m"(p[1 ? 2 : 3])\n        : [at] "r"(p), "m" "o"(*p)\n'
                    '        : "r0", "memory");')
        self.assertEqual(asms.statements(text), [asms.Asm(
            3, 'f', True, False, 'mov #4,r0\n\tfmov.s @(r0,%[at]),fr0', ('=f', '=m'), ('r', 'mo'), ('to', '', 'at', ''),
            ('r0', 'memory'), ('', '', '', ''), ())])

    def test_reads_each_spelling_of_the_keyword_and_its_qualifiers(self):
        text = body('asm("nop"); __asm("nop"); __asm__ __volatile__("nop"); asm inline volatile("nop" : "=r"(*p));'
                    ' asm goto("bt %l0" : : : : out);')
        self.assertEqual([(each.volatile, each.goto, each.outputs, each.unread) for each in asms.statements(text)],
                         [(False, False, (), ()), (False, False, (), ()), (True, False, (), ()),
                          (True, False, ('=r',), ()), (False, True, (), ())])

    def test_reads_a_clobber_that_two_strings_spell(self):
        text = body('__asm__("fmov.s @%0,fr0" : : "r"(p) : "fr" "0", "mem" "ory");')
        self.assertEqual([each.clobbers for each in asms.statements(text)], [('fr0', 'memory')])
        self.assertEqual(named(text), [(3, 'f', 'memory')])

    def test_a_statement_belongs_to_its_function_or_to_the_macro_that_defines_it(self):
        text = ('#define STC(name, to) __asm__("stc " #name ",%0" : "=r"(to))\n'
                '#define TRAP __asm__ volatile("trapa #1")\n'
                '#define assert(e) \\\n    ((e) ? (void)0 : ({ for (;;) { __asm__ volatile("trapa #0xc3"); } }))\n'
                'int g(void)\n{\n    int sr;\n    __asm__("stc sr,%0" : "=r"(sr));\n    return sr;\n}\n'
                '__asm__("\\t.global _entry\\n_entry:\\n\\trts\\n\\tnop\\n");\n')
        self.assertEqual([(each.line, each.name, each.template) for each in asms.statements(text)], [
            (1, 'STC', 'stc ,%0'), (2, 'TRAP', 'trapa #1'), (4, 'assert', 'trapa #0xc3'), (8, 'g', 'stc sr,%0'),
            (11, None, '\t.global _entry\n_entry:\n\trts\n\tnop\n')])

    def test_names_a_function_past_its_attributes_and_its_asm_label(self):
        text = ('__attribute__((section(".text.boot"), noinline)) void start(void)\n{\n    __asm__("nop");\n}\n'
                'static inline __attribute__((always_inline)) int *pad(int (*f)(void)) __asm__("_pad");\n'
                'static inline __attribute__((always_inline)) int *pad(int (*f)(void))\n{\n    asm("nop");\n'
                '    return 0;\n}\n')
        self.assertEqual([(each.line, each.name) for each in asms.statements(text)], [(3, 'start'), (8, 'pad')])

    def test_names_a_function_past_a_macros_call_that_gives_its_type(self):
        # a declarator's parameters lie in the fewest parentheses, and come last: a parameter of a function's type
        # lies deeper. a function that returns a pointer to one has its name alone among such names
        text = ('TYPE(int) actual(void)\n{\n    __asm__("nop");\n    return 0;\n}\n'
                'void each(int visit(int))\n{\n    __asm__("nop");\n}\n'
                'int (*pick(int at))(void)\n{\n    __asm__("nop");\n    return 0;\n}\n')
        self.assertEqual([(each.line, each.name) for each in asms.statements(text)],
                         [(3, 'actual'), (8, 'each'), (12, 'pick')])

    def test_an_asm_that_names_a_symbol_or_a_register_is_no_statement(self):
        text = ('int f(void) __asm__("_g");\nextern int x asm("_y"), z[2] __asm__("_w");\n'
                'int named(void) __asm__(NAME);\n'
                'int h(float v)\n{\n    register float x __asm__("fr4") = v;\n    register float y asm("fr5");\n'
                '    return 0;\n}\n')
        self.assertEqual(asms.statements(text), [])

    def test_a_statement_follows_a_tests_parenthesis_or_an_else(self):
        text = body('if (*p) __asm__("nop"); else __asm__("sett"); while (*p) asm("clrt"); do asm("nop"); while (0);')
        self.assertEqual([each.template for each in asms.statements(text)], ['nop', 'sett', 'clrt', 'nop'])

    def test_an_asm_with_a_colon_is_a_statement_whatever_it_follows(self):
        # a macro's call may end a statement of its own, and an asm label holds its name alone
        text = body('UNUSED(p) asm("mov.l @%0,r1" : : "r"(p) : "r1", "memory"); UNUSED(p) asm("nop");')
        self.assertEqual([each.template for each in asms.statements(text)], ['mov.l @%0,r1'])
        self.assertEqual(named(text), [(3, 'f', 'memory')])

    def test_a_statement_in_a_body_without_a_name_is_none_at_file_scope(self):
        # a function's name in parentheses is one the check can't read: its statements fail as any others do
        text = 'static int (f)(void)\n{\n    int at;\n\n    __asm__("mov r15,%0" : "=r"(at));\n    return at;\n}\n'
        self.assertEqual([(each.line, each.name) for each in asms.statements(text)], [(5, '')])
        self.assertEqual(asms.check(asms.hits('src/a.c', text), TABLE, [asms.Row(1, 'src/a.c', 'f', 'operands')],
                                    ['src/a.c']), ([
            f"src/a.c:5: a body whose function's name the check can't read: {loose('R15')}, and no row of {TABLE} "
            'answers it',
            f'{TABLE}:1: src/a.c f operands: answers nothing: the rule names no asm of f in src/a.c'], []))

    def test_reads_a_raw_string_as_gcc_does(self):
        text = body('asm volatile(R"(\n    pref @%[p]   ! fire\n)" : : [p] "r"(p));')
        self.assertEqual(asms.instructions(asms.statements(text)[0].template), [('pref', ['@%[p]'])])

    def test_reads_the_register_that_a_register_variable_names_to_an_operand(self):
        # the declaration nearest above the statement, in its own function or at file scope. another function's
        # variable is none of this one's, and neither is a value that is more than the variable's name, which
        # parentheses may hold
        text = ('register int *gp asm("r14");\n'
                'int f(float v, int *p)\n{\n    register float x __asm__("fr4") = v, y asm("fr5") = v;\n'
                '    register int w __asm("r0");\n    int plain;\n\n'
                '    __asm__("nop" : "=r"(w), [to] "=r"(plain) : "f"(x), "f"((y)), "r"(*gp), "r"(gp), "f"(x + y));\n'
                '    {\n        register float x __asm__("fr6") = v;\n\n        __asm__("nop" : : "f"(x));\n    }\n'
                '    return w;\n}\n'
                'int g(float x)\n{\n    int w;\n\n    __asm__("nop" : "=r"(w) : "f"(x), "r"(gp));\n    return w;\n}\n'
                '#define READ(to) \\\n    do { register int at __asm__("r15"); __asm__("nop" : "=r"(to) : "r"(at)); } '
                'while (0)\n')
        self.assertEqual([(each.line, each.name, each.bound) for each in asms.statements(text)], [
            (8, 'f', ('r0', '', 'fr4', 'fr5', '', 'r14', '')), (12, 'f', ('fr6',)), (20, 'g', ('', '', 'r14')),
            (24, 'READ', ('', 'r15'))])

    def test_a_register_variable_names_its_register_where_its_declaration_is_in_scope(self):
        # its block must still be open, no plain declaration of the name may stand nearer, and GCC must compile it.
        # a label that two strings spell is read whole
        text = ('void f(int *p)\n{\n    {\n        register int *at __asm__("r4") = p;\n    }\n'
                '    __asm__("nop" : : "r"(at));\n'
                '    register int *in __asm__("r5") = p;\n    {\n        int *in = p;\n\n'
                '        __asm__("nop" : : "r"(in));\n    }\n    __asm__("nop" : : "r"(in));\n'
                '#ifdef DREAMCAST\n    int *on = p;\n#else\n    register int *on __asm__("r6") = p;\n#endif\n'
                '    __asm__("nop" : : "r"(on));\n'
                '    register int *split __asm__("r" "15");\n    __asm__("nop" : : "r"(split));\n}\n'
                'void g(int *in)\n{\n    __asm__("nop" : : "r"(in));\n}\n')
        self.write('a.c', text)
        self.assertEqual([(each.line, each.bound) for each in asms.statements(code('a.c', GCC))],
                         [(6, ('',)), (11, ('',)), (13, ('r5',)), (19, ('',)), (21, ('r15',)), (25, ('',))])

    def test_a_later_declarator_hides_a_register_variable_and_a_symbols_label_names_none(self):
        # a declarator after a comma hides the variable as the first does, a call's argument hides it in the call's
        # parentheses alone, and a label on a declaration without register names a symbol, no register
        text = ('extern int sym asm("r5");\n'
                'void f(int v, int *p)\n{\n    register int x __asm__("r4") = v;\n'
                '    {\n        int n, x = v;\n\n        __asm__("mov r4,%0" : "=r"(*p) : "r"(x));\n    }\n'
                '    use(v, x);\n    __asm__("mov r4,%0" : "=r"(*p) : "r"(x));\n'
                '    __asm__("mov r5,%0" : "=r"(*p) : "r"(sym));\n}\n')
        self.assertEqual([(each.line, each.bound) for each in asms.statements(text)],
                         [(8, ('', '')), (11, ('', 'r4')), (12, ('', ''))])
        self.assertEqual(named(text), [(8, 'f', 'operands'), (12, 'f', 'operands')])

    def test_reads_no_statement_shc_alone_compiles(self):
        # the matching side of a guard is no code of GCC's, and neither is SHC's own assembly, where a comment may
        # spell anything: an inline body, and a #pragma asm block
        self.write('a.c', '#ifdef NONMATCHING\nvoid f(void)\n{\n    __asm__ volatile("sleep" : : : "memory");\n}\n'
                          '#else\n#pragma inline_asm(f)\nvoid f(void)\n{\n        SLEEP\n}\n'
                          'void g(int *p)\n{\n    __asm__ volatile("mov r15,%0" : "=r"(*p));\n}\n#endif\n'
                          '#pragma inline_asm(twice)\nstatic int twice(int x)\n{\n'
                          '        ADD R4,R4 ; asm volatile("mov r15,%0" : "=r"(x));\n}\n'
                          '#pragma asm\n        .EXPORT _h\n_h: ; asm volatile("mov r15,%0" : "=r"(x));\n'
                          '        RTS\n        NOP\n#pragma endasm\n'
                          'int after(int *p)\n{\n    __asm__("mov #0,%0" : "=r"(*p));\n    return twice(*p);\n}\n')
        self.assertEqual([(each.line, each.name) for each in asms.statements(code('a.c', GCC))],
                         [(4, 'f'), (30, 'after')])
        self.assertEqual(asms.hits('a.c', code('a.c', GCC)), [])

    def test_reads_no_statement_in_the_else_of_a_guard_gcc_takes(self):
        # make dc defines DREAMCAST, so the #else of its #ifdef is a host's code, as an #ifdef __LP64__'s first
        # group is. no other conditional is resolved: each group of an #ifndef and of an #if is read
        self.write('a.c', '#ifdef DREAMCAST\nvoid f(int *p)\n{\n    __asm__("mov #0,%0" : "=r"(*p));\n}\n#else\n'
                          'void f(int *p)\n{\n    __asm__ volatile("mov %%rsp,%0" : "=r"(*p));\n}\n#endif\n'
                          '#ifdef __LP64__\nvoid g(int *p)\n{\n    __asm__ volatile("mov %%rsp,%0" : "=r"(*p));\n}\n'
                          '#else\nvoid g(int *p)\n{\n    __asm__("mov #0,%0" : "=r"(*p));\n}\n#endif\n'
                          '#ifndef DREAMCAST\nvoid h(int *p)\n{\n    __asm__("mov #0,%0" : "=r"(*p));\n}\n#else\n'
                          'void h(int *p)\n{\n    __asm__("mov #0,%0" : "=r"(*p));\n}\n#endif\n'
                          '#if 0\nvoid i(int *p)\n{\n    __asm__("mov #0,%0" : "=r"(*p));\n}\n#endif\n'
                          '#ifdef NONMATCHING\n#ifdef DREAMCAST\n'
                          '#define READ(to) __asm__("mov #0,%0" : "=r"(to))\n#else\n'
                          '#define READ(to) \\\n    __asm__ volatile("mov %%rsp,%0" : "=r"(to))\n#endif\n#endif\n')
        self.assertEqual([(each.line, each.name) for each in asms.statements(code('a.c', GCC))],
                         [(4, 'f'), (20, 'g'), (26, 'h'), (31, 'h'), (37, 'i'), (42, 'READ')])
        self.assertEqual(asms.hits('a.c', code('a.c', GCC)), [])


    def test_reads_a_statement_as_gcc_takes_a_conditional_inside_it(self):
        # a group that make dc's GCC skips is no part of a statement, and a #pragma there is none. a statement that a
        # conditional the check doesn't resolve parts is one it can't read
        self.write('a.c', 'void f(int *p)\n{\n    __asm__("mov %0,r2\\n\\tmov #0,r1" : : "r"(p) : "r2"\n'
                          '#ifdef DREAMCAST\n#else\n            , "r1"\n#endif\n            );\n'
                          '    __asm__("mov %0,r2\\n\\t"\n#if FEATURE\n            "mov #0,r1\\n\\t"\n#else\n'
                          '            "add #1,r1\\n\\t"\n#endif\n'
                          '            "mov r1,r3" : : "r"(p) : "r1", "r2", "r3");\n}\n'
                          '#ifdef DREAMCAST\n#else\n#pragma inline_asm(g)\n#endif\n'
                          'static int g(int *p)\n{\n    __asm__ volatile("mov r15,%0" : "=r"(*p));\n    return 0;\n}\n')
        text = code('a.c', GCC)
        self.assertEqual([(each.line, each.clobbers, each.unread) for each in asms.statements(text)],
                         [(3, ('r2',), ()), (9, ('r1', 'r2', 'r3'), ('conditional',)), (23, (), ())])
        self.assertEqual(named(text), [(3, 'f', 'operands'), (9, 'f', 'macro'), (23, 'g', 'operands')])
        self.assertEqual(said(text, 'macro'), ["an asm that a conditional the check doesn't resolve parts, which the "
                                               "check can't read"])
        text = body('__asm__ volatile(PART "stc sr,%0"\n#if X\n        : "=r"(*p)\n#endif\n        );')
        self.assertEqual(said(text, 'macro'), ["an asm whose template a macro supplies in part, and that a conditional "
                                               "the check doesn't resolve parts, which the check can't read"])

    def test_no_row_answers_a_statement_that_a_conditional_parts(self):
        # GCC takes one group, which the check can't tell: a write in one group must not stand for the other's, so
        # the other rules read none of it. a conditional before the parenthesis parts it as one inside does
        self.write('a.c', 'void f(int *p)\n{\n    __asm__("mov %0,r2\\n\\t"\n'
                          '#if FEATURE\n            "mov #0,r1\\n\\t"\n#else\n            "add #1,r1\\n\\t"\n#endif\n'
                          '            "mov r1,r3" : : "r"(p) : "r1", "r2", "r3");\n}\n'
                          'int g(void)\n{\n    int sr;\n\n    __asm__\n#if FEATURE\n        volatile\n#endif\n'
                          '        ("stc sr,%0" : "=r"(sr));\n    return sr;\n}\n')
        found = asms.hits('a.c', code('a.c', GCC))
        parted = "an asm that a conditional the check doesn't resolve parts, which the check can't read"
        self.assertEqual(found, [asms.Hit('a.c', 3, 'f', 'macro', parted, answered=False),
                                 asms.Hit('a.c', 15, 'g', 'macro', parted, answered=False)])
        self.assertEqual(asms.check(found, TABLE, [asms.Row(1, 'a.c', 'f', 'macro'), asms.Row(2, 'a.c', 'g', 'macro')],
                                    ['a.c'])[0], [
            f'a.c:3: f: {parted}, which no row answers', f'a.c:15: g: {parted}, which no row answers',
            f'{TABLE}:1: a.c f macro: answers nothing: the rule names no asm of f in a.c',
            f'{TABLE}:2: a.c g macro: answers nothing: the rule names no asm of g in a.c'])

    def test_a_register_variable_in_a_group_names_its_register_to_that_group_alone(self):
        # past the group's end, or another group's start, GCC may have taken a group that declares the name plainly
        self.write('a.c', 'void f(int *p)\n{\n#if FEATURE\n    int *a = p;\n#else\n'
                          '    register int *a __asm__("r4") = p;\n\n    __asm__("nop" : : "r"(a));\n#endif\n'
                          '    __asm__("nop" : : "r"(a));\n}\n'
                          'void g(int *p)\n{\n#if FEATURE\n    register int *a __asm__("r4") = p;\n#else\n'
                          '    register int *a __asm__("r4") = p;\n#endif\n    __asm__("nop" : : "r"(a));\n}\n')
        self.assertEqual([(each.line, each.bound) for each in asms.statements(code('a.c', GCC))],
                         [(8, ('r4',)), (10, ('',)), (19, ('',))])


class Templates(unittest.TestCase):
    def test_reads_each_instruction_without_its_size_labels_comments_and_directives(self):
        template = ('tst %[n],%[n]\n\tbt/s 9f ! none\n1:\tFMOV.S @%[in]+,fr0; fmov.s fr0,@(r0,%[out])\n'
                    '\t.rept 2\n\tnop\n\t.endr /* twice */\n\tmov.l %a0,r1\n9: done:\n\trts\n')
        self.assertEqual(asms.instructions(template), [
            ('tst', ['%[n]', '%[n]']), ('bt', ['9f']), ('fmov', ['@%[in]+', 'fr0']),
            ('fmov', ['fr0', '@(r0,%[out])']), ('nop', ['']), ('mov', ['%a0', 'r1']), ('rts', [''])])

    def test_reads_an_escape_by_its_number_and_a_label_gcc_numbers(self):
        # \012 and \x0a end a line as \n does, and %= numbers a label as GCC numbers the asm
        for template, read in (('nop\\012sleep', [('nop', ['']), ('sleep', [''])]),
                               ('nop\\x0asleep', [('nop', ['']), ('sleep', [''])]),
                               ('.Lhere%=: fschg', [('fschg', [''])])):
            with self.subTest(template=template):
                text = body(f'__asm__("{template}" : "=r"(*p));')
                self.assertEqual(asms.instructions(asms.statements(text)[0].template), read)
                self.assertEqual(said(text, 'volatile'), [WANTING])

    def test_an_operands_name_is_no_register(self):
        self.assertFalse(asms.unseen('mov %[sr],%[xd0]\n\tlds %[fpscr],fpul'))
        self.assertTrue(asms.unseen('lds %0,fpscr'))
        self.assertEqual(named(body('__asm__("mov %[r0],%[fr4]" : [fr4] "=r"(*p) : [r0] "r"(p));')), [])


class Macro(unittest.TestCase):
    def test_names_a_statement_that_a_macro_supplies_in_part(self):
        # the whole template or some of it, a qualifier, an operand's constraint, and a clobber
        for statement, parts in (
                ('__asm__ volatile(BODY : "=r"(*p));', 'template'),
                ('__asm__ volatile(PART "stc sr,%0" : "=r"(*p));', 'template'),
                ('__asm__ volatile("stc " NAME ",%0" : "=r"(*p));', 'template'),
                ('__asm__ BARRIER("stc sr,%0" : "=r"(*p));', 'qualifiers'),
                ('__asm__ volatile BARRIER("stc sr,%0" : "=r"(*p));', 'qualifiers'),
                ('__asm__ volatile("stc sr,%0" : OUT(*p));', 'operands'),
                ('__asm__ volatile("stc sr,%0" : "=r"(*p) : INPUTS);', 'operands'),
                ('__asm__ volatile("stc sr,%0" : [to] TO(*p));', 'operands'),
                ('__asm__ volatile("stc sr,%0" : "=r"(*p) : : CLOBBERS);', 'clobbers'),
                ('__asm__ volatile("stc sr,%0" : "=r"(*p) : : "t", MORE);', 'clobbers'),
                ('__asm__ BARRIER(BODY : OUT(*p) : : CLOBBERS);', 'qualifiers, template, operands and clobbers')):
            with self.subTest(statement=statement):
                self.assertEqual(asms.hits('a.c', body(statement))[0],
                                 asms.Hit('a.c', 3, 'f', 'macro', supplied(parts)))

    def test_names_a_template_that_takes_its_macros_argument(self):
        text = '#define STC(name, to) __asm__ volatile("stc " #name ",%0" : "=r"(to))\n'
        self.assertEqual(asms.hits('a.h', text), [asms.Hit('a.h', 1, 'STC', 'macro', supplied('template'))])
        # an operand's value is the macro's to give
        self.assertEqual(named('#define TRAP(vector) __asm__ volatile("trapa %0" : : "i"(vector) : "memory")\n'), [])

    def test_names_a_keyword_that_a_macro_stands_for(self):
        text = ('#define ASM __asm__ volatile\n#define PLAIN asm\n'
                'int f(void)\n{\n    int at;\n\n    ASM("mov r15,%0" : "=r"(at));\n    return at;\n}\n')
        said = "an asm keyword with no statement of its own, which a macro's uses supply"
        self.assertEqual(asms.hits('a.c', text), [asms.Hit('a.c', 1, 'ASM', 'macro', said),
                                                  asms.Hit('a.c', 2, 'PLAIN', 'macro', said)])

    def test_the_other_rules_read_the_statement_without_the_macros_part(self):
        # what a macro hides can change what another rule says, so the macro rule's hit comes first
        self.assertEqual(named(body('__asm__ volatile(PART "mov %1,%0" : "=r"(*p) : "r"(p));')),
                         [(3, 'f', 'macro'), (3, 'f', 'volatile')])
        self.assertEqual(named(body('__asm__ BARRIER("stc sr,%0" : "=r"(*p));')),
                         [(3, 'f', 'macro'), (3, 'f', 'volatile')])
        self.assertEqual(named(body('__asm__("fmov.s @%0,fr0" : : "r"(p) : CLOBBERS);')),
                         [(3, 'f', 'macro'), (3, 'f', 'operands'), (3, 'f', 'memory')])


class Volatile(unittest.TestCase):
    def test_passes_each_sound_form(self):
        self.assertEqual(asms.hits('a.h', SOUND), [])

    def test_names_a_volatile_asm_with_outputs_that_touches_no_hidden_state(self):
        for template in ('mov %1,%0',
                         'lds %1,fpul\\n\\tfsca fpul,dr0\\n\\tfsca fpul,dr2\\n\\tfipr fv0,fv0\\n\\tflds fr3,fpul\\n\\t'
                         'sts fpul,%0',
                         'lds %1,fpul\\n\\tfsca fpul,dr0\\n\\tflds fr1,fpul\\n\\tsts fpul,%0', 'mov.l @%1,%0'):
            with self.subTest(template=template):
                text = body(f'__asm__ volatile("{template}" : "=r"(*p) : "r"(p), "m"(*p)\n'
                            '        : "fr0", "fr1", "fr2", "fr3", "fpul");')
                self.assertEqual(asms.hits('a.c', text), [asms.Hit('a.c', 3, 'f', 'volatile', NEEDLESS)])
                self.assertEqual(named(text.replace(' volatile', '')), [])

    def test_passes_each_kind_of_state_gcc_cannot_see_and_names_an_asm_that_is_not_volatile(self):
        for template in ('ftrv xmtrx,fv0', 'frchg', 'fschg', 'fmov @%0,xd2', 'fmov xf3,fr0', 'sts fpscr,%0',
                         'lds %0,FPSCR', 'stc vbr,%0', 'stc.l gbr,@-r15', 'ldc %0,sr', 'sleep', 'trapa #2', 'rte',
                         'ocbi @%0', 'ocbp @%0', 'ocbwb @%0', 'tas.b @%0', 'jsr @%0', 'bsr 1f', 'bsrf %0',
                         'mov.l @(4,gbr),r0', 'TRAPA #2', 'pref @%0\\n\\tfmov xd0,@-%0', 'pref @%0',
                         'PREF @%0\\n\\tmovca.l r0,@%0'):
            with self.subTest(template=template):
                text = body(f'__asm__ volatile("{template}" : "=r"(*p));')
                self.assertEqual(named(text, 'volatile'), [])
                self.assertEqual(said(text.replace(' volatile', ''), 'volatile'), [WANTING])
                # an asm without outputs is volatile whether it says so or not
                self.assertEqual(named(body(f'__asm__("{template}" : : "r"(p));'), 'volatile'), [])

    def test_a_movca_may_be_volatile_and_asks_for_none(self):
        # a kernel that claims the line its stores fill is GCC's to drop with its outputs. a PREF may send a store
        # queue, which must go whether GCC reads the outputs or not. each statement here names its R0 and the line,
        # so that the MOVCA.L alone stands between its volatile and the volatile rule
        for template in ('movca.l r0,@%1', 'MOVCA.L r0,@%1\\n\\tmov.l r0,@(4,%1)'):
            with self.subTest(template=template):
                text = body(f'__asm__ volatile("{template}" : "=m"(*(int (*)[8])p) : "r"(p), "z"(0));')
                self.assertEqual(named(text), [])
                self.assertEqual(named(text.replace(' volatile', '')), [])
        self.assertEqual(said(body('__asm__("pref @%0\\n\\tmovca.l r0,@%0" : "=r"(*p));'), 'volatile'), [WANTING])

    def test_fschgs_in_pairs_ask_for_no_volatile_where_no_branch_parts_them(self):
        # a pair of floats moved whole: the pair of FSCHGs leaves the transfer size clear, as GCC's code keeps it,
        # and the operands name the pairs, which their type aligns to 8 bytes. one FSCHG alone leaves the size
        # changed, and past a branch one may run alone
        text = ('struct pair {\n    float x, y;\n} __attribute__((aligned(8)));\n\n'
                'void f(struct pair *to, const struct pair *from)\n{\n'
                '    __asm__("fschg\\n\\tfmov.d @%[from],dr4\\n\\tfmov.d dr4,@%[to]\\n\\tfschg"\n'
                '            : "=m"(*to) : [to] "r"(to), [from] "r"(from), "m"(*from) : "fr4", "fr5");\n}\n')
        self.assertEqual(named(text), [])
        self.assertEqual(named(text.replace('__asm__(', '__asm__ volatile(')), [])
        self.assertEqual(said(text.replace('\\n\\tfschg"', '"'), 'volatile'), [WANTING])
        self.assertEqual(said(text.replace('"fschg\\n', '"bt 1f\\n\\tfschg\\n1:\\t'), 'volatile'), [WANTING])

    def test_an_asm_goto_is_volatile_whether_it_says_so_or_not(self):
        for statement in ('asm goto("stc sr,%0\\n\\tbra %l1\\n\\tnop" : "=r"(*p) : : : out);',
                          'asm goto volatile("mov %1,%0\\n\\tbra %l2\\n\\tnop" : "=r"(*p) : "r"(p) : : out);'):
            with self.subTest(statement=statement):
                self.assertEqual(named(body(statement + '\nout:')), [])

    def test_an_asm_without_outputs_may_say_it_is_volatile(self):
        for statement in ('__asm__ volatile("");', '__asm__ volatile(".rept 8\\n\\tnop\\n\\t.endr");',
                          '__asm__ volatile("mov %0,r1" : : "r"(p) : "r1");'):
            with self.subTest(statement=statement):
                self.assertEqual(named(body(statement)), [])

    def test_a_volatile_asm_stands_until_its_registers_are_named(self):
        # volatile is all that holds a read of R15 in place while no operand names it. once one does, the read
        # needs none
        text = body('__asm__ volatile("mov r15,%0" : "=r"(*p));')
        self.assertEqual(named(text), [(3, 'f', 'operands')])
        # PR, MACH, MACL and T as GCC's own code left them: the operands rule's row answers each, and volatile
        # stays. it ties the read to nothing of GCC's: a template that needs a comparison's T makes the comparison
        for template, clobber in (('sts pr,%0', 'pr'), ('sts mach,%0', 'mach'), ('sts macl,%0', 'macl'),
                                  ('movt %0', 't')):
            with self.subTest(template=template):
                self.assertEqual(named(body(f'__asm__ volatile("{template}" : "=r"(*p));')), [(3, 'f', 'operands')])
                # a clobber names a register the template writes, not one it reads first
                self.assertEqual(named(body(f'__asm__ volatile("{template}" : "=r"(*p) : : "{clobber}");')),
                                 [(3, 'f', 'operands')])
        text = ('void f(int *p)\n{\n    register void *sp __asm__("r15");\n\n'
                '    __asm__ volatile("mov r15,%0" : "=r"(*p) : "r"(sp));\n}\n')
        self.assertEqual(asms.hits('a.c', text), [asms.Hit('a.c', 5, 'f', 'volatile', NEEDLESS)])
        self.assertEqual(named(text.replace(' volatile', '')), [])

    def test_reads_no_operands_type(self):
        # a row answers a hardware register, which changes unwritten
        self.assertEqual(named(body('__asm__ volatile("mov.l @%1,%0" : "=r"(*p) : "r"(port), "m"(*port));')),
                         [(3, 'f', 'volatile')])


class Operands(unittest.TestCase):
    def test_names_each_register_that_no_operand_and_no_clobber_names(self):
        # and each that an instruction names by what it does: a multiply's MACH and MACL, a call's PR and T, and
        # the T of a compare, which GCC keeps across an asm that names none
        for template, registers in (
                ('mov r15,%0', 'R15'), ('mov sp,%0', 'R15'), ('mov.l @(r0,r4),%0', 'R0 and R4'),
                ('fmov fr12,fr13\\n\\tfmov fr12,fr14', 'FR12, FR13 and FR14'), ('fsca fpul,dr2', 'FPUL, FR2 and FR3'),
                ('fipr fv8,fv8', 'FR8, FR9, FR10 and FR11'), ('sts pr,%0', 'PR'), ('sts macl,%0', 'MACL'),
                ('sts mach,%0', 'MACH'), ('MOV R10,%0', 'R10'), ('mov #4,r0\\n\\tmov.l @(r0,%0),%0', 'R0'),
                # a call writes PR and T, a multiply MACL or both halves, and a MAC adds to MACH and MACL, where no
                # operand spells them. a test sets T, and so does an LDC to SR
                ('bsr 1f\\n\\tnop\\n1:', 'PR and T'), ('mul.l %0,%0', 'MACL'),
                ('jsr @%0\\n\\tnop', 'PR, R0, R1, R2, R3, R4, R5, R6, R7, FR0, FR1, FR2, FR3, FR4, FR5, FR6, FR7, FR8, '
                 'FR9, FR10, FR11, FPUL, MACH, MACL and T'),
                ('dmulu.l %0,%0', 'MACH and MACL'), ('mac.l @%0+,@%0+', 'MACH and MACL'), ('tst %0,%0', 'T'),
                ('ldc %0,sr', 'T')):
            with self.subTest(template=template):
                self.assertEqual(said(body(f'__asm__("{template}" : "+r"(*p));'), 'operands'), [loose(registers)])
                self.assertEqual(said(body(f'__asm__ volatile("{template}" : "+r"(*p));'), 'operands'),
                                 [loose(registers)])

    def test_a_clobber_or_a_register_variable_names_a_register(self):
        for clobbers in ('"r0", "fr4", "fr5", "fr6", "fr7", "fpul"', '"r0", "dr4", "dr6", "fpul"',
                         '"R0", "FR4", "FR5", "FR6", "FR7", "FPUL"'):
            with self.subTest(clobbers=clobbers):
                text = body('__asm__("mov #0,r0\\n\\tlds r0,fpul\\n\\tfsca fpul,dr4\\n\\tfsca fpul,dr6\\n\\t'
                            f'fipr fv4,fv4" : : : {clobbers});')
                self.assertEqual(named(text), [])
        text = ('float f(float v)\n{\n    register float x __asm__("fr4") = v;\n'
                '    register float y __asm__("fr5") = v;\n    register double z __asm__("dr6") = v;\n\n'
                '    __asm__("fipr fv4,fv4" : "+f"(z) : "f"(x), "f"(y));\n    return z;\n}\n')
        self.assertEqual(named(text), [])
        self.assertEqual(said(text.replace(', "f"(y)', ''), 'operands'), [loose('FR5')])

    def test_a_clobber_names_no_register_the_template_reads_before_it_writes_it(self):
        # an operand but the last, an address, and a last operand that the instruction reads too: what each reads
        # is what GCC's code left there
        for template, clobbers, said_of in (
                ('mov r4,%0', '"r4"', early('R4')), ('sts pr,%0', '"pr"', early('PR')),
                ('mov.l @r1,%0', '"r1"', early('R1')), ('mov.l %0,@(8,r1)', '"r1"', early('R1')),
                ('add #4,r1\\n\\tmov r1,%0', '"r1"', early('R1')), ('cmp/eq %0,r2', '"r2", "t"', early('R2')),
                ('fsca fpul,dr4\\n\\tfipr fv4,fv4', '"fv4", "fpul"', early('FPUL, FR6 and FR7', them=True)),
                ('fmov.s @%0,fr0\\n\\tfipr fv0,fv0', '"fr0", "fr1", "fr2", "fr3"',
                 early('FR1, FR2 and FR3', them=True)),
                ('mov.l @r1+,r0\\n\\tmov r0,%0', '"r0", "r1"', early('R1')),
                ('mac.l @%0+,@%0+\\n\\tsts macl,r1\\n\\tmov r1,%0', '"mach", "macl", "r1"',
                 early('MACH and MACL', them=True)),
                ('movt r1', '"r1", "t"', early('T')),
                ('rotcl r1', '"r1", "t"', early('R1 and T', them=True)),
                ('mov r5,r1\\n\\tmov r1,%0', '"r1"', loose('R5'))):
            with self.subTest(template=template):
                self.assertEqual(said(body(f'__asm__("{template}" : "+r"(p) : "m"(*p) : {clobbers});'), 'operands'),
                                 [said_of])
        # a template may do both
        self.assertEqual(said(body('__asm__("mov r5,%0\\n\\tmov r1,%0" : "=r"(*p) : : "r1");'), 'operands'),
                         [f"{loose('R5')}, and reads R1 before it writes it, which only its clobbers name"])
        # a move, a load, a set or a conversion writes its last operand without reading it, and a multiply, a
        # call or an instruction that sets T writes what no operand names
        for template, clobbers in (
                ('mov %0,r1\\n\\tadd r1,r1', '"r1"'),
                ('mov %0,r2\\n\\tmov.l @r2+,r1\\n\\tmov r2,r3', '"r1", "r2", "r3"'),
                ('sett\\n\\tmovt r1\\n\\tcmp/eq #1,r1', '"r1", "t"'), ('ldc %0,sr\\n\\tmovt r1', '"r1", "t"'),
                ('lds %0,fpul\\n\\tfloat fpul,fr4\\n\\tfneg fr4', '"fr4", "fpul"'),
                ('mul.l %0,%0\\n\\tsts macl,r1', '"macl", "r1"'), ('dmulu.l %0,%0', '"mach", "macl"'),
                ('tst %0,%0\\n\\tbt 1f\\n\\tnop\\n1:', '"t"'), ('bsr 1f\\n\\tnop\\n1:\\tsts pr,r1', '"pr", "r1", "t"'),
                ('mov %0,r2\\n\\tclrmac\\n\\tmac.l @r2+,@r2+\\n\\tsts macl,r1', '"mach", "macl", "r1", "r2"'),
                ('mova 1f,r0\\n\\tmov.l @r0,r1\\n\\t.align 2\\n1:\\t.long 7', '"r0", "r1"')):
            with self.subTest(template=template):
                self.assertEqual(named(body(f'__asm__ volatile("{template}" : : "r"(p) : {clobbers}, "memory");'),
                                       'operands'), [])

    def test_names_an_operand_that_the_template_takes_against_its_direction(self):
        # GCC takes an input to come out as it went in, an output of = to come in with no value, and one without & to
        # be written once the inputs are read, so that it may share an input's register. the register that the
        # statement picks for an operand is the operand's, by a constraint or a register variable
        held = 'register int *a __asm__("r4") = p;\n    '
        for statement, clause in (
                ('__asm__("add #1,r0" : : "z"(*p));', 'writes R0, an input that GCC takes to be unchanged'),
                ('__asm__("add #1,%0" : : "r"(*p));', 'writes %0, an input that GCC takes to be unchanged'),
                ('__asm__("mov.l @%[at]+,r1" : : [at] "r"(p), "m"(*p) : "r1");',
                 'writes %[at], an input that GCC takes to be unchanged'),
                (f'{held}__asm__("add #4,r4" : : "r"(a));', 'writes R4, an input that GCC takes to be unchanged'),
                ('__asm__("add %1,%0" : "=r"(*p) : "r"(p));',
                 'reads %0 before it writes it, an output that GCC gives no value'),
                ('__asm__("mov #0,%0\\n\\tadd %1,%0" : "=r"(*p) : "r"(p));',
                 'writes %0 before it reads %1, which may share its register without an &'),
                ('__asm__("mov #0,r0\\n\\tmov.l @%1,%0" : "=z"(*p) : "r"(p), "m"(*p));',
                 'writes R0 before it reads %1, which may share its register without an &'),
                # an output of + may share an input's register where the two hold one value, and GCC may base a
                # memory operand's address on an output's register
                ('__asm__("add #1,%0\\n\\tadd %1,%0" : "+r"(*p) : "r"(p));',
                 'writes %0 before it reads %1, which may share its register without an &'),
                ('__asm__("mov #0,%0\\n\\tmov.l %1,%0" : "=r"(*p) : "m"(p[1]));',
                 'writes %0 before it reads %1, which may share its register without an &'),
                ('__asm__("mov #0,%0\\n\\tmov.l %0,%1" : "=r"(*p), "=m"(p[1]));',
                 'writes %0 before it reads %1, which may share its register without an &')):
            with self.subTest(statement=statement):
                self.assertEqual(said(body(statement), 'operands'), [f'an asm whose template {clause}'])
        # each with its operand's direction given: an input that a constraint ties to an output is the output's
        for statement in ('__asm__("add #1,r0" : "+z"(*p));', '__asm__("add #1,%0" : "+r"(*p));',
                          '__asm__("mov.l @%[at]+,r1" : [at] "+r"(p) : "m"(*p) : "r1");',
                          f'{held}__asm__("add #4,r4" : "+r"(a));',
                          '__asm__("add %1,%0" : "=r"(*p) : "r"(p), "0"(*p));',
                          '__asm__("add %1,%0" : [to] "=r"(*p) : "r"(p), "[to]"(*p));',
                          '__asm__("mov #0,%0\\n\\tadd %1,%0" : "=&r"(*p) : "r"(p));',
                          '__asm__("mov #0,%0\\n\\tadd %1,%0" : "=r"(*p) : "i"(4));',
                          '__asm__("mov #0,r0\\n\\tmov.l @%1,%0" : "=&z"(*p) : "r"(p), "m"(*p));',
                          '__asm__("add #1,%0\\n\\tadd %1,%0" : "+&r"(*p) : "r"(p));',
                          '__asm__("add %1,%0\\n\\tadd #1,%0" : "+r"(*p) : "r"(p));',
                          '__asm__("mov #0,%0\\n\\tmov.l %1,%0" : "=&r"(*p) : "m"(p[1]));',
                          '__asm__("mov #0,%0\\n\\tmov.l %0,%1" : "=&r"(*p), "=m"(p[1]));',
                          '__asm__("mov.l %1,%0" : "=r"(*p) : "m"(p[1]));',
                          '__asm__("cmp/eq %1,%0\\n\\tmul.l %1,%0\\n\\tbraf %1" : : "r"(p), "r"(*p)\n'
                          '        : "macl", "t");'):
            with self.subTest(statement=statement):
                self.assertEqual(said(body(statement), 'operands'), [])
        self.assertFalse(asms.memory('[out]'))

    def test_names_an_output_of_eq_that_a_path_may_leave_unset(self):
        # GCC takes the template to write each: one it writes nowhere, or past a branch alone, which the check doesn't
        # follow, it may leave as GCC's code left the register. a branch's delay slot runs before it
        for statement, unwritten in (
                ('__asm__("nop" : "=r"(*p));', '%0'),
                ('__asm__("tst %1,%1\\n\\tbt 1f\\n\\tmov #7,%0\\n1:" : "=r"(*p) : "r"(p) : "t");', '%0'),
                ('__asm__("tst %2,%2\\n\\tbra 1f\\n\\tmov #0,%[a]\\n\\tmov #1,%[b]\\n1:"\n'
                 '        : [a] "=r"(*p), [b] "=r"(p[1]) : "r"(p) : "t");', '%[b]')):
            with self.subTest(statement=statement):
                self.assertEqual(said(body(statement), 'operands'), [
                    f'an asm whose template may leave {unwritten} unset, an output of = that GCC takes it to write'])
        # each written before the branch, in its delay slot, or by the registers of its pair, or given a value by its
        # tie, its +, or GCC, in memory
        for statement in ('__asm__("mov #0,%0\\n\\ttst %1,%1\\n\\tbt 1f\\n\\tmov #7,%0\\n1:"'
                          ' : "=&r"(*p) : "r"(p) : "t");',
                          '__asm__("bra 1f\\n\\tmov #0,%0\\n1:" : "=r"(*p));',
                          '__asm__("dmulu.l %1,%2\\n\\tsts mach,%S0\\n\\tsts macl,%R0"'
                          ' : "=r"(*(long long *)out) : "r"(*p), "r"(p[1]) : "mach", "macl");',
                          '__asm__("tst %1,%1\\n\\tbt 1f\\n\\tmov #7,%0\\n1:" : "=r"(*p) : "r"(p), "0"(*p) : "t");',
                          '__asm__("tst %1,%1\\n\\tbt 1f\\n\\tmov #7,%0\\n1:" : "+r"(*p) : "r"(p) : "t");',
                          '__asm__("mov #1,r1\\n\\tmov.l r1,@%1" : "=m"(*p) : "r"(p) : "r1");'):
            with self.subTest(statement=statement):
                self.assertEqual(named(body(statement)), [])

    def test_names_a_template_that_may_leave_the_fpus_mode_or_its_banks_changed(self):
        # GCC's code takes FPSCR as it left it, and the front bank's floats as its own: an FSCHG that may run alone,
        # or an LDS to FPSCR, leaves FPSCR to a row, and an FRCHG that may run alone writes each FRn
        mode = "an asm whose template may leave FPSCR changed, whose PR, SZ and FR GCC's code takes as it left them"
        for statement in ('__asm__ volatile("fschg");', '__asm__ volatile("lds %0,fpscr" : : "r"(p));',
                          '__asm__ volatile("tst %0,%0\\n\\tbt 1f\\n\\tfschg\\n1:\\tfschg" : : "r"(p) : "t");'):
            with self.subTest(statement=statement):
                self.assertEqual(said(body(statement), 'operands'), [mode])
        front = [f'"fr{number}"' for number in range(16)]
        self.assertEqual(said(body('__asm__ volatile("frchg");'), 'operands'), [loose(
            'FR0, FR1, FR2, FR3, FR4, FR5, FR6, FR7, FR8, FR9, FR10, FR11, FR12, FR13, FR14 and FR15')])
        self.assertEqual(said(body(f'__asm__ volatile("frchg" : : : {", ".join(front[:-1])});'), 'operands'),
                         [loose('FR15')])
        # a pair on the template's one path puts back what the first changes, and a swap left in place names the
        # whole front bank
        for statement in ('__asm__ volatile("fschg\\n\\tfschg");', '__asm__ volatile("frchg\\n\\tfrchg");',
                          f'__asm__ volatile("frchg" : : : {", ".join(front)});'):
            with self.subTest(statement=statement):
                self.assertEqual(named(body(statement), 'operands'), [])

    def test_a_call_changes_what_gccs_convention_lets_its_callee_change(self):
        # R0 to R7, FR0 to FR11, FPUL, MACH, MACL and T, with the call's own PR. a callee that keeps more, as a
        # convention of its own says, takes a row. a BSR to the template's own label is no call
        text = ('int call(int (*callee)(int), int value)\n{\n    register int in __asm__("r4") = value;\n'
                '    int out;\n\n    __asm__ volatile("jsr @%2\\n\\tnop\\n\\tmov r0,%0"\n'
                '                     : "=r"(out), "+r"(in) : "r"(callee)\n'
                '                     : "r0", "r1", "r2", "r3", "r5", "r6", "r7", "fr0", "fr1", "fr2", "fr3",\n'
                '                       "fr4", "fr5", "fr6", "fr7", "fr8", "fr9", "fr10", "fr11", "fpul", "mach",\n'
                '                       "macl", "pr", "t", "memory");\n    return out;\n}\n')
        self.assertEqual(named(text), [(6, 'call', 'registers')])
        self.assertEqual(said(text.replace('"=r"(out), "+r"(in) : "r"(callee)', '"=r"(out) : "r"(callee), "r"(in)'),
                              'operands'), [
            'an asm whose template writes R4, an input that GCC takes to be unchanged'])
        narrow = body('__asm__ volatile("mov %2,r1\\n\\tjsr @%3\\n\\tmov %1,r0\\n\\tmov r0,%0"\n'
                      '        : "=r"(*p) : "r"(p), "r"(out), "r"(p[1]) : "r0", "r1", "pr", "t", "memory");')
        self.assertEqual(said(narrow, 'operands'), [loose(
            'R2, R3, R4, R5, R6, R7, FR0, FR1, FR2, FR3, FR4, FR5, FR6, FR7, FR8, FR9, FR10, FR11, FPUL, MACH and '
            'MACL')])
        local = body('__asm__ volatile("bsr 1f\\n\\tnop\\n1:\\tsts pr,%0" : "=r"(*p) : : "pr", "t");')
        self.assertEqual(named(local, 'operands'), [])

    def test_a_constraint_that_picks_one_register_names_it(self):
        for statement in ('__asm__("mov.l @(r0,%1),%0" : "=r"(*p) : "r"(p), "z"(4), "m"(p[1]));',
                          '__asm__("fmov fr0,fr4\\n\\tfmov fr4,%0" : "=f"(*out) : "w"(*out) : "fr4");',
                          '__asm__("sts fpul,%0" : "=r"(*p) : "y"(*out));'):
            with self.subTest(statement=statement):
                self.assertEqual(named(body(statement)), [])
        # a constraint that allows another register names none
        self.assertEqual(said(body('__asm__("mov.l @(r0,%1),%0" : "=r"(*p) : "r"(p), "rz"(4), "m"(p[1]));'),
                              'operands'), [loose('R0')])

    def test_passes_the_registers_that_volatile_answers_and_a_symbol_that_holds_a_registers_name(self):
        for template in ('fldi0 fr0\\n\\tfldi0 fr1\\n\\tfldi0 fr2\\n\\tfldi1 fr3\\n\\tftrv xmtrx,fv0', 'fmov xd0,@%0',
                         'stc sr,%0', 'stc r0_bank,%0', 'sts fpscr,%0',
                         'mov.l r0_copy,%0', 'mov.l .Lr4,%0', 'bra _sp$pr'):
            with self.subTest(template=template):
                self.assertEqual(named(body(f'__asm__ volatile("{template}" : "+r"(p)\n'
                                            '        : : "fr0", "fr1", "fr2", "fr3", "pr", "t", "memory");'),
                                       'operands'), [])

    def test_passes_an_asm_at_file_scope(self):
        # code of its own, with none of GCC's around it: a note may still name it
        text = ('__asm__("\\t.global _entry\\n_entry:\\n\\tmov.l @(r0,r15),r5\\n\\tmov.l " SLOT ",r15\\n\\trts\\n");\n'
                '__asm__("_dot:\\n\\tfldi0 fr0\\n\\tfldi0 fr1\\n\\tfldi0 fr2\\n\\tfldi0 fr3\\n\\tfmov fr0,fr4\\n\\t"\n'
                '        "fipr fv0,fv0\\n");\n')
        self.assertEqual(named(text), [(2, None, 'shuffle')])


class Sources(TreeTest):
    """The tree's own statements, each changed as a slip would change it."""

    def test_names_each_cursor_of_the_point_kernel_without_its_ampersand(self):
        # each advances before the kernel reads skip or step, an input that may hold its value, and so its register
        text = (ROOT / 'engine/dc/xmtrx.c').read_text()
        self.write('a.c', text)
        self.assertEqual(asms.hits('a.c', code('a.c', GCC)), [])
        for cursor in ('in', 'end', 'count'):
            with self.subTest(cursor=cursor):
                self.assertEqual(text.count(f'[{cursor}] "+&r"'), 1)
                self.write('a.c', text.replace(f'[{cursor}] "+&r"', f'[{cursor}] "+r"'))
                found = asms.hits('a.c', code('a.c', GCC))
                self.assertEqual([(hit.rule, hit.text.split(' before ')[0]) for hit in found],
                                 [('operands', f'an asm whose template writes %[{cursor}]')])

    def test_names_the_barrier_of_a_mask_change_or_a_queues_send_where_it_is_not(self):
        # each needs its own "memory" clobber: on the LDC that changes the mask, not the STC that reads it, and on
        # the PREF, which a memory input describes no send of. the table answers strcpy's call
        text = (ROOT / 'sdk/include/machine.h').read_text()
        lines = text.split('\n')
        stc, ldc, pref = (lines.index(f'    __asm__ volatile({line});') + 1 for line in (
            '"stc sr,%0" : "=r"(sr)', '"ldc %0,sr" : : "r"(sr) : "t", "memory"', '"pref @%0" : : "r"(p) : "memory"'))

        def found(changed):
            self.write('a.h', changed)
            return [(hit.line, hit.rule, hit.text) for hit in asms.hits('a.h', code('a.h', GCC))
                    if hit.name != '_builtin_strcpy']
        self.assertEqual(found(text), [])
        moved = text.replace(lines[stc - 1], lines[stc - 1].replace('(sr));', '(sr) : : "memory");'), 1)
        self.assertEqual(found(moved.replace('"t", "memory");', '"t");', 1)),
                         [(stc, 'memory', NONE), (ldc, 'memory', CLOBBERED)])
        self.assertEqual(found(text.replace('"r"(p) : "memory");', '"r"(p), "m"(*(char *)p));')),
                         [(pref, 'memory', CLOBBERED)])


class Memory(unittest.TestCase):
    def test_names_a_clobber_where_operands_name_what_the_template_reaches(self):
        # none has a memory operand, and memory operands can take the clobber's place. R0 is the z operand's, so no
        # clobber names it
        for template in ('fmov.s @%[in],fr0', 'mov.l @(r0,%0),r1', 'mov.l r0,@(4,%0)',
                         'movca.l r0,@%0\\n\\tmov.l r0,@(4,%0)', 'fmov.s @(%[offset], %[in]),fr0'):
            with self.subTest(template=template):
                text = body(f'__asm__("{template}" : : [in] "r"(p), [offset] "z"(4) : "r1", "fr0", "t", "memory");')
                self.assertEqual(asms.hits('a.c', text), [asms.Hit('a.c', 3, 'f', 'memory', THROUGH)])

    def test_names_a_clobber_where_the_template_reaches_no_memory(self):
        for template in ('mov %0,r1\\n\\tadd #4,r1', 'mov.l 1f,r1\\n\\tnop\\n1:\\t.long 4',
                         'jmp @%0\\n\\tnop'):
            with self.subTest(template=template):
                text = body(f'__asm__ volatile("{template}" : : "r"(p), "m"(*p) : "r1", "fr0", "t", "memory");')
                self.assertEqual(asms.hits('a.c', text), [asms.Hit('a.c', 3, 'f', 'memory', NONE)])

    def test_a_memory_operand_that_the_template_takes_is_reached_through_its_operands(self):
        # GCC prints the operand as its address, and a register variable's register is its operand's
        for statement in ('__asm__("fmov.s %1,fr0" : : "r"(p), "m"(*p) : "fr0", "memory");',
                          '__asm__("mov.l %[at],r1" : : [at] "m"(*p) : "r1", "memory");'):
            with self.subTest(statement=statement):
                self.assertEqual(said(body(statement), 'memory'), [THROUGH])
                self.assertEqual(named(body(statement.replace(', "memory"', ''))), [])
        held = 'register int *a __asm__("r4") = p;\n    '
        for template, inputs, word in (('mov.l @r4,r1', '"r"(a)', '*a'),
                                       ('mov.l @(r0,r4),r1', '"r"(a), "z"(4)', 'a[1]')):
            with self.subTest(template=template):
                text = body(f'{held}__asm__("{template}" : : {inputs} : "r1", "memory");')
                self.assertEqual(said(text, 'memory'), [THROUGH])
                self.assertEqual(said(text.replace(', "memory"', ''), 'memory'), [UNNAMED])
                self.assertEqual(named(text.replace(', "memory"', '').replace(inputs, f'{inputs}, "m"({word})')), [])

    def test_the_clobber_stands_where_no_operand_names_what_the_template_reaches(self):
        for template in ('mov.l @r4,r0', 'mov.l r0,@(8,r15)', 'mov.l @(r0,gbr),r0', 'jsr @%0\\n\\tnop', 'bsr 1f',
                         'bsrf %0', 'trapa %0', 'tas.b @%0', 'pref @%0', 'ldc %0,sr', 'ldc.l @r15+,sr', 'sleep',
                         'ocbi @%0', 'ocbp @%0', 'ocbwb @%0',
                         'fmov.s @%0+,fr0\\n\\tfmov.s fr0,@r5', 'mov %0,r1\\n\\tmov.l @r1,r2',
                         'mova 1f,r0\\n\\tmov.l @r0,r1\\n\\tbra 2f\\n\\tnop\\n\\t.align 2\\n1:\\t.long 7\\n2:'):
            with self.subTest(template=template):
                self.assertEqual(named(body(f'__asm__ volatile("{template}" : : "r"(p) : "memory");'), 'memory'), [])

    def test_names_memory_that_no_operand_names_where_the_statement_names_none(self):
        # GBR's and PC's are no operand's whatever gives the offset, and a register variable is in scope or not
        for template in ('mov.l @r4,r0', 'mov.l r0,@(8,r15)', 'mov.l @(%0,gbr),r0', 'ocbi @%0',
                         'ocbp @%0', 'ocbwb @%0', 'mov.l @r15+,r0', 'mov %0,r1\\n\\tmov.l @r1,r0',
                         'mova 1f,r0\\n\\tmov.l @r0,r1\\n\\tbra 2f\\n\\tnop\\n1:\\n2:'):
            with self.subTest(template=template):
                text = body(f'__asm__ volatile("{template}" : : "i"(4) : "r0", "r1", "pr", "t");')
                self.assertEqual(said(text, 'memory'), [REACHED])
                self.assertEqual(said(text.replace('"t");', '"t", "memory");'), 'memory'), [])
                # a memory operand names what the statement reaches, as its author takes it, an input for a load and
                # an output for a store. an OCBI drops a line, which may read otherwise after it, and an OCBP or an
                # OCBWB writes one back, which must hold GCC's stores first
                stores = template in ('mov.l r0,@(8,r15)', 'ocbi @%0')
                # an output comes first, so the template takes the constant as %1
                stored = (text.replace(': : "i"(4)', ': "=m"(*p) : "i"(4)')
                          .replace(template, template.replace('%0', '%1')))
                loaded = text.replace(': : "i"(4)', ': : "i"(4), "m"(*p)')
                self.assertEqual(said(stored if stores else loaded, 'memory'), [])
                self.assertEqual(said(loaded if stores else stored, 'memory'), [STORED if stores else LOADED])
        # what a callee or a trap's handler does, what a lock guards, what an interrupt's handler does once the mask
        # changes or while a SLEEP waits, and where a store queue goes, only the clobber names
        for template in ('jsr @%0\\n\\tnop', 'bsr 1f', 'bsrf %0', 'trapa %0', 'tas.b @r1', 'ldc r1,sr', 'sleep',
                         'pref @r1'):
            with self.subTest(template=template):
                text = body(f'__asm__ volatile("{template}" : "+m"(*p) : "i"(4) : "r0", "r1", "pr", "t");')
                self.assertEqual(said(text, 'memory'), [CLOBBERED])
                self.assertEqual(said(text.replace('"t");', '"t", "memory");'), 'memory'), [])
        text = ('void f(int *p)\n{\n    {\n        register int *a __asm__("r4") = p;\n    }\n'
                '    register int *b __asm__("r5") = p;\n\n'
                '    __asm__("mov.l @r4,r0\\n\\tmov.l @r5,r1" : : "r"(a), "r"(b) : "r0", "r1");\n}\n')
        self.assertEqual(said(text, 'memory'), [REACHED])

    def test_reads_whether_an_instruction_loads_or_stores_by_where_its_address_lies(self):
        # an address after another operand is a store's, but a MAC's or a TST.B's, which load, and an AND.B's, an
        # OR.B's or an XOR.B's, which load and store
        for template, operands, memory in (
                ('mov.b r1,@(r0,gbr)', ': "=m"(*p) : "z"(0), "r"(1)', []),
                ('tst.b #1,@(r0,gbr)', ': : "z"(0), "m"(*p) : "t"', []),
                ('mac.l @%0+,@%1+', ': "+r"(p), "+r"(out) : "m"(*p), "m"(*out) : "mach", "macl"', []),
                ('and.b #1,@(r0,gbr)', ': "+m"(*p) : "z"(0)', []),
                ('or.b #1,@(r0,gbr)', ': "=m"(*p) : "z"(0)', [LOADED]),
                ('xor.b #1,@(r0,gbr)', ': : "z"(0), "m"(*p)', [STORED])):
            with self.subTest(template=template):
                self.assertEqual(said(body(f'__asm__ volatile("{template}" {operands});'), 'memory'), memory)

    def test_reads_no_sh_constant_as_memory(self):
        # SH's constraints of three letters: S and two more is memory, and the others give constants, each here one
        # that it takes
        for given, value, memory in (('Jmb', '255', False), ('Jmw', '0xffff', False), ('Pso', '64', False),
                                     ('I08', '64', False), ('K08', '255', False), ('Sra', '*p', True),
                                     ('Sua', '*p', True), ('Snd', '*p', True), ('m', '*p', True)):
            with self.subTest(given=given):
                self.assertEqual(asms.memory(given), memory)
                text = body(f'__asm__("mov.l @%1,%0" : "=r"(*p) : "r"(p), "{given}"({value}));')
                self.assertEqual(said(text, 'memory'), [] if memory else [UNNAMED])
        # a constraint that allows memory among other places, or marks how the operand is used, is one too
        for given in ('rm', 'o', 'V', '<', '>', '=m', '+m'):
            with self.subTest(given=given):
                self.assertTrue(asms.memory(given))

    def test_names_a_memory_operand_that_the_template_takes_against_its_direction(self):
        # GCC prints such an operand as its address, and reads its direction from its constraint: an input or an
        # output of + for a load, and an output for a store. the copy here goes from p[1] to *p
        text = body('__asm__("mov.l %1,r0\\n\\tmov.l r0,%0" : "=m"(*p) : "m"(p[1]) : "r0");')
        self.assertEqual(named(text), [])
        backwards = text.replace('%1,r0', '%0,r0').replace('r0,%0', 'r0,%1')
        self.assertEqual(said(backwards, 'memory'), [
            'an asm whose template loads %0, an output that GCC gives no value, and stores to %1, an input that '
            'GCC takes to be unchanged, with no "memory" clobber'])
        self.assertEqual(said(backwards.replace('"=m"', '"+m"'), 'memory'), [
            'an asm whose template stores to %1, an input that GCC takes to be unchanged, with no "memory" clobber'])
        self.assertEqual(said(backwards.replace('"r0");', '"r0", "memory");'), 'memory'), [THROUGH])

    def test_an_operand_that_names_what_a_register_reaches_allows_memory_alone(self):
        # GCC may give one of rm a register in the object's place: then it takes the asm to reach none of it
        for statement in ('__asm__("mov.l %2,@%1" : "=m"(*p) : "r"(p), "r"(4));',
                          '__asm__("mov.l @%1,%0" : "=r"(*out) : "r"(p), "m"(*p));',
                          '__asm__("mov.l @%1,r1\\n\\tmov.l r1,@%1" : "+m"(*p) : "r"(p) : "r1");'):
            with self.subTest(statement=statement):
                self.assertEqual(named(body(statement)), [])
                self.assertEqual(said(body(statement.replace('m"(*p)', 'rm"(*p)')), 'memory'), [UNNAMED])

    def test_the_clobber_stands_on_a_barrier(self):
        # a template with no instruction: the clobber is its whole use
        for statement in ('__asm__ volatile("" : : : "memory");', 'asm("" : : "r"(p) : "memory");',
                          '__asm__ volatile("\\n\\t! nothing\\n" : : "m"(*p) : "r1", "memory");'):
            with self.subTest(statement=statement):
                self.assertEqual(named(body(statement)), [])

    def test_memory_operands_in_the_clobbers_place_pass(self):
        text = body('__asm__("fmov.s @%[in]+,fr0\\n\\tfmov.s fr0,@%[out]"\n'
                    '        : [in] "+&r"(p), "=m"(*(float (*)[])out)\n'
                    '        : [out] "r"(out), "m"(*(const float (*)[])p)\n        : "fr0");')
        self.assertEqual(named(text), [])
        self.assertEqual(named(text.replace('"fr0");', '"fr0", "memory");')), [(3, 'f', 'memory')])

    def test_names_a_load_or_a_store_that_the_statement_names_no_memory_for(self):
        # taking the clobber off a template that goes through an operand's register leaves a statement to fail. memory
        # operands that name what it reads and writes pass it: an input or an output of + for a load, an output for a
        # store, the word at 4 past p for an @(4,...) or an @(r0,...) with R0 4, and for a MOVCA.L the 32 bytes of the
        # cache line it claims, to which p is aligned
        for template, word, stores, clobbers in (
                ('fmov.s @%[at],fr0', '*p', False, '"fr0"'),
                ('fldi0 fr0\\n\\tfmov.s fr0,@%[at]', '*p', True, '"fr0"'),
                ('mov #4,r0\\n\\tfmov.s @(r0,%[at]),fr0', 'p[1]', False, '"r0", "fr0"'),
                ('mov #0,r0\\n\\tmovca.l r0,@%[at]', '*(int (*)[8])p', True, '"r0"'),
                ('mov.l @(4,%[at]),r0', 'p[1]', False, '"r0"')):
            with self.subTest(template=template):
                text = body(f'__asm__("{template}" : : [at] "r"(p) : "r0", "fr0");')
                self.assertEqual(asms.hits('a.c', text), [asms.Hit('a.c', 3, 'f', 'memory', UNNAMED)])
                self.assertEqual(said(text.replace('"fr0");', '"fr0", "memory");'), 'memory'), [THROUGH])
                # GCC reads an input and an output of +, and takes an output to be written: what the template loads
                # needs the one, and what it stores the other
                for constraint in ('m', 'o'):
                    read = body(f'__asm__("{template}" : : [at] "r"(p), "{constraint}"({word}) : {clobbers});')
                    written = body(f'__asm__("{template}" : "={constraint}"({word}) : [at] "r"(p) : {clobbers});')
                    self.assertEqual(named(written if stores else read), [])
                    self.assertEqual(said(read if stores else written, 'memory'), [STORED if stores else LOADED])
                self.assertEqual(named(body(f'__asm__("{template}" : "+m"({word}) : [at] "r"(p) : {clobbers});')), [])

    def test_a_jump_and_a_literal_reach_no_memory_of_the_statements(self):
        # a jump's target is code, and a literal of the template's own is no memory that GCC's code reaches
        for template in ('jmp @%0\\n\\tnop', 'mov.l 1f,r0\\n1:\\t.long 4'):
            with self.subTest(template=template):
                self.assertEqual(named(body(f'__asm__ volatile("{template}" : : "r"(p) : "r0", "pr");'), 'memory'),
                                 [])


    def test_an_address_is_an_operands_where_its_base_is(self):
        # a MOVA computes an address and reaches no memory there, and an operand that the template names with a
        # letter prints a displacement, no register of an operand's
        text = body('__asm__ volatile("mova @(4,pc),r0\\n\\tmov r0,%0" : "=r"(*p) : : "r0", "memory");')
        self.assertEqual(said(text, 'memory'), [NONE])
        self.assertEqual(said(text.replace(', "memory"', ''), 'memory'), [])
        text = body('__asm__("mov %1,r1\\n\\tmov.l @(%O[at],r1),%0" : "=r"(*p) : "r"(p), [at] "i"(4) : "r1");')
        self.assertEqual(said(text, 'memory'), [REACHED])
        self.assertEqual(said(text.replace('"r1");', '"r1", "memory");'), 'memory'), [])


class Registers(unittest.TestCase):
    def test_counts_the_floats_a_clobber_list_names(self):
        self.assertEqual(asms.floats(('r0', 'fr0', 'FR11', 'fpul', 't', 'pr', 'memory', 'fr1x')), 2)
        self.assertEqual(asms.floats(('dr0', 'fv4', 'fr8')), 7)
        # a float that two of them name counts once
        self.assertEqual(asms.floats(('fv0', 'fv4', 'fr0', 'DR2', 'fr7')), 8)

    def test_notes_a_list_past_two_vector_registers(self):
        listed = [f'"fr{number}"' for number in range(asms.FLOATS + 1)]
        text = body(f'__asm__("fldi0 fr0" : : : {", ".join(listed)});')
        self.assertEqual(asms.hits('a.c', text), [asms.Hit(
            'a.c', 3, 'f', 'registers', "its clobbers name 9 float registers, more than two vector registers' 8")])
        self.assertEqual(named(body(f'__asm__("fldi0 fr1" : : : {", ".join(listed[1:])}, "fpul", "r0");')), [])
        self.assertEqual(named(body('__asm__("fldi0 fr0" : : : "fv0", "fv4", "fr8");')), [(3, 'f', 'registers')])
        self.assertEqual(named(body('__asm__("fldi0 fr0" : : : "fv0", "fv4", "fr0");')), [])


class Shuffle(unittest.TestCase):
    def test_counts_a_fiprs_moves_and_its_other_instructions(self):
        template = ('mov #4,r0\n\tfmov.s @%0,fr0\n\tfmov.s @(r0,%0),fr1\n\tfldi0 fr2\n\tfldi1 fr3\n\tlds %1,fpul\n\t'
                    'fsts fpul,fr4\n\tflds fr4,fpul\n\tsts fpul,%1\n\tfneg fr1\n\tfipr fv0,fv0\n\tadd #4,%0')
        self.assertEqual(asms.shuffle(template), (9, 3))
        self.assertIsNone(asms.shuffle(template.replace('fipr fv0,fv0', 'ftrv xmtrx,fv0')))

    def test_notes_a_fipr_fed_by_more_moves_than_a_vector_register_holds(self):
        moves = ['fmov.s @%0+,fr0', 'fmov.s @%0+,fr1', 'fmov.s @%0+,fr2', 'fldi0 fr3', 'fmov fr0,fr4']
        # a run of words without a bound: the template loads three, and six where it runs its moves twice
        text = body('__asm__("%s\\n\\tfipr fv0,fv0" : "+r"(p) : "m"(*(const int (*)[])p)\n'
                    '        : "fr0", "fr1", "fr2", "fr3", "fr4");' % '\\n\\t'.join(moves))
        self.assertEqual(asms.hits('a.c', text), [asms.Hit(
            'a.c', 3, 'f', 'shuffle', 'its template runs 5 moves around its FIPR alone, more than 4 to one')])
        self.assertEqual(named(text.replace('fmov fr0,fr4\\n\\t', '')), [])
        self.assertEqual(named(text.replace('fmov fr0,fr4', 'fneg fr0')), [])
        twice = text.replace('fipr fv0,fv0', 'fipr fv0,fv0\\n\\t' + '\\n\\t'.join(moves) + '\\n\\tfipr fv0,fv0')
        self.assertEqual(asms.hits('a.c', twice), [asms.Hit(
            'a.c', 3, 'f', 'shuffle',
            'its template runs 10 moves around 2 other instructions, a FIPR among them, more than 4 to one')])

    def test_notes_no_template_without_a_fipr(self):
        self.assertEqual(named(body('__asm__("mov %0,r0\\n\\tmov r0,r1\\n\\tmov r1,r2" : : "r"(p)\n'
                                    '        : "r0", "r1", "r2");')), [])


# a statement that fails the volatile and the memory rule, one that earns each of the two notes, and one that
# fails the macro and the operands rule
FAULTY = ('void f(int *p)\n{\n    __asm__ volatile("mov.l @%1,%0" : "=r"(*p) : "r"(p) : "memory");\n}\n'
          'void g(void)\n{\n    __asm__("fldi0 fr0\\n\\tfldi0 fr1\\n\\tfldi0 fr2\\n\\tfldi0 fr3\\n\\tfldi0 fr8\\n\\t"\n'
          '            "fipr fv0,fv0"\n'
          '            : : : "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fr8");\n}\n')
UNREAD = 'void h(int *p)\n{\n    __asm__(PART "mov r15,%0" : "=r"(*p));\n}\n'
TABLE = 'config/asms.txt'


class Table(TreeTest):
    def rows(self, text):
        """text's rows, and the problems of its lines."""
        problems = []
        return asms.rows(TABLE, text, problems), problems

    def test_reads_each_row_and_no_comment(self):
        text = ('# path function rule reason\n\nsrc/a.c  f  memory  a lock: the reason # and why\n'
                '   # src/a.c g volatile commented out\nsrc/a.h MACRO shuffle play keeps its bits\n')
        self.assertEqual(self.rows(text), ([asms.Row(3, 'src/a.c', 'f', 'memory'),
                                            asms.Row(5, 'src/a.h', 'MACRO', 'shuffle')], []))

    def test_a_row_gives_its_reason_names_a_rule_and_repeats_none(self):
        text = ('src/a.c f memory\nsrc/a.c f fast the reason\nsrc/a.c f memory the reason\nsrc/a.c f volatile why\n'
                'src/a.c f memory another reason\nsrc/a.c\nsrc/a.c f memory # the reason\n'
                'src/a.c f macro why\nsrc/a.c f operands why\n')
        self.assertEqual(self.rows(text), ([asms.Row(3, 'src/a.c', 'f', 'memory'),
                                            asms.Row(4, 'src/a.c', 'f', 'volatile'),
                                            asms.Row(8, 'src/a.c', 'f', 'macro'),
                                            asms.Row(9, 'src/a.c', 'f', 'operands')], [
            f'{TABLE}:1: not a row: PATH FUNCTION RULE REASON',
            f'{TABLE}:2: fast: no rule: one of macro, volatile, operands, memory, registers, shuffle',
            f'{TABLE}:5: src/a.c f memory: line 3 answers it already',
            f'{TABLE}:6: not a row: PATH FUNCTION RULE REASON',
            f'{TABLE}:7: not a row: PATH FUNCTION RULE REASON']))

    def check(self, path, *rows, text=FAULTY):
        """What a run says of text, the file at path, under rows."""
        return asms.check(asms.hits(path, text), TABLE,
                          [asms.Row(number, *row.split()) for number, row in enumerate(rows, 1)], [path])

    def test_a_failure_fails_and_a_note_is_printed_where_no_row_answers(self):
        self.assertEqual(self.check('src/a.c'), ([
            f'src/a.c:3: f: {NEEDLESS}, and no row of {TABLE} answers it',
            f'src/a.c:3: f: {THROUGH}, and no row of {TABLE} answers it'], [
            "src/a.c:7: note: g: its clobbers name 9 float registers, more than two vector registers' 8",
            'src/a.c:7: note: g: its template runs 5 moves around its FIPR alone, more than 4 to one']))
        self.assertEqual(self.check('src/a.c', text=UNREAD), ([
            f'src/a.c:3: h: {supplied("template")}, and no row of {TABLE} answers it',
            f'src/a.c:3: h: {loose("R15")}, and no row of {TABLE} answers it'], []))

    def test_a_row_answers_its_functions_statements_under_its_rule_alone(self):
        problems, notes = self.check('src/a.c', 'src/a.c f memory', 'src/a.c g shuffle')
        self.assertEqual(problems, [f'src/a.c:3: f: {NEEDLESS}, and no row of {TABLE} answers it'])
        self.assertEqual(notes, ["src/a.c:7: note: g: its clobbers name 9 float registers, more than two vector "
                                 "registers' 8"])
        self.assertEqual(self.check('src/a.c', 'src/a.c f memory', 'src/a.c f volatile', 'src/a.c g shuffle',
                                    'src/a.c g registers'), ([], []))
        self.assertEqual(self.check('src/a.c', 'src/a.c h macro', text=UNREAD),
                         ([f'src/a.c:3: h: {loose("R15")}, and no row of {TABLE} answers it'], []))
        self.assertEqual(self.check('src/a.c', 'src/a.c h macro', 'src/a.c h operands', text=UNREAD), ([], []))

    def test_a_row_that_answers_nothing_fails(self):
        rows = ('src/a.c f memory', 'src/a.c f volatile', 'src/a.c g shuffle', 'src/a.c g registers')
        stale = ('src/a.c g memory', 'src/a.c h volatile', 'src/b.c f memory', 'src/a.c f registers',
                 'src/a.c f macro', 'src/a.c f operands')
        self.assertEqual(self.check('src/a.c', *rows, *stale), ([
            f'{TABLE}:5: src/a.c g memory: answers nothing: the rule names no asm of g in src/a.c',
            f'{TABLE}:6: src/a.c h volatile: answers nothing: the rule names no asm of h in src/a.c',
            f'{TABLE}:7: src/b.c f memory: answers nothing: no file is at src/b.c',
            f'{TABLE}:8: src/a.c f registers: answers nothing: the rule names no asm of f in src/a.c',
            f'{TABLE}:9: src/a.c f macro: answers nothing: the rule names no asm of f in src/a.c',
            f'{TABLE}:10: src/a.c f operands: answers nothing: the rule names no asm of f in src/a.c'], []))

    def test_a_row_names_a_file_by_its_path_from_the_root_however_the_run_spells_it(self):
        rows = ('src/a.c f memory', 'src/a.c f volatile', 'src/a.c g shuffle', 'src/a.c g registers')
        for spelling in ('./src/a.c', 'src/./a.c', os.path.abspath('src/a.c')):
            with self.subTest(spelling=spelling):
                self.assertEqual(self.check(spelling, *rows), ([], []))
                self.assertEqual(self.check(spelling)[0][0],
                                 f'{spelling}:3: f: {NEEDLESS}, and no row of {TABLE} answers it')


class Main(TreeTest):
    def test_passes_sound_files_and_fails_each_problem_by_its_place(self):
        self.write('src/a.h', SOUND)
        self.write('src/b.h', 'int plain(void);\n')
        self.write(TABLE, '# no exception\n')
        self.assertEqual(run(asms.main, 'src/a.h', 'src/b.h'), (0, ''))
        self.write('src/a.c', FAULTY + UNREAD)
        status, output = run(asms.main, 'src/a.h', 'src/a.c', 'src/b.h')
        self.assertEqual(status, 1)
        self.assertEqual(output.splitlines()[:2], [
            "src/a.c:7: note: g: its clobbers name 9 float registers, more than two vector registers' 8",
            'src/a.c:7: note: g: its template runs 5 moves around its FIPR alone, more than 4 to one'])
        self.assertEqual([line.split(': ', 1)[1] for line in output.splitlines()[2:]], [
            f'src/a.c:3: f: {NEEDLESS}, and no row of {TABLE} answers it',
            f'src/a.c:3: f: {THROUGH}, and no row of {TABLE} answers it',
            f'src/a.c:13: h: {supplied("template")}, and no row of {TABLE} answers it',
            f'src/a.c:13: h: {loose("R15")}, and no row of {TABLE} answers it'])

    def test_a_note_fails_nothing(self):
        self.write('src/a.c', FAULTY)
        self.write(TABLE, 'src/a.c f volatile its reason\nsrc/a.c f memory its reason\n')
        status, output = run(asms.main, 'src/a.c')
        self.assertEqual((status, len(output.splitlines())), (0, 2), output)
        self.write(TABLE, 'src/a.c f volatile its reason\nsrc/a.c f memory its reason\n'
                          'src/a.c g registers its reason\nsrc/a.c g shuffle its reason\n')
        self.assertEqual(run(asms.main, 'src/a.c'), (0, ''))

    def test_passes_over_the_rows_of_a_file_it_is_not_given(self):
        # but for a row that names no file
        self.write('src/a.c', FAULTY)
        self.write('src/b.c', 'void plain(void);\n')
        rows = ('src/a.c f volatile its reason\nsrc/a.c f memory its reason\n'
                'src/a.c g registers its reason\nsrc/a.c g shuffle its reason\n')
        self.write(TABLE, rows)
        self.assertEqual(run(asms.main, 'src/b.c'), (0, ''))
        self.write(TABLE, rows + 'src/c.c f memory its reason\n')
        status, output = run(asms.main, 'src/b.c')
        self.assertEqual(status, 1)
        self.assertEqual([line.split(': ', 1)[1] for line in output.splitlines()],
                         [f'{TABLE}:5: src/c.c f memory: answers nothing: no file is at src/c.c'])

    def test_fails_a_row_of_a_file_it_is_not_given_where_it_is_given_all(self):
        # a full run, as make lint's, reads every file a row may name: a row of another names a file it never reads
        self.write('src/a.c', FAULTY)
        self.write('PORTS.md', 'the port\n')
        rows = ('src/a.c f volatile its reason\nsrc/a.c f memory its reason\n'
                'src/a.c g registers its reason\nsrc/a.c g shuffle its reason\n')
        self.write(TABLE, rows + 'PORTS.md f memory its reason\n')
        self.assertEqual(run(asms.main, 'src/a.c'), (0, ''))
        status, output = run(asms.main, '--all', 'src/a.c')
        self.assertEqual(status, 1)
        self.assertEqual([line.split(': ', 1)[1] for line in output.splitlines()],
                         [f'{TABLE}:5: PORTS.md f memory: answers nothing: the run reads no file at PORTS.md'])
        self.write(TABLE, rows)
        self.assertEqual(run(asms.main, '--all', 'src/a.c'), (0, ''))

    def test_fails_on_the_tables_own_problems(self):
        self.write('src/a.h', SOUND)
        self.write(TABLE, 'src/a.h claim memory\nsrc/a.h claim memory a flag\n')
        status, output = run(asms.main, 'src/a.h')
        self.assertEqual(status, 1)
        self.assertEqual([line.split(': ', 1)[1] for line in output.splitlines()], [
            f'{TABLE}:1: not a row: PATH FUNCTION RULE REASON',
            f'{TABLE}:2: src/a.h claim memory: answers nothing: the rule names no asm of claim in src/a.h'])

    def test_reads_the_table_allow_names(self):
        self.write('src/a.c', FAULTY)
        self.write('other.txt', 'src/a.c f volatile its reason\nsrc/a.c f memory its reason\n'
                                'src/a.c g registers its reason\nsrc/a.c g shuffle its reason\n')
        self.assertEqual(run(asms.main, '--allow', 'other.txt', 'src/a.c'), (0, ''))
        # without the default table, a file no rule names fails, on the table alone
        self.write('src/b.h', SOUND)
        status, output = run(asms.main, 'src/b.h')
        self.assertEqual((status, output.split(': ', 1)[1]), (1, f'{TABLE}: No such file or directory'))

    def test_helps_without_its_docstring(self):
        tools = os.path.dirname(asms.__file__)
        result = subprocess.run([sys.executable, '-OO', os.path.join(tools, 'asms.py'), '--help'],
                                capture_output=True, text=True, env={**os.environ, 'PYTHONPATH': tools})
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('usage: asms', result.stdout)


class Docstring(unittest.TestCase):
    def test_names_each_rule_and_gives_each_threshold_its_value(self):
        said = ' '.join(asms.__doc__.split())
        rules = (*asms.FAILURES, *asms.NOTES)
        for rule in rules:
            with self.subTest(rule=rule):
                self.assertIn(f' - {rule}: ', said)
        self.assertEqual(len(rules), 6)
        self.assertIn('one of the six rules above by its name', said)
        self.assertIn(f'That is {asms.FLOATS} floats, which FLOATS is.', said)
        self.assertIn(f'A vector register holds {asms.RATIO} floats, which RATIO is.', said)
        self.assertIn(f'TABLE, {asms.ALLOWED} unless --allow names another', said)
        self.assertIn(f'A memory operand is one whose constraint holds {", ".join(asms.MEMORY[:-1])} or '
                      f"{asms.MEMORY[-1]}, or one of SH's memory constraints, an {asms.SH_MEMORY} and two letters "
                      'more.', said)


class TheTree(unittest.TestCase):
    def test_every_asm_statement_passes_under_the_trees_table(self):
        # as make lint runs the tool: a note fails nothing, and each of the table's rows answers a statement here
        home = os.getcwd()
        os.chdir(ROOT)
        try:
            files = sorted(str(path.relative_to(ROOT)) for root in LINTED for path in (ROOT / root).rglob('*.[ch]'))
            status, output = run(asms.main, '--all', *files)
        finally:
            os.chdir(home)
        self.assertEqual(status, 0, output)


if __name__ == '__main__':
    unittest.main()
