"""Pair each Battle Chao function with its Dreamcast counterpart
(ULTIMATE.md, step 1).

    python3 -I tools/battle/pair.py SPLIT OUT.tsv [DC_ELF...]

SPLIT is decomp-toolkit's split of the owner's GSBJ8P disc (main.dol and
the Chao modules; ULTIMATE.md#findings). DC_ELF defaults to the port's own
images: 1st_read, chao and the chaostg* modules in build/dc/images.

Each function on either side gets features: the strings it references, the
float constants it loads, its callees in order and its size. Pairs come
from, in turn:
  strings   a unique best match of referenced strings
  floats    a unique best match of three or more distinctive floats
  calls     the callees of a paired function, aligned in order, where the
            two sides' callees at the same place are both unpaired
and each round repeats until no pair is added. OUT.tsv lists every Battle
function: module, name, size, the Dreamcast function or '-', its source
file, the method and score. A summary by module goes to stdout; a Battle
function left unpaired is either new in Battle or still to be found.
"""
import re
import struct
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

from elftools.elf.elffile import ELFFile

REPO = Path(__file__).resolve().parents[2]
OBJDUMP = REPO / 'tools' / 'sh-elf' / 'bin' / 'sh-elf-objdump'


class Fn:
    __slots__ = ('side', 'module', 'name', 'size', 'strings', 'floats', 'calls', 'pair', 'how',
                 'score', 'source', 'ints', 'callers', 'globals', 'mapped')

    def __init__(self, side, module, name):
        self.side, self.module, self.name = side, module, name
        self.size = 0
        self.strings = set()
        self.floats = set()
        self.calls = []
        self.ints = set()
        self.callers = []
        self.globals = []
        self.mapped = set()
        self.pair = None
        self.how = ''
        self.score = 0.0
        self.source = ''


def nice_float(v):
    """a float a programmer wrote: finite, not tiny or huge, few digits"""
    if v != v or v in (0.0,) or not 1e-4 <= abs(v) <= 1e7:
        return None
    r = float(f'{v:.6g}')
    f32 = struct.unpack('<f', struct.pack('<f', r))[0]
    if f32 != struct.unpack('<f', struct.pack('<f', v))[0]:
        return None
    return r


# ---- Battle (PowerPC, decomp-toolkit asm) ---------------------------------

LABEL_REF = re.compile(r'\b(lbl_[0-9A-Za-z_]+|fn_[0-9A-Za-z_]+|[A-Za-z_][A-Za-z0-9_]*)@(?:ha|l|sda21)')
CALL = re.compile(r'\bbl\s+([A-Za-z_][A-Za-z0-9_]*)')
IMM = re.compile(r'\b(?:li|cmpwi|cmplwi|addi|ori|lis)\s+r\d+,\s*(?:r\d+,\s*)?(-?0x[0-9A-Fa-f]+)\s*$')


def distinctive(v):
    """an integer constant worth matching on: not small, not an address"""
    v &= 0xffffffff
    return 0x100 <= v < 0x80000000 and v not in (0x4330, 0x8000, 0xffff) and v & 0xff


def battle_functions(split):
    split = Path(split)
    data = {}  # label -> ('s', text) or ('f', value)
    fns = []
    modules = [('main', split / 'asm')] + [(p.name, p / 'asm') for p in sorted(split.iterdir())
                                           if (p / 'asm').is_dir()]
    for module, folder in modules:
        for path in sorted(folder.glob('*.s')):
            text = path.read_text(errors='replace')
            if '_text' in path.name:
                continue
            label = None
            for line in text.splitlines():
                line = line.strip()
                if line.startswith('.obj '):
                    label = line[5:].split(',')[0]
                elif line.startswith('.endobj'):
                    label = None
                elif label and line.startswith('.string '):
                    data.setdefault(label, ('s', line[8:].strip().strip('"')))
                elif label and line.startswith(('.float ', '.double ')):
                    try:
                        v = nice_float(float(line.split()[1]))
                    except ValueError:
                        v = None
                    if v is not None and label not in data:
                        data[label] = ('f', v)
    for module, folder in modules:
        for path in sorted(folder.glob('*text*.s')):
            fn = None
            for line in path.read_text(errors='replace').splitlines():
                if line.startswith('.fn '):
                    fn = Fn('battle', module, line[4:].split(',')[0])
                    fns.append(fn)
                elif line.startswith('.endfn'):
                    fn = None
                elif fn is not None and line.startswith('/*'):
                    fn.size += 4
                    for ref in LABEL_REF.findall(line):
                        kind = data.get(ref)
                        if kind and kind[0] == 's':
                            fn.strings.add(kind[1])
                        elif kind:
                            fn.floats.add(kind[1])
                        elif ref.startswith('lbl_') and '@ha' in line and \
                                (not fn.globals or fn.globals[-1] != ref):
                            fn.globals.append(ref)
                    call = CALL.search(line)
                    if call:
                        fn.calls.append(call.group(1))
                    imm = IMM.search(line)
                    if imm:
                        v = int(imm.group(1), 16)
                        if distinctive(v):
                            fn.ints.add(v)
    return fns


