"""Read C: its tokens, directives and blocks, each side of its guards, the
files it includes, and its expressions and declarations. New tools read C
through this module. tools/split.py, inline.py, decls.py,
tags.py and windows.py read it by their own means. Where two read the same
thing, tests/test_csource.py holds them to one answer over each C file make
lint reads: compiled() here and split.py's, and bodies() here and
inline.py's. A #pragma inline_asm opens a body only in inline.py's form,
which this module takes from it.

parse() reads C as the preprocessor and the compiler's first pass do,
without expanding a macro or deciding a conditional: its tokens, each with
its kind and where it lies in the text as written; its directives; and its
blocks, each pair of braces at file scope, with its head and the function
whose body it holds, if any. A token a line splice parts is one token. A
comment is a token, and no token lies inside one. A name may hold a $, and
a raw string runs to its delimiter, as GCC reads GNU C. Every group of
every conditional is read from the braces open at its directive and the
head of the declaration open there. Where its groups disagree on the
braces open after them, the first group to change them decides, and else
the first to change that head decides it. An inline body, a function's
below a #pragma inline_asm, holds SHC's assembly, so no { inside it opens
a block, and it closes at its first }.

Two layers read what the compiler's parser reads, from a C's tokens
outside its directives: Tokens, a run of tokens with the scans of its
brackets, and Walk, which reads a file's declarations and each function's
blocks and statements, and leaves their types to its subclass. Typed is
the Walk whose types layout.py's Types reads.

A process reads a text once. parse() keeps each C it reads, and reads a
text that blank() or code() made, a View, as the C of the text it was made
from, less the tokens and lines they blanked or emptied, so a file is read
once in whatever form its readers ask for it. A plain string with a View's
spelling, as a View's split lines join again, reads as that View does, but
where Views made from two texts share a spelling that reads otherwise than
one of them, as a blanked comment that held a line end and ran a directive
on does: it then reads as it is spelled. A C reads its comments, literals
and directives at once, and its other tokens and its blocks when asked.

The rest reads C through parse(): a file's text with its comments blank,
and for one compiler, the lines of each guard's side it doesn't compile
blank too; its tokens, each with its line; its #define and #undef
directives; the text with each comment one blank; the matches of a scan
that start outside a string or character constant; and the files it
includes, transitively. In its text with its literals blank too, as
blanked() gives it: each guard's two sides, the lines make dc's GCC
compile takes, each function's braces, and each inline body. Only
included(), includes() and sites() follow an #include.
"""

import atexit
import math
import os
import re
from bisect import bisect_left, bisect_right
from collections import namedtuple
from functools import cached_property, lru_cache
from itertools import accumulate, compress, count
from operator import itemgetter
from pathlib import Path

import inline
from config import content, fail
from layout import BASIC, QUALIFIERS, STORAGE, LayoutError, derive

# the compilers code() reads a file for, each of which compiles one side of
# each guard
SHC, GCC = 'SHC', 'GCC'
# the lexemes of C a scan finds first, in text whose line splices are
# joined: a comment, a string or a character constant, each # or ##, which
# may open a directive, and R", which may open a raw string. Each opens with
# a character of its own, which gives its kind, so the pattern names no
# group and a scan skips to it
LEXEME = re.compile(r'''
    /\*.*?\*/ | //[^\n]*
  | "(?:\\.|[^"\\\n])*"
  | '(?:\\.|[^'\\\n])*'
  | \#\#?
  | R"
''', re.S | re.X)
# each lexeme's kind, by its first character
LEXEMES = {'/': 'comment', '"': 'string', "'": 'character', '#': 'punctuator', 'R': 'string'}
# a string's or a character constant's prefix, at the end of the text
# searched, where no letter, digit, _ or $ before it makes it a name's end.
# A character constant takes no u8, and a raw string's prefix ends in R
PREFIX = re.compile(r'(?<![\w$])(?:u8|[uUL])\Z')
RAW_PREFIX = re.compile(r'(?<![\w$])(?:u8|[uUL])?R\Z')
# a raw string from its ", as GCC reads one in GNU C: its delimiter, of up
# to 16 characters, and its text, which no escape changes, to the first )
# the delimiter and a " follow
RAW = re.compile(r'"([^()\\\s]{0,16})\(.*?\)\1"', re.S)
# an #include's header name in angle brackets, after its #, which holds no
# comment however it is spelled
HEADER = re.compile(r'[ \t]*include[ \t]*<[^>\n]*>')
# what lies between two lexemes, after the blanks before it, which a match
# takes so that a scan tries no blank alone: a pp-number, a name, as C89
# spells one and GCC with $ too, any other punctuator, longest first, and
# any other character but a blank. None can hold a lexeme's start, so the
# two read C as one scan would
WORD = re.compile(r'''\s*(?:
    (?P<number>\.?[0-9](?:[eEpP][+-]|[\w.])*)
  | (?P<name>[A-Za-z_$][A-Za-z0-9_$]*)
  | (?P<punctuator>\.\.\.|<<=|>>=|->|\+\+|--|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%&|^]=|[][(){}.&*+\-~!/%<>^|?:;=,])
  | (?P<other>\S)
)''', re.X)
# the punctuators tokens() gives whole, and how it gives each other one of
# more than one character: as one of those and the characters after it, or
# as its characters, so += is + and =
WHOLE = {'<<', '>>', '<=', '>=', '==', '!=', '&&', '||', '->'}
PARTS = {spelled: ([spelled[:2], *spelled[2:]] if spelled[:2] in WHOLE else list(spelled))
         for spelled in ('...', '<<=', '>>=', '++', '--', '+=', '-=', '*=', '/=', '%=', '&=', '|=', '^=', '##')}
# C89's keywords, and GNU C's spellings of an attribute and of asm, none of
# which names a function
KEYWORDS = {'auto', 'break', 'case', 'char', 'const', 'continue', 'default', 'do', 'double', 'else', 'enum', 'extern',
            'float', 'for', 'goto', 'if', 'int', 'long', 'register', 'return', 'short', 'signed', 'sizeof', 'static',
            'struct', 'switch', 'typedef', 'union', 'unsigned', 'void', 'volatile', 'while', '__attribute__',
            '__attribute', '__asm__', '__asm', 'asm'}
# the directives that open a conditional, and those that open its groups
# after its first
OPENING = ('if', 'ifdef', 'ifndef')
LATER = ('elifdef', 'elifndef', 'elif', 'else')
# the two switches a guard tests by #ifdef (PORTS.md#switches), each of
# which make dc's GCC compile defines: config/gcc.mk defines both
SWITCHES = ('NONMATCHING', 'DREAMCAST')
# the one whose guards part the non-matching side from the matching side.
# SHC's builds define DREAMCAST too, so its guards part neither
SIDES = ('NONMATCHING',)
# the macro a host's compiler defines where long has 64 bits. Neither SHC
# nor make dc's GCC defines it, so its #ifdef's first group holds what the
# host's tests alone compile (sdk/include/sg_xpt.h)
HOST_ONLY = ('__LP64__',)
SPLICE = re.compile(r'(\\\r?\n)')
# a header a file includes, or the text a variant compiles again
# (TOOLCHAIN.md#variants); and the directories an included file is found
# in, after its includer's for a quoted include. They are the directories
# config/compilers.mk's routes search, the game's route's first, and then
# the root, which make dc's GCC searches last
INCLUDED = re.compile(r'^[ \t]*#[ \t]*include[ \t]*[<"]([^>"]+\.[ch])[>"]', re.M)
INCLUDE_ROOTS = ('sdk/include', 'src', 'modules', 'sdk/modem', 'sdk/backup', '.')
# each text blank() and code() have made, oldest first, as (the text it was
# made from, the kinds of token blank in it, and the indexes of its lines
# emptied), or None where two made it that read it otherwise; and how many
# texts it holds
MADE, HELD = {}, 1 << 15
# a Token's text, its start and its line
TEXT, START, LINE = itemgetter(0), itemgetter(2), itemgetter(4)
# the brackets that open, and those that close, each of which closes any of
# the others; and each bracket, by whether it opens
OPENERS, CLOSERS = ('(', '[', '{'), (')', ']', '}')
BRACKETS = {**dict.fromkeys(OPENERS, True), **dict.fromkeys(CLOSERS, False)}
# what GNU C takes beside a declaration's specifiers and declarators: an
# attribute or an asm label, each with the parentheses after it, and a
# keyword ahead of the specifiers
ATTRIBUTES = {'__attribute__', '__attribute', '__asm__', '__asm', 'asm'}
GNU = {'__extension__', 'inline', '__inline', '__inline__'}
# the words that open a type name: C's, which layout.py gives but for
# struct, union, enum and _Bool, and GCC's other spellings of signed,
# const and volatile
TYPE_WORDS = {*BASIC, *QUALIFIERS, 'struct', 'union', 'enum', '_Bool', '__signed', '__signed__', '__const',
              '__volatile', '__volatile__'}