# ---- Dreamcast (SH-4, the port's ELFs) -----------------------------------

POOL = re.compile(r'mov\.l\s+\S+.*!\s+(?:0x)?([0-9a-f]+)(?:\s+<([^>+]+)(\+0x[0-9a-f]+)?>)?')
JUMP = re.compile(r'\b(?:bsr|jsr|bra)\s+.*?<([^>+]+)>')
MOVA = re.compile(r'\bmova\s+([0-9a-f]+)\s')


def dc_functions(elfs):
    fns = []
    every = set()
    for elf_path in elfs:
        with open(elf_path, 'rb') as f:
            symtab = ELFFile(f).get_section_by_name('.symtab')
            if symtab:
                every |= {s.name for s in symtab.iter_symbols()
                          if s['st_info']['type'] == 'STT_FUNC'}
    for elf_path in elfs:
        module = Path(elf_path).stem
        with open(elf_path, 'rb') as f:
            elf = ELFFile(f)
            ranges = []
            code = []
            for section in elf.iter_sections():
                if section['sh_type'] == 'SHT_PROGBITS' and section['sh_addr']:
                    (code if section['sh_flags'] & 4 else ranges).append(
                        (section['sh_addr'], section.data()))
            symtab = elf.get_section_by_name('.symtab')
            funcs = every

        def read(addr, size):
            for base, blob in ranges:
                if base <= addr and addr + size <= base + len(blob):
                    return blob[addr - base:addr - base + size]
            return None

        def read_code(addr, size):
            for base, blob in code:
                if base <= addr and addr + size <= base + len(blob):
                    return blob[addr - base:addr - base + size]
            return None

        def string_at(addr):
            raw = read(addr, 64)
            if not raw:
                return None
            end = raw.find(b'\0')
            if end < 4:
                return None
            s = raw[:end]
            if all(32 <= c < 127 for c in s):
                return s.decode()
            return None

        dump = subprocess.run([str(OBJDUMP), '-d', '--no-show-raw-insn', str(elf_path)],
                              capture_output=True, text=True).stdout
        fn = None
        for line in dump.splitlines():
            if line.endswith('>:') and ' <' in line:
                name = line.split('<', 1)[1][:-2].lstrip('_')
                if name.startswith(('L_', '.L')):
                    continue
                fn = Fn('dc', module, name)
                fns.append(fn)
                continue
            if fn is None or ':\t' not in line:
                continue
            fn.size += 2
            m = POOL.search(line)
            if m:
                value = int(m.group(1), 16)
                sym = m.group(2)
                if sym and m.group(3) is None and sym.lstrip('_') != fn.name and \
                        (sym in funcs or sym.lstrip('_') in {x.lstrip('_') for x in ()}):
                    fn.calls.append(sym.lstrip('_'))
                    continue
                s = string_at(value)
                if s:
                    fn.strings.add(s)
                    continue
                if sym and m.group(3) is None and sym not in funcs:
                    if not fn.globals or fn.globals[-1] != sym:
                        fn.globals.append(sym)
                    continue
                if distinctive(value) and value < 0x8c000000:
                    fn.ints.add(value)
                raw = read(value, 4)
                for v in ([struct.unpack('<f', raw)[0]] if raw else []) + \
                        [struct.unpack('<f', struct.pack('<I', value & 0xffffffff))[0]]:
                    nv = nice_float(v)
                    if nv is not None:
                        fn.floats.add(nv)
                continue
            m = MOVA.search(line)
            if m:
                raw = read_code(int(m.group(1), 16), 4)
                if raw:
                    nv = nice_float(struct.unpack('<f', raw)[0])
                    if nv is not None:
                        fn.floats.add(nv)
                continue
            if 'fldi1' in line:
                fn.floats.add(1.0)
            j = JUMP.search(line)
            if j and ('bsr' in line or 'jsr' in line):
                target = j.group(1).lstrip('_')
                if target != fn.name:
                    fn.calls.append(target)
    return [f for f in fns if f.size]


# ---- pairing ------------------------------------------------------------

def jaccard(a, b):
    return len(a & b) / len(a | b) if a and b else 0.0