# the words that open a declaration in a block, beside a typedef's name,
# and those that open an asm, which at file scope declares nothing
DECLARES = TYPE_WORDS | STORAGE | GNU | {'__attribute__', '__attribute'}
ASM = ('__asm__', '__asm', 'asm')
# C11's static assertion, a declaration that declares nothing
STATIC_ASSERT = '_Static_assert'


class Token(namedtuple('Token', 'text kind start end line')):
    """A token of C: its text, without the splices that part it; its kind,
    one of LEXEME's and WORD's; where it starts and ends in the text as
    written; and the line it starts on, counting from 1."""


class Directive(namedtuple('Directive', 'name words start end line last')):
    """A preprocessing directive: the text of the token after its #, or ''
    for none; the tokens after that one, without comments; where its #
    starts, and where the line end that ends it lies, or the text's length;
    and the lines its # and that end are on, counting from 1."""


class Block(namedtuple('Block', 'name head opening closing')):
    """A pair of braces at file scope: the name of the function whose body
    it holds, or None for a type's members or an initializer; the tokens of
    its head, from the first after the declaration or definition above it,
    without directives; its opening brace; and its closing brace, or None
    where none closes it."""


class View(str):
    """A text blank() or code() made, which holds how: made, as MADE gives
    it."""


def parse(text):
    """text read as C, as the module docstring and C give it."""
    made = getattr(text, 'made', None) or MADE.get(text)
    return read(text) if made is None else derived(text, *made)


@lru_cache(maxsize=None)
def read(text):
    """The C of text, as no reader made it."""
    return C(text)


# a process's exit collects what it holds over and over, so each C it read goes first, at once
atexit.register(read.cache_clear)


@lru_cache(maxsize=8)
def derived(text, source, kinds, lines):
    """The C of text, which blank() or code() made from source, as Made reads it."""
    return Made(text, read(source), kinds, lines)


def note(text, source, kinds, lines=frozenset()):
    """text, which blank() or code() made from source by blanking each token of kinds and emptying lines, as a View
    of how, held in MADE too; or source, where text is the same."""
    if text == source:
        return source
    if made := getattr(source, 'made', None) or MADE.get(source):
        source, before, emptied = made
        kinds, lines = tuple(sorted({*before, *kinds})), lines | emptied
    view = View(text)
    view.made = source, kinds, lines
    held = MADE.get(text, view.made)
    if held is not None and held != view.made and (misread(*held[:2]) or misread(source, kinds)):
        held = None
    MADE[text] = held
    if len(MADE) > HELD:
        del MADE[next(iter(MADE))]
    return view


def misread(source, kinds):
    """Whether a text made from source by blanking each token of kinds reads otherwise as it is spelled: where a
    blanked comment ran a directive on past a line end, its spelling's directive ends there."""
    return bool(read(source).ran_on & set(kinds))


class C:
    """C text as parse() reads it: lexemes, its comments, literals, and #
    and ## punctuators; tokens, all its tokens, comments among them;
    directives, its directives; blocks, its Blocks; parsed, the Tokens of
    its tokens outside its directives, but comments; each in order.

    A directive opens with a # that is the first token of its line, and
    runs to the line's end. Only a line end outside a comment ends a line,
    so a comment that holds one runs a directive on past it, as GCC reads
    one.

    A function's definition is a { at file scope after a head that ends
    with a ), or in the old form with the declarations of the parameters
    that ) closes the names of, and that holds no = outside parentheses.
    Its name is the head's first name, but a keyword, that a ( follows. Any
    other { at file scope opens a type's members or an initializer. A block
    closes at the } that matches its {, and an inline body, the first block
    below a #pragma inline_asm where it is a function's, at the first }
    inside it."""

    def __init__(self, text):
        # Keep offsets in the original spelling, including the CR in a
        # CRLF splice. The common LF case needs no per-splice width table.
        if '\\\r\n' in text:
            pieces = SPLICE.split(text)
            self.removed = [0, *accumulate(map(len, pieces[1::2]))]
            pieces = pieces[::2]
        else:
            pieces = text.split('\\\n')
            self.removed = range(0, 2 * len(pieces), 2)
        self.text, self.joined = text, ''.join(pieces)
        # where each splice was in joined
        self.cuts = list(accumulate(map(len, pieces[:-1])))
        # each lexeme's start and end in joined, and the line of joined it starts on, counting from 1
        self.marks, self.lexemes = marks, lexemes = [], []
        joined, at, line, new, search, searched = self.joined, 0, 1, tuple.__new__, LEXEME.search, 0
        while match := search(joined, searched):
            spelled, (start, end) = match[0], match.span()
            kind = LEXEMES[spelled[0]]
            if spelled == 'R"':
                # a raw string, where the R is its prefix's or the prefix's end; else the " is what it is alone
                prefix = RAW_PREFIX.search(joined, max(0, start - 2), start + 1)
                end = prefix and self.raw(start + 1)
                if not end:
                    searched = start + 1
                    continue
                start = prefix.start()
                spelled = joined[start:end]
            # a prefix ends right before its literal
            elif kind in ('string', 'character') and joined[start - 1:start] in ('u', 'U', 'L', '8') and \
                    (prefix := PREFIX.search(joined, max(0, start - 3), start)):
                if kind == 'string' or prefix[0] != 'u8':
                    start, spelled = prefix.start(), joined[prefix.start():end]
            line += joined.count('\n', at, start)
            marks.append((start, end, line))
            lexemes.append(self.token(spelled, kind, start, end, line) if self.cuts else
                           new(Token, (spelled, kind, start, end, line)))
            line += spelled.count('\n')
            at = searched = end
            # the header name of an #include in angle brackets is no comment's, so the scan resumes past it
            if spelled == '#' and (header := HEADER.match(joined, end)) and self.first(len(marks) - 1):
                searched = header.end()
        # each directive, as its #, the tokens after it but comments, where the line end that ends it lies, or the
        # text's length, and that end's line; and as the indexes of its # and of the first lexeme past it, and where
        # in joined that line end lies
        self.opened, self.extents, stop = [], [], -1
        # the kinds of lexeme that run a directive on past a line end they hold
        self.ran_on = set()
        for index, token in enumerate(self.lexemes):
            if token.text == '#' and self.marks[index][0] >= stop and self.first(index):
                stop = self.direct(index)

    def raw(self, at):
        """Where in joined the raw string whose " is at at there ends, or None where none does. A raw string keeps the
        splices in its text, so its end is found in the text as written."""
        if not self.cuts:
            raw = RAW.match(self.joined, at)
            return raw and raw.end()
        removed, cuts = self.removed, self.cuts
        raw = RAW.match(self.text, at + removed[bisect_right(cuts, at)])
        if not raw:
            return None
        # where each splice starts in the text as written, of which those before the end lie in the raw string's text
        written = [cut + removed[index] for index, cut in enumerate(cuts)]
        return raw.end() - removed[bisect_left(written, raw.end())]

    def token(self, text, kind, start, end, line):
        """The Token of text, of kind, from start to end in joined, on its line line there."""
        if not self.cuts:
            return tuple.__new__(Token, (text, kind, start, end, line))
        spliced = bisect_right(self.cuts, start)
        return tuple.__new__(Token, (text, kind, start + self.removed[spliced],
                                     end + self.removed[bisect_left(self.cuts, end)],
                                     line + spliced))

    def first(self, index):
        """Whether only blanks and comments lie between the line end before the lexeme at index in joined and it."""
        start = self.marks[index][0]
        while True:
            index -= 1
            _, newline, tail = self.joined[self.marks[index][1] if index >= 0 else 0:start].rpartition('\n')
            if tail.strip():
                return False
            if newline or index < 0:
                return True
            if self.lexemes[index].kind != 'comment':
                return False
            start = self.marks[index][0]

    def direct(self, index):
        """Add the directive the # lexeme at index opens to opened, and return where in joined the line end that ends
        it lies."""
        marks, lexemes, (_, at, line) = self.marks, self.lexemes, self.marks[index]
        stop, words, later = self.end(at), [], index + 1
        # the lexemes before the line end, and a comment that holds it runs the directive on
        while later < len(marks) and marks[later][0] < stop:
            start, end, _ = marks[later]
            if at < start:
                words += self.words(at, start, line)
            if lexemes[later].kind != 'comment':
                words.append(lexemes[later])
            if end > stop:
                stop, line = self.end(end), line + self.joined.count('\n', at, end)
                self.ran_on.add(lexemes[later].kind)
            at, later = end, later + 1
        if at < stop:
            words += self.words(at, stop, line)
        spliced = bisect_right(self.cuts, stop) if self.cuts else 0
        self.opened.append((self.lexemes[index], tuple(words), stop + self.removed[spliced], line + spliced))
        self.extents.append((index, later, stop))
        return stop

    def end(self, at):
        """Where in joined the first line end at or after at lies, or joined's length."""
        found = self.joined.find('\n', at)
        return len(self.joined) if found < 0 else found

    def words(self, start, end, line):
        """The tokens WORD reads from start to end in joined, which lie on its line line."""
        if self.cuts:
            return [self.token(match[match.lastindex], match.lastgroup, match.start(match.lastindex), match.end(), line)
                    for match in scan(self.joined, start, end)]
        new = tuple.__new__
        return [new(Token, (match[match.lastindex], match.lastgroup, match.start(match.lastindex), match.end(), line))
                for match in scan(self.joined, start, end)]

    @cached_property
    def directives(self):
        return [directive(*each) for each in self.opened]

    @cached_property
    def tokens(self):
        return self.between(0, len(self.joined))

    @cached_property
    def blocks(self):
        return blocks(self.tokens, self.directives, self.text)

    @cached_property
    def parsed(self):
        return outside(self.tokens, self.directives, any(token.kind == 'comment' for token in self.lexemes))

    @cached_property
    def blank(self):
        """joined with each lexeme blank but for its line ends, so that WORD reads the rest, line for line."""
        found, at = [], 0
        for (start, end, _), token in zip(self.marks, self.lexemes):
            found += [self.joined[at:start], ' ' * (end - start) if '\n' not in token.text else
                      '\n'.join(' ' * len(line) for line in token.text.split('\n'))]
            at = end
        return ''.join([*found, self.joined[at:]])

    @cached_property
    def lines(self):
        """Where each line of joined starts in it, then its length plus one."""
        return list(accumulate(map((1).__add__, map(len, self.joined.split('\n'))), initial=0))

    @cached_property
    def firsts(self):
        """Where each lexeme starts in joined."""
        return [start for start, _, _ in self.marks]

    def between(self, start, end):
        """The tokens that start from start to end in joined, each a line's start or past joined's end, in order."""
        lines = self.lines
        if self.cuts:
            found = [self.token(match[match.lastindex], match.lastgroup, match.start(match.lastindex), match.end(),
                                bisect_right(lines, match.start(match.lastindex)))
                     for match in scan(self.blank, start, end)]
        else:
            # a match takes the blanks before its token, and so the line ends between the two
            new, line = tuple.__new__, bisect_right(lines, start)
            found = [new(Token, (match[match.lastindex], match.lastgroup, match.start(match.lastindex), match.end(),
                                 (line := line + match[0].count('\n'))))
                     for match in scan(self.blank, start, end)]
        lexemes = self.lexemes[bisect_left(self.firsts, start):bisect_left(self.firsts, end)]
        if lexemes:
            found += lexemes
            found.sort(key=START)
        return found

    def onward(self, line):
        """The tokens from the start of line in joined, counting from 0, a line of joined at a time, in order."""
        lines = self.lines
        for at in range(line, len(lines) - 1):
            yield from self.between(lines[at], lines[at + 1])

    def spelled(self, kinds, emptied, directives=True):
        """tokens() of the C, less each token of kinds, each on one of the lines emptied, by their indexes, and
        without directives, each of a directive."""
        blank, skipped = self.blank, set()
        if not directives and self.extents:
            found, at = [], 0
            for index, later, stop in self.extents:
                start = self.marks[index][0]
                # a directive's comment can hold a line end, which the lines past it count
                found += [blank[at:start], re.sub('[^\n]', ' ', blank[start:stop])]
                skipped.update(range(index, later))
                at = stop
            blank = ''.join([*found, blank[at:]])
        # a lexeme of kinds or a directive's is blank in blank, so the gap around it is one
        lines, cuts, found, at = self.lines, self.cuts, [], 0
        for index, ((start, end, _), token) in enumerate([*zip(self.marks, self.lexemes),
                                                          ((len(blank), None, None), None)]):
            if token is not None and (token.kind in kinds or index in skipped):
                continue
            if at < start and cuts:
                found += [(match[match.lastindex], bisect_right(lines, match.start(match.lastindex)) +
                           bisect_right(cuts, match.start(match.lastindex))) for match in scan(blank, at, start)]
            elif at < start:
                # a match takes the blanks before its token, and so the line ends between the two
                line = bisect_right(lines, at)
                found += [(match[match.lastindex], (line := line + match[0].count('\n')))
                          for match in scan(blank, at, start)]
            if token is not None:
                found.append((token.text, token.line))
            at = end
        if emptied:
            found = [each for each in found if each[1] - 1 not in emptied]
        # each punctuator PARTS splits, and the tokens around them
        split, at = [], 0
        for index in compress(count(), map(PARTS.__contains__, map(itemgetter(0), found))):
            spelled, line = found[index]
            split += [*found[at:index], *((word, line) for word in PARTS[spelled])]
            at = index + 1
        return split + found[at:] if split else found


def pairs(texts):
    """The index of the bracket that closes each of texts, the texts of a
    run of tokens, that opens, by its index, or None where none does. A
    bracket closes the one it pairs with, whatever their kinds: the last one
    still open before it."""
    found, opened = [None] * len(texts), []
    for at in compress(count(), map(BRACKETS.__contains__, texts)):
        if BRACKETS[texts[at]]:
            opened.append(at)
        elif opened:
            found[opened.pop()] = at
    return found