def pair(a, b, how, score):
    a.pair, b.pair, a.how, b.how, a.score, b.score = b, a, how, how, score, score


def by_features(battle, dc, attr, least, threshold, margin=0.1):
    """pair by a feature set, each item weighted by its rarity among the
    Dreamcast functions (log of how few have it): a unique best match whose
    weighted overlap reaches threshold, margin ahead of the next"""
    import math
    index = defaultdict(list)
    for d in dc:
        for item in getattr(d, attr):
            index[item].append(d)
    total = len(dc)

    def weight(item):
        return math.log((total + 1) / (len(index.get(item, ())) + 1)) + 0.1

    added = 0
    candidates = []
    for b in battle:
        items = getattr(b, attr)
        if b.pair is not None or len(items) < least:
            continue
        wb = sum(weight(i) for i in items)
        scored = []
        for d in {d for item in items for d in index.get(item, ()) if d.pair is None}:
            other = getattr(d, attr)
            if len(other) < least:
                continue
            shared = sum(weight(i) for i in items & other)
            wd = sum(weight(i) for i in other)
            # inlining makes the Dreamcast side's set bigger: lean on the
            # Battle side's coverage
            score = shared / (0.7 * wb + 0.3 * wd)
            scored.append((score, d))
        scored.sort(key=lambda t: -t[0])
        if not scored or scored[0][0] < threshold:
            continue
        if len(scored) > 1 and scored[1][0] > scored[0][0] - margin:
            continue
        candidates.append((scored[0][0], b, scored[0][1]))
    for score, b, d in sorted(candidates, key=lambda t: -t[0]):
        if b.pair is None and d.pair is None:
            pair(b, d, attr, score)
            added += 1
    return added


def by_calls(battle, dc_by_name, battle_by_name):
    """align each paired function's callees: between callees already paired
    to each other, runs of the same length pair up in order"""
    import difflib
    added = 0
    for b in battle:
        d = b.pair
        if d is None or not b.calls or not d.calls:
            continue
        bc = [battle_by_name.get(c) for c in b.calls]
        dcc = [dc_by_name.get(c) for c in d.calls]
        left = [x.pair.name if x is not None and x.pair is not None else f'?b{i}'
                for i, x in enumerate(bc)]
        right = [y.name if y is not None and y.pair is not None else f'?d{i}'
                 for i, y in enumerate(dcc)]
        blocks = difflib.SequenceMatcher(None, left, right, autojunk=False).get_matching_blocks()
        i = j = 0
        for block in blocks:
            if block.a - i == block.b - j:
                for k in range(block.a - i):
                    x, y = bc[i + k], dcc[j + k]
                    if x is None or y is None or x.pair is not None or y.pair is not None:
                        continue
                    ratio = min(x.size, y.size * 2) / max(x.size, y.size * 2, 1)
                    if ratio > 0.2:
                        pair(x, y, 'calls', ratio)
                        added += 1
            i, j = block.a + block.size, block.b + block.size
    return added


def by_callers(battle, dc_by_name, battle_by_name):
    """a paired function's one unpaired caller on each side pair up"""
    added = 0
    for b in battle:
        d = b.pair
        if d is None:
            continue
        bx = [x for x in b.callers if x.pair is None]
        dy = [y for y in d.callers if y.pair is None]
        if len(bx) == 1 and len(dy) == 1:
            x, y = bx[0], dy[0]
            ratio = min(x.size, y.size * 2) / max(x.size, y.size * 2, 1)
            if ratio > 0.3:
                pair(x, y, 'callers', ratio)
                added += 1
    return added


def by_globals(battle, dc):
    """learn which Battle global is which Dreamcast one from paired
    functions' references in order, then pair functions whose translated
    globals match"""
    import difflib
    votes = defaultdict(lambda: defaultdict(int))
    for b in battle:
        d = b.pair
        if d is None or not b.globals or not d.globals:
            continue
        blocks = difflib.SequenceMatcher(None, b.globals, d.globals, autojunk=False)
        if len(b.globals) == len(d.globals):
            for x, y in zip(b.globals, d.globals):
                votes[x][y] += 2
        elif min(len(b.globals), len(d.globals)) == 1 and len(set(b.globals)) == 1 \
                and len(set(d.globals)) == 1:
            votes[b.globals[0]][d.globals[0]] += 2
    mapping = {}
    for x, ys in votes.items():
        best = sorted(ys.items(), key=lambda t: -t[1])
        if best[0][1] >= 2 and (len(best) == 1 or best[1][1] * 2 < best[0][1]):
            mapping[x] = best[0][0]
    for b in battle:
        b.mapped = {mapping[g] for g in b.globals if g in mapping}
    for d in dc:
        d.mapped = set(d.globals)
    return by_features(battle, dc, 'mapped', 1, 0.6), len(mapping)