class Tokens(list):
    """A run of C's tokens, each with its text and kind, and the scans of
    its brackets that the readers share, which pair them once, as pairs()
    does."""

    @cached_property
    def closes(self):
        """The index of the bracket that closes each one that opens, by its index, or None where none does."""
        return pairs(list(map(TEXT, self)))

    def where(self, at):
        """Where the token at at lies, as a problem names it."""
        return f'line {self[at].line}'

    def closing(self, at):
        """The index of the bracket that closes the one at at: the first
        token from it at which as many brackets are open as before it, at
        itself for no bracket. A ValueError says where none does."""
        text, close = self[at].text, None
        if text in OPENERS:
            close = self.closes[at]
        elif text not in CLOSERS:
            return at
        else:
            depth = 0
            for index in range(at, len(self)):
                depth += (self[index].text in OPENERS) - (self[index].text in CLOSERS)
                if not depth:
                    return index
        if close is None:
            raise ValueError(f'{self.where(at)}: {text} with no bracket closing it')
        return close

    def past(self, at):
        """The index past the attributes and asm labels at at."""
        while at + 1 < len(self) and self[at].text in ATTRIBUTES and self[at + 1].text == '(':
            at = self.closing(at + 1) + 1
        return at

    def members(self, at):
        """Where the members of the struct, union or enum at at open, past
        its attributes and its tag, or None where it has none here."""
        index = at + 1
        while index < len(self) and self[index].kind == 'name':
            if self[index].text in ATTRIBUTES and self[index + 1].text == '(':
                index = self.closing(index + 1)
            index += 1
        return index if index < len(self) and self[index].text == '{' else None

    def ending(self, at):
        """The index past the initializer at at, braced or not: past the }
        that closes a {, else at the , } or ; after the expression, outside
        its brackets and the middle operand of each of its ?s. An IndexError
        says the tokens end first."""
        if self[at].text == '{':
            return self.closing(at) + 1
        closes, pending = self.closes, 0
        while True:
            text = self[at].text
            if text in (';', '}') or text == ',' and not pending:
                return at
            if text == '?':
                pending += 1
            elif text == ':' and pending:
                pending -= 1
            elif text in OPENERS:
                # to its closing bracket, or where none closes it, to the last token
                at = len(self) - 1 if closes[at] is None else closes[at]
            elif text in CLOSERS:
                # a bracket that closes none opened here, past which the expression runs until as many are open
                depth = -1
                at += 1
                while depth or self[at].text not in (',', ';', '}'):
                    depth += (self[at].text in OPENERS) - (self[at].text in CLOSERS)
                    at += 1
                return at
            at += 1

    def listed(self, start, end):
        """Yield the first index of each expression from start to end, a
        braced list's, and the index past it: past its braces, its commas
        and each designator up to its =. A ValueError says where a token
        that ends no element, as a ; does, stands in the list."""
        at = start
        while at < end:
            if self[at].text in ('{', '}', ','):
                at += 1
            elif self[at].text in ('.', '['):
                while self[at].text != '=':
                    at = self.closing(at) + 1 if self[at].text == '[' else at + 1
                at += 1
            else:
                stop = min(self.ending(at), end)
                if stop <= at:
                    raise ValueError(f'{self.where(at)}: {self[at].text} in a braced list')
                yield at, stop
                at = stop


class Made:
    """The C of text, which blank() or code() made from source, a C: source's
    tokens, less each of kinds and each on one of lines, by their indexes,
    and its directives, less each on one of lines and each word of kinds.
    The positions of those after an emptied line move back by its length.
    The rest of a C it reads from text."""

    def __init__(self, text, source, kinds, lines):
        self.text, self.source, self.kinds, self.emptied = text, source, kinds, lines
        # how far each line of text starts before the line of source it was made from
        self.moved = lines and list(accumulate((len(line) if at in lines else 0
                                                for at, line in enumerate(source.text.split('\n'))), initial=0))

    def kept(self, tokens):
        """tokens less each of kinds and each on one of the lines emptied, moved to their places in text."""
        kinds, emptied, moved, new = self.kinds, self.emptied, self.moved, tuple.__new__
        if not emptied:
            return [token for token in tokens if token.kind not in kinds]
        return [new(Token, (text, kind, start - moved[line - 1], end - moved[line - 1], line))
                for text, kind, start, end, line in tokens if kind not in kinds and line - 1 not in emptied]

    @cached_property
    def lexemes(self):
        return self.kept(self.source.lexemes)

    @cached_property
    def tokens(self):
        return self.kept(self.source.tokens)

    @cached_property
    def directives(self):
        # a directive's words hold no comment, so one moves or leaves a word out only past an emptied line or for a
        # literal
        literals = {'string', 'character'} & set(self.kinds)
        if not self.emptied and not literals:
            return self.source.directives
        return [each if not (self.moved and self.moved[opening.line - 1]) and not
                (literals and any(word.kind in literals for word in words)) else
                directive(self.kept([opening])[0], tuple(self.kept(words)),
                          end - (self.moved[opening.line - 1] if self.moved else 0), last)
                for (opening, words, end, last), each in zip(self.source.opened, self.source.directives)
                if opening.line - 1 not in self.emptied]

    @cached_property
    def blocks(self):
        return blocks(self.tokens, self.directives, self.text)

    @cached_property
    def parsed(self):
        return outside(self.tokens, self.directives, any(token.kind == 'comment' for token in self.lexemes))

    def spelled(self, kinds, emptied, directives=True):
        return self.source.spelled({*self.kinds, *kinds}, self.emptied | emptied, directives)

    def __getattr__(self, name):
        return getattr(read(self.text), name)


def directive(opening, words, end, last):
    """The Directive whose # is the token opening, whose tokens after it are words, which ends at end, on line last."""
    return Directive(words[0].text if words else '', words[1:], opening.start, end, opening.line, last)


def outside(tokens, directives, comments):
    """The Tokens of a C's tokens that lie in none of its directives, in order, but comments where comments says
    it holds any."""
    found, at = Tokens(), 0
    for directive in directives:
        start = following(tokens, directive.start, at)
        found += tokens[at:start]
        at = following(tokens, directive.end, start)
    found += tokens[at:]
    return Tokens(token for token in found if token.kind != 'comment') if comments else found


def following(tokens, value, at, key=START):
    """The index of the first of tokens from at, which key orders, whose key is value or past it: by default, the
    first that starts at value or past it."""
    high = len(tokens)
    while at < high:
        middle = (at + high) // 2
        if key(tokens[middle]) < value:
            at = middle + 1
        else:
            high = middle
    return at


def blocks(tokens, directives, text):
    """The Blocks of a C's tokens and directives, as C gives them. text is the C's text, in which site() reads each
    #pragma."""
    # the tokens outside directives but comments, with each directive in its place among them
    items, index = [], 0
    for token in tokens:
        while index < len(directives) and directives[index].end <= token.start:
            items.append(directives[index])
            index += 1
        if token.kind != 'comment' and not (index < len(directives) and directives[index].start <= token.start):
            items.append(token)
    found = []
    # each brace open at the item, innermost last: the index in found of the block it opens, or None
    stack = []
    # each conditional open at the item, innermost last: the state at its directive; the state left by its first
    # group to leave another stack, or None; and by its first to leave another head, or None. A state is (stack, run,
    # start, above), and each group opens with the state at the directive
    groups = []
    # file scope's tokens since its last }, and the index in it after its last ;
    run, start = [], 0
    # whether a #pragma inline_asm is above the next block, and the index in found of the inline body open at the item
    above, body = False, None
    for item in items + directives[index:]:
        if isinstance(item, Directive):
            if item.name in OPENING:
                groups.append([(list(stack), list(run), start, above), None, None])
            elif item.name in (*LATER, 'endif') and groups:
                opened, braced, headed = groups[-1]
                if braced is None and stack != opened[0]:
                    groups[-1][1] = stack, run, start, above
                if headed is None and (run, start, above) != opened[1:]:
                    groups[-1][2] = stack, run, start, above
                if item.name != 'endif':
                    stack, run, start, above = list(opened[0]), list(opened[1]), *opened[2:]
                else:
                    stack, run, start, above = groups[-1][1] or groups[-1][2] or (stack, run, start, above)
                    groups.pop()
            elif item.name == 'pragma':
                above = above or site(item, text) is not None
        elif body is not None:
            if item.text == '}':
                found[body] = found[body]._replace(closing=item)
                body = None
        elif stack:
            if item.text == '{':
                stack.append(None)
            elif item.text == '}':
                opened = stack.pop()
                if opened is not None:
                    found[opened] = found[opened]._replace(closing=item)
                if not stack:
                    run, start = [], 0
        elif item.text == '{':
            head = definition(run, start) or (start, None)
            found.append(Block(head[1], run[head[0]:], item, None))
            if above and head[1] is not None:
                body = len(found) - 1
            else:
                stack.append(len(found) - 1)
            run, start, above = [], 0, False
        elif item.text == '}':
            run, start = [], 0
        else:
            run.append(item)
            start = len(run) if item.text == ';' else start
    return found


def definition(run, start):
    """Where the head of the function a { at file scope opens starts in run, file scope's tokens since its last }
    before the {, and the function's name; or None where the { opens no function. start is the index in run after its
    last ;. A head in prototype form is run[start:]. One in the old form runs back through its parameters'
    declarations, each ending in a ;, to the ) closing its parameters' names, which a name follows."""
    if (name := named(run[start:])) is not None:
        return start, name
    depth = 0
    for at in range(len(run) - 1, -1, -1) if start == len(run) else ():
        if run[at].text == ')' and depth == 0 and at + 1 < len(run) and run[at + 1].kind == 'name':
            opened = next((i + 1 for i in range(at, -1, -1) if run[i].text == ';'), 0)
            name = named(run[opened:at + 1])
            return None if name is None else (opened, name)
        depth += (run[at].text == ')') - (run[at].text == '(')
    return None


def named(head):
    """The name of the function whose declarator head ends, as parse() reads it, or None where head is no function's
    declarator: where it holds an = outside its parentheses, or doesn't end with a ). No name inside an attribute's or
    an asm label's parentheses is the function's."""
    depth = 0
    for token in head:
        depth += (token.text == '(') - (token.text == ')')
        if depth == 0 and token.text == '=':
            return None
    if not head or head[-1].text != ')':
        return None
    # the head less the parentheses after each attribute and asm label, and their contents
    kept, skipped = [], 0
    for before, token in zip([None, *head], head):
        if skipped:
            skipped += (token.text == '(') - (token.text == ')')
        elif token.text == '(' and before is not None and before.text in ATTRIBUTES:
            skipped = 1
        else:
            kept.append(token)
    return next((token.text for token, after in zip(kept, kept[1:])
                 if token.kind == 'name' and token.text not in KEYWORDS and after.text == '('), None)


def site(directive, text):
    """The function a #pragma inline_asm names, where directive, one of text's, is spelled as tools/inline.py's FORM
    from the start of its line to its end: #pragma inline_asm(<function>) or #pragma inline_asm(<function>(size=<n>)).
    Else None."""
    if directive.name != 'pragma':
        return None
    named = inline.FORM.fullmatch(text, text.rfind('\n', 0, directive.start) + 1, directive.end)
    return named and named[1]


def blank(text, kinds):
    """text with each comment, string or character constant whose kind is in kinds blank: each character of it but a
    line end or the backslash of a line splice a space."""
    found, at = [], 0
    for token in parse(text).lexemes:
        if token.kind in kinds:
            found += [text[at:token.start], blanked_spelling(text[token.start:token.end])]
            at = token.end
    return note(''.join([*found, text[at:]]), text, tuple(kinds))


def blanked_spelling(spelled):
    """spelled with each character but a line end or the backslash of a line splice a space."""
    if '\n' not in spelled:
        return ' ' * len(spelled)
    lines = spelled.split('\n')
    for at, line in enumerate(lines[:-1]):
        kept = next((end for end in ('\\\r', '\\', '\r') if line.endswith(end)), '')
        lines[at] = ' ' * (len(line) - len(kept)) + kept
    lines[-1] = ' ' * len(lines[-1])
    return '\n'.join(lines)


def scan(text, start, end):
    """WORD's matches from start to end in text, which stop at the last character there that isn't blank, where no
    blank WORD's search passes over runs it to the end."""
    return WORD.finditer(text, start, start + len(text[start:end].rstrip()))


def code(path, compiler=None):
    """The C text of the file at path, with each comment blank but for its
    line ends and line splices. Each token keeps its line and column, and
    each string and character constant stays as written.

    A guard here is an #ifdef NONMATCHING, whose first group is on the
    non-matching side and whose later groups are on the matching side. SHC
    compiles the matching side, and GCC, under make dc, the non-matching
    side. Without a compiler, both sides stay. For compiler SHC, each line
    on a non-matching side is empty, and for GCC each line on a matching
    side. For either, each line of an #ifdef __LP64__'s first group is empty
    too. Every conditional directive keeps its lines. No other conditional
    is resolved: its groups stay unless they lie on an emptied side. A
    compiler other than SHC, GCC or None raises KeyError."""
    text = content(path).decode(errors='replace')
    kept = blank(text, ('comment',))
    if compiler is None:
        return kept
    lines = kept.split('\n')
    emptied = {SHC: nonmatching_side, GCC: matching_side}[compiler](lines) | host_side(lines)
    for i in emptied:
        lines[i] = ''
    return note('\n'.join(lines), text, ('comment',), frozenset(emptied))


def blanked(text):
    """C text with each comment and literal blank, each of its characters
    but a line end or the backslash of a line splice a space, so that each
    line holds its code alone, where it stood, and a macro's lines still
    join."""
    return blank(text, ('comment', 'string', 'character'))


def uncommented(text, lines=True):
    """C text with each comment one blank, its strings and characters kept.
    With lines, the blank keeps the comment's line ends, so each line keeps
    its number. Without, a directive runs on past a comment, as C reads
    it."""
    found, at = [], 0
    for token in parse(text).lexemes:
        if token.kind == 'comment':
            found += [text[at:token.start], ' ' + '\n' * text.count('\n', token.start, token.end) if lines else ' ']
            at = token.end
    return ''.join([*found, text[at:]])


def tokens(text, directives=True):
    """Each C token of text, but for a comment, as (token, line), in order;
    without directives, but for each token of a directive too. A
    punctuator WHOLE doesn't hold is read as PARTS gives it, so += is + and
    =. line is the line of the token's first character, counting from 1."""
    return parse(text).spelled(('comment',), frozenset(), directives)