def by_neighbours(battle, dc, battle_by_name, dc_by_name):
    """pair by the sets of already-paired callees and callers, in Dreamcast
    names: order-free, so it bears the two compilers' different inlining"""
    for b in battle:
        callees = {battle_by_name[c].pair.name for c in b.calls
                   if c in battle_by_name and battle_by_name[c].pair is not None}
        callers = {'<' + x.pair.name for x in b.callers if x.pair is not None}
        b.mapped = callees | callers
    for d in dc:
        d.mapped = set(d.calls) | {'<' + x.name for x in d.callers}
    return by_features(battle, dc, 'mapped', 2, 0.65, 0.15)


def by_neighbours_loose(battle, dc, battle_by_name, dc_by_name):
    by_neighbours(battle, dc, battle_by_name, dc_by_name)  # refresh mapped
    return by_features(battle, dc, 'mapped', 2, 0.5, 0.25)


def sources(dc):
    """the source file defining each DC function, by a scan of the repo"""
    defined = {}
    pattern = re.compile(r'^[A-Za-z][^;=()]*?\b([A-Za-z_][A-Za-z0-9_]*)\s*\([^;]*$')
    for folder in ('src', 'modules', 'engine'):
        for path in (REPO / folder).rglob('*.c'):
            for line in path.read_text(errors='replace').splitlines():
                m = pattern.match(line)
                if m and not line.startswith(('if', 'while', 'for', 'return', 'switch')):
                    defined.setdefault(m.group(1), str(path.relative_to(REPO)))
    for d in dc:
        d.source = defined.get(d.name, '')


def main(argv):
    split, out = argv[1], argv[2]
    elfs = argv[3:] or [str(p) for p in sorted((REPO / 'build/dc/images').glob('*.elf'))
                        if p.stem in ('1st_read', 'chao') or p.stem.startswith('chaostg')]
    battle = battle_functions(split)
    dc = dc_functions(elfs)
    sources(dc)
    # the port's own engine (engine/dc) has no Battle counterpart
    dc = [d for d in dc if not d.source.startswith('engine/')]
    battle_by_name = {b.name: b for b in battle}
    dc_by_name = {}
    for d in dc:
        dc_by_name.setdefault(d.name, d)
    for group, by_name in ((battle, battle_by_name), (dc, dc_by_name)):
        for f in group:
            for c in set(f.calls):
                callee = by_name.get(c)
                if callee is not None:
                    callee.callers.append(f)
    rounds = 0
    while True:
        rounds += 1
        added = by_features(battle, dc, 'strings', 1, 0.5)
        added += by_features(battle, dc, 'floats', 3, 0.6)
        added += by_features(battle, dc, 'ints', 2, 0.6)
        added += by_calls(battle, dc_by_name, battle_by_name)
        added += by_callers(battle, dc_by_name, battle_by_name)
        more, mapped = by_globals(battle, dc)
        added += more
        added += by_neighbours(battle, dc, battle_by_name, dc_by_name)
        if not added:
            added += by_features(battle, dc, 'floats', 2, 0.99)
        if not added:
            # last: looser neighbour matches, still unique by a wide margin
            added += by_features(battle, dc, 'strings', 1, 0.35, 0.2)
            added += by_neighbours_loose(battle, dc, battle_by_name, dc_by_name)
        if not added or rounds > 20:
            break
    with open(out, 'w') as f:
        f.write('module\tbattle\tbytes\tdc\tdc_module\tsource\thow\tscore\n')
        for b in battle:
            d = b.pair
            f.write(f'{b.module}\t{b.name}\t{b.size}\t{d.name if d else "-"}\t'
                    f'{d.module if d else "-"}\t{d.source if d else ""}\t{b.how}\t{b.score:.2f}\n')
    totals = defaultdict(lambda: [0, 0, 0, 0])
    for b in battle:
        t = totals[b.module]
        t[0] += 1
        t[1] += b.size
        if b.pair:
            t[2] += 1
            t[3] += b.size
    print(f'{len(battle)} Battle functions, {len(dc)} Dreamcast functions, {rounds} rounds')
    for module, (n, size, paired, psize) in sorted(totals.items()):
        print(f'  {module:18s} {paired:5d}/{n:5d} functions paired, '
              f'{100 * psize / max(size, 1):5.1f}% of code')


if __name__ == '__main__':
    main(sys.argv)