def macro_directives(text):
    """Each #define and #undef in text in order, as (line, name, macro).
    line is the directive's first line, counting from 1. macro is None for
    an #undef, and (parameters, body) for a #define. parameters is None for
    an object-like macro. For a function-like macro it is a tuple of the
    parameters' names, with __VA_ARGS__ for an unnamed ellipsis. body is a
    list of the body's tokens, as tokens() reads them."""
    found = []
    for directive in parse(text).directives:
        if directive.name not in ('define', 'undef') or not directive.words or directive.words[0].kind != 'name':
            continue
        name, rest = directive.words[0], directive.words[1:]
        if directive.name == 'undef':
            found.append((directive.line, name.text, None))
            continue
        parameters = None
        closing = next((at for at, word in enumerate(rest) if word.text == ')'), None)
        # a ( right after the name, but for a splice between them, opens the parameters
        if rest and rest[0].text == '(' and not SPLICE.sub('', text[name.end:rest[0].start]) and closing is not None:
            listed = [[]]
            for word in rest[1:closing]:
                if word.text == ',':
                    listed.append([])
                else:
                    listed[-1].append(word)
            parameters = tuple(each[0].text if each[0].kind == 'name' else '__VA_ARGS__' for each in listed if each)
            rest = rest[closing + 1:]
        found.append((directive.line, name.text, (parameters, [word for token in rest
                                                               for word in PARTS.get(token.text, (token.text,))])))
    return found


def matches(pattern, text):
    """Each match of pattern, a scan from a line's start, in text, C as
    uncommented() gives it, but for one that starts inside a string or
    character constant: a line can, where a splice carries a string onto
    it."""
    literals = [(token.start, token.end) for token in parse(text).lexemes if token.kind in ('string', 'character')]
    starts = [start for start, _ in literals]
    for match in pattern.finditer(text):
        index = bisect_right(starts, match.start()) - 1
        if index < 0 or literals[index][1] <= match.start():
            yield match


def included(path, texts, include=INCLUDED):
    """Add to texts the text of the file at path and of each file it
    includes, transitively, where include matches a literal directive in
    the form '#include "name"' or '#include <name>'. The default, INCLUDED,
    takes C headers and included C sources.

    A quoted include is found in its includer's directory and then, as an
    angle include is, in the first of INCLUDE_ROOTS that holds it, as the
    compiler finds it with those for its -I directories. One found in none
    is left out, as is an #include of a macro, which include doesn't match.
    Conditionals aren't evaluated, so every #include counts.

    texts holds each file once, by its key(), so that two spellings of a
    path read one file. A file already in texts isn't read again."""
    held = key(path)
    if held in texts:
        return
    texts[held] = content(path).decode(errors='replace')
    for found in includes(path, texts[held], include):
        included(found, texts, include)


def key(path):
    """The path of the file at path from the working directory, with links and .. resolved."""
    return Path(os.path.relpath(path.resolve()))


def header_names(text):
    """Each literal #include in text as (directive, quoted, name). Keep the
    header's own spelling after line splicing. Ignore macro operands."""
    for directive in parse(text).directives:
        words = directive.words
        if directive.name != 'include' or not words:
            continue
        first = words[0]
        if first.kind == 'string' and first.text.startswith('"'):
            yield directive, True, first.text[1:-1]
        elif first.text == '<':
            end = next((word.start for word in words[1:] if word.text == '>'), None)
            if end is not None:
                yield directive, False, SPLICE.sub('', text[first.end:end])


def includes(path, text, include=INCLUDED):
    """The included files matching include, in directive order. Use the
    quoted or angle search even when comments or splices precede the name."""
    for _, found in sites(path, text, include):
        yield found


def sites(path, text, include=INCLUDED):
    """Each #include of text, the file's at path, that matches include and
    finds a file, as includes() finds it: as (its Directive, the file's
    path), in directive order."""
    for directive, quoted, name in header_names(text):
        literal = f'"{name}"' if quoted else f'<{name}>'
        if not include.match('#include ' + literal):
            continue
        searched = ([path.parent] if quoted else []) + [Path(root) for root in INCLUDE_ROOTS]
        for directory in searched:
            if (directory / name).is_file():
                yield directive, directory / name
                break


def assembly_blocks(text, directives=False):
    """The instruction-bearing #pragma asm blocks on the retail side, each
    as its lines, spelled as written but for their trailing blanks, so a
    listing can distinguish them from SHC's code.
    With directives, also take blocks that only align or reserve space, so
    written() can separate them from a preceding inline function."""
    if '#pragma' not in text or not inline.BLOCK.search(text):
        return []
    lines = text.splitlines()
    masked = blanked(text)
    skipped = nonmatching_side(masked.splitlines())
    found = []
    for match in inline.BLOCK.finditer(masked):
        first = masked.count('\n', 0, match.start(1))
        last = masked.count('\n', 0, match.end(1))
        body = tuple(line.rstrip() for line in lines[first:last])
        if first not in skipped and body and (directives or inline.instructions(body)):
            found.append(body)
    return found


def spans(lines):
    """Each function of blanked() C's lines, as parse() finds it: its name, and the indexes of the lines of its
    braces, len(lines) for its closing brace where none closes it."""
    for block in parse('\n'.join(lines)).blocks:
        if block.name is not None:
            yield block.name, block.opening.line - 1, closed(block, lines)


def closed(block, lines):
    """The index of the line of block's closing brace among lines, or len(lines) where none closes it."""
    return len(lines) if block.closing is None else block.closing.line - 1


def inline_sites(lines):
    """Each #pragma inline_asm in blanked() C's lines in the form site() reads, as {the index of its line: the
    function it names}."""
    text = '\n'.join(lines)
    return {each.line - 1: name for each in parse(text).directives if (name := site(each, text))}


def bodies(path, lines, problems=None):
    """Each inline body in blanked() C's lines, as (the index of its #pragma inline_asm, the function the #pragma
    names, whether the head below it is static, the index of its {, the index of its } or len(lines) where none
    closes it). Its braces are the first Block's below the #pragma, which must be the function's the #pragma names,
    as spans() names it. A #pragma inline_asm whose first block below is no function's, or another function's, opens
    no body, and is a problem naming path and its line. Each such problem goes on problems, or where problems is
    None, the run fails, naming each."""
    found, missing, sites = [], [], inline_sites(lines)
    blocks = parse('\n'.join(lines)).blocks if sites else []
    for at, name in sites.items():
        block = next((each for each in blocks if each.opening.line - 1 > at), None)
        if block is None or block.name is None:
            missing.append(f'{path}:{at + 1}: #pragma inline_asm({name}), with no function after it')
            continue
        if block.name != name:
            missing.append(f'{path}:{at + 1}: #pragma inline_asm({name}), with another function, {block.name}, '
                           'below it')
            continue
        found.append((at, name, any(token.text == 'static' for token in block.head), block.opening.line - 1,
                      closed(block, lines)))
    if problems is not None:
        problems += missing
    elif missing:
        fail(*missing)
    return found


def conditionals(lines):
    """Each of blanked() C's lines that a conditional directive is on, by its index: on the directive's first line,
    its name and the name it tests, or ''; on each later one, None."""
    found = {}
    for each in parse('\n'.join(lines)).directives:
        if each.name in (*OPENING, *LATER, 'endif'):
            found.update(dict.fromkeys(range(each.line, each.last)))
            found[each.line - 1] = each.name, each.words[0].text if each.words and each.words[0].kind == 'name' else ''
    return found


def side(lines, switches, first):
    """The indexes of blanked() C's lines in the first group of each #ifdef of one of switches, or with first False in
    each of its later groups, its #elifs and its #else, however deep."""
    found, read = set(), conditionals(lines)
    # the conditionals open past the last directive's line, innermost last. Each is (whether it is an #ifdef of one of
    # switches, and whether the group past that line is on the side); and the index of the line past it
    opened, at = [], 0
    for i in [*sorted(read), len(lines)]:
        if any(inside for _, inside in opened):
            found.update(range(at, i))
        name, tested = read.get(i) or (None, None)
        at = i + 1
        if name in OPENING:
            switched = name == 'ifdef' and tested in switches
            opened.append((switched, switched and first))
        elif name in LATER and opened:
            switched = opened[-1][0]
            opened[-1] = switched, switched and not first
        elif name == 'endif' and opened:
            opened.pop()
    return found


def nonmatching_side(lines):
    """The indexes of blanked() C's lines on the non-matching side of a guard, which GCC compiles and SHC skips: those
    in an #ifdef NONMATCHING's first group, however deep."""
    return side(lines, SIDES, True)


def matching_side(lines):
    """The indexes of blanked() C's lines on the matching side of a guard, which SHC compiles and GCC skips: those in
    an #ifdef NONMATCHING's later groups, its #elifs and its #else, however deep."""
    return side(lines, SIDES, False)


def host_side(lines):
    """The indexes of blanked() C's lines that a host whose long has 64 bits alone compiles, and SHC and make dc's GCC
    skip: those in an #ifdef __LP64__'s first group, however deep."""
    return side(lines, HOST_ONLY, True)


def compiled(lines):
    """Whether make dc's GCC compile takes each of blanked() C's lines, in order: True, False, or None where a
    conditional it can't read decides. It reads an #ifdef of one of SWITCHES as taken, and its later groups, its #elifs
    and its #else, as not. It reads no other conditional, nor any group of one."""
    found, read = [], conditionals(lines)
    # for each conditional open at the last directive's line, innermost last: whether the compile takes its group
    # there, None where the tool can't tell; and whether it takes the line
    opened, taken = [], True
    for i in sorted(read):
        found += [taken] * (i - len(found))
        name, tested = read[i] or (None, None)
        if name in OPENING:
            opened.append(True if name == 'ifdef' and tested in SWITCHES else None)
        elif name in LATER and opened:
            # a group after one the compile takes is one it skips
            opened[-1] = None if opened[-1] is None else False
        elif name == 'endif' and opened:
            opened.pop()
        taken = False if False in opened else None if None in opened else True
        found.append(taken)
    return found + [taken] * (len(lines) - len(found))


class Unread(Exception):
    """A declaration a Walk reads no further, and why."""


class Walk:
    """The declarations of tokens, a Tokens of a file's C, in one walk that
    reads each function's blocks and statements too:

    - unread: each span where a declaration the walk can't read can hide a
      name declared outside it, and why;
    - skipped: each declaration at file scope the walk can't read, as the
      index of its first token and why;
    - bodies and declarators: the spans of each function's body and of each
      declarator, which no statement holds;
    - static_objects: each file-scope or block-scope extern or static object,
      as its name and the index where the declaration binds it;
    - expressions: the first index and the one past the last of each full
      expression of a function's statements: an expression statement's, a
      return's and each of the heads of an if, a for, a while and a switch,
      an automatic object's initializer, or each in its braces, and an asm
      statement's operands.

    A name's scope opens past its declarator, an enumerator's past it and its
    value, so that in enum { A = A + 1 } the value names an outer A; and it
    closes where the block, the function's body or the file that holds the
    declaration does: a struct's or a union's braces open none, and a for's
    declaration's closes past the statement the for controls. A name binds
    once what follows its declarator shows the walk read it. The walk reads
    an enum's members in a declaration's specifiers alone: one in a cast, a
    sizeof or a parameter's type binds no enumerator.

    A subclass reads the types. specifiers(at) gives the type the
    specifiers at at name and the index past them, and declarator(at, base)
    the name a declarator of base declares, or None, its type, whether that
    is a function's, and the index past it; each raises Unread where it
    can't read them. The walk passes over GNU's attributes ahead of a
    declaration's specifiers, between them and each declarator, and after
    each declarator, and in a parameter's declaration after its declarator
    alone, and over a static assertion, which declares nothing.
    typedef_at(name, at) says whether name names a typedef at at.
    The walk hands it each name it binds, in scope from start to
    end: declared(name, kind, type, span, start, end) a declarator's of
    span, of kind 'object', an object or a function, or 'typedef', and
    enumerated(name, start, end) an enumerator; and static(start, end,
    type, why) each initializer of an object of static storage, at file
    scope or in a block whose declaration says static, of type, or None
    where the walk can't read the declaration, and then why."""

    def __init__(self, tokens):
        self.tokens, self.unread, self.skipped, self.bodies, self.declarators = tokens, [], [], [], []
        self.expressions = []
        self.static_objects = set()
        at = 0
        while at < len(tokens):
            if tokens[at].text in (';', STATIC_ASSERT, *ASM):
                at = self.semicolon(at, len(tokens)) + 1
            else:
                at = self.declaration(at, len(tokens), True)
        self.bodies.sort()
        self.declarators.sort()

    def code(self, at):
        """Whether the token at at lies in a function's body outside its
        declarators: in its statements or an initializer, a static's
        too."""
        return inside(self.bodies, at) and not inside(self.declarators, at)

    def declares(self, at):
        """Whether a declaration opens at at, where a statement opens in a
        block: at a word that opens one, or a name of a typedef there, and no
        label."""
        text, label = self.tokens[at].text, [token.text for token in self.tokens[at + 1:at + 2]] == [':']
        return text in DECLARES or not label and self.typedef_at(text, at)

    def block(self, start, end):
        """Read the declarations and the statements from start to end, a
        block, each declaration in scope to end."""
        at = start
        while at < end:
            at = self.statement(at, end)

    def statement(self, at, end):
        """Read the declaration or the statement at at, in a block that ends
        at end, and return the index past it: past a label, an else or a do,
        or the head of an if, a for, a while or a switch, where the statement
        that follows is the block's next."""
        tokens, text = self.tokens, self.tokens[at].text
        if self.declares(at):
            return self.declaration(at, end, False)
        if text == '{':
            close = tokens.closing(at)
            self.block(at + 1, close)
            return close + 1
        if text in ('if', 'for', 'while', 'switch'):
            part, close = at + 2, tokens.closing(at + 1)
            if text == 'for' and self.declares(part):
                part = self.declaration(part, self.past_statement(close + 1, end), False)
            while part < close:
                stop = self.semicolon(part, close)
                self.expression(part, stop)
                part = stop + 1
            return close + 1
        if text in ('else', 'do'):
            return at + 1
        if text == STATIC_ASSERT:
            return self.semicolon(at, end) + 1
        if text == 'case':
            # past its :, each ? before which takes one of its own
            pending = 0
            while tokens[at].text != ':' or pending:
                pending += (tokens[at].text == '?') - (tokens[at].text == ':')
                at += 1
            return at + 1
        if text == 'default' or tokens[at].kind == 'name' and tokens[at + 1].text == ':':
            return at + 2
        if text in ASM:
            # past volatile, goto and inline; then each operand, its
            # constraint and its expression in parentheses
            opening = at + 1
            while tokens[opening].text != '(':
                opening += 1
            close = tokens.closing(opening)
            for index in range(opening + 1, close):
                if tokens[index].kind == 'string' and tokens[index + 1].text == '(':
                    self.expression(index + 2, tokens.closing(index + 1))
            return close + 1
        stop = self.semicolon(at, end)
        if text not in ('goto', 'break', 'continue'):
            self.expression(at + (text == 'return'), stop)
        return stop + 1

    def past_statement(self, at, end):
        """The index past the statement at at, in a block that ends at end:
        past its braces, past the statement an if, a for, a while, a switch
        or a label controls, and an if's else, or past its ;."""
        tokens, text = self.tokens, self.tokens[at].text
        if text == '{':
            return tokens.closing(at) + 1
        if text in ('if', 'for', 'while', 'switch'):
            after = self.past_statement(tokens.closing(at + 1) + 1, end)
            if text == 'if' and after < end and tokens[after].text == 'else':
                return self.past_statement(after + 1, end)
            return after
        if text == 'do':
            return self.semicolon(self.past_statement(at + 1, end), end) + 1
        if text in ('case', 'default') or tokens[at].kind == 'name' and tokens[at + 1].text == ':':
            return self.past_statement(self.statement(at, end), end)
        return self.semicolon(at, end) + 1

    def semicolon(self, at, end):
        """The index of the ; that ends the statement at at, outside its
        brackets, or end where none does before it."""
        depth, tokens = 0, self.tokens
        while at < end and (depth or tokens[at].text != ';'):
            depth += (tokens[at].text in OPENERS) - (tokens[at].text in CLOSERS)
            at += 1
        return at

    def expression(self, start, end):
        """Take the tokens from start to end as a full expression of a
        function's code, and read the block of each statement expression in
        it."""
        if start < end:
            self.expressions.append((start, end))
        at, tokens = start, self.tokens
        while at < end:
            if tokens[at].text == '(' and tokens[at + 1].text == '{':
                close = tokens.closing(at + 1)
                self.block(at + 2, close)
                at = close
            at += 1

    def initializer(self, start, end, static, type, why):
        """Take the tokens from start to end, an initializer of an object of
        type, to static() where static is true, or else its expressions as
        expressions."""
        if static:
            self.static(start, end, type, why)
        elif self.tokens[start].text == '{':
            for at, stop in self.tokens.listed(start, end):
                self.expression(at, stop)
        else:
            self.expression(start, end)

    def declaration(self, at, end, outer):
        """Read the declaration at at, in scope to end, at file scope where
        outer is true, and return the index past it: past its semicolon, or
        past the body of the function it defines."""
        tokens, start = self.tokens, at
        # past GNU's keywords and attributes, and the storage classes among
        # them, ahead of the type
        while tokens[at].text in GNU or tokens[at].text in STORAGE or tokens.past(at) > at:
            at = tokens.past(at) if tokens[at].text in ATTRIBUTES else at + 1
        if tokens[at].text == ';':
            # an attribute of a statement, as fallthrough is
            return at + 1
        # whether the declaration's objects are of static storage, and where
        # the rest the walk can't read starts
        static, resume = outer or any(token.text == 'static' for token in tokens[start:at]), start
        try:
            base, at = self.specifiers(at)
            kind = 'typedef' if any(token.text == 'typedef' for token in tokens[start:at]) else 'object'
            static = static or any(token.text == 'static' for token in tokens[start:at])
            static_storage = static or any(token.text == 'extern' for token in tokens[start:at])
            self.enumerators(start, at, end)
            while True:
                # past an attribute between the specifiers and the
                # declarator, which the declarator's span holds
                first, at = at, tokens.past(at)
                name, type, function, at = self.declarator(at, base)
                span = first, at
                at = tokens.past(at)
                self.declarators.append((first, at))
                # a name binds once what follows its declarator shows the walk
                # read it: an initializer, the next declarator, the end of the
                # declaration, or a function's body
                defines = outer and kind == 'object' and name is not None and function and \
                    (tokens[at].text == '{' or self.declares(at))
                if not defines and tokens[at].text not in ('=', ',', ';'):
                    raise Unread(f'{tokens[at].text} after a declarator')
                if name is not None:
                    self.declared(name, kind, type, span, at, end)
                    if static_storage and kind == 'object' and not function:
                        self.static_objects.add((name, at))
                if defines:
                    return self.function(name, first, at)
                if tokens[at].text == '=':
                    stop = tokens.ending(at + 1)
                    self.initializer(at + 1, stop, static, type, None)
                    at = resume = stop
                if tokens[at].text == ';':
                    return at + 1
                if tokens[at].text != ',':
                    raise Unread(f'{tokens[at].text} after an initializer')
                at += 1
        except (Unread, IndexError) as error:
            why = str(error)
        # a declaration at file scope declares each of its names once more,
        # with a type the same as each other declaration's; one in a block can
        # hide one outside it. Each initializer in the rest of it takes no type
        if outer:
            self.skipped.append((start, why))
        else:
            self.unread.append((start, end, why))
        at, depth = resume, 0
        while at < len(tokens):
            text = tokens[at].text
            if text in ('struct', 'union', 'enum') and tokens.members(at) is not None:
                at = tokens.closing(tokens.members(at))
            elif text == '=' and not depth:
                stop = tokens.ending(at + 1)
                self.initializer(at + 1, stop, static, None, why)
                at = stop - 1
            elif text in ('(', '['):
                depth += 1
            elif text in (')', ']'):
                depth -= 1
            elif not depth and text == ';':
                return at + 1
            elif not depth and text == '{':
                close = tokens.closing(at)
                if outer:
                    self.unread.append((at, close, why))
                    self.bodies.append((at, close))
                self.block(at + 1, close)
                return close + 1
            at += 1
        return at

    def enumerators(self, start, stop, end):
        """Bind each enumerator of each enum whose members the tokens from
        start to stop, a declaration's specifiers, hold, in scope from past
        it and its value to end."""
        tokens = self.tokens
        for at in range(start, stop):
            opening = tokens.members(at) if tokens[at].text == 'enum' else None
            if opening is None:
                continue
            index, close = opening + 1, tokens.closing(opening)
            while index < close:
                after = tokens.ending(index)
                self.enumerated(tokens[index].text, after, end)
                index = after + 1

    def function(self, name, first, at):
        """Read the definition of the function name, whose declarator opens at
        first, from at, past the declarator: its parameters and any
        declarations of them before its body, each in scope to the body's
        end, and its body. Return the index past the body."""
        tokens, body = self.tokens, at
        while tokens[body].text != '{':
            body += 1
        close = tokens.closing(body)
        named = next(index for index in range(first, at) if tokens[index].text == name)
        opening = next(index for index in range(named + 1, at) if tokens[index].text == '(')
        index, stop = opening + 1, tokens.closing(opening)
        while index < stop and tokens[index].text != '...':
            try:
                base, index = self.specifiers(index)
                first = index
                parameter, type, _, index = self.declarator(index, base)
                if parameter is not None:
                    self.declared(parameter, 'object', type, (first, index), body, close)
            except (Unread, IndexError) as error:
                self.unread.append((body, close, f'a parameter of {name}: {error}'))
                break
            index = tokens.past(index) + 1
        # an old-style definition declares its parameters before its body
        while at < body:
            at = self.declaration(at, close, False)
        self.bodies.append((body, close))
        self.block(body + 1, close)
        return close + 1


class Typed(Walk):
    """A Walk whose specifiers() and declarator() read types through types,
    layout.py's Types, which read the walk's tokens as file, the index its
    take() returned."""

    def __init__(self, tokens, types, file):
        self.types, self.file = types, file
        super().__init__(tokens)

    def specifiers(self, at):
        try:
            return self.types.specifiers(self.file, at)
        except LayoutError as error:
            raise Unread(error) from None

    def declarator(self, at, base):
        try:
            name, derivations, at = self.types.declarator(self.file, at)
        except LayoutError as error:
            raise Unread(error) from None
        return name, derive(base, derivations), bool(derivations) and derivations[-1][0] == 'function', at


def inside(spans, at):
    """Whether at lies in one of spans, sorted pairs of a first index and the
    one past the last, none of which overlap."""
    index = bisect_right(spans, (at, math.inf)) - 1
    return index >= 0 and at < spans[index][1]
