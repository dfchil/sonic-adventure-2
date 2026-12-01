"""Who refers to a Battle symbol, through data as well as code
(ULTIMATE.md): decomp-toolkit's split of a module, searched upward.

    python3 -I tools/battle/xref.py SPLIT MODULE SYMBOL_OR_STRING [DEPTH]

A quoted string ("al_stg_kinder_fo_tex") finds the data object holding it.
From each symbol it lists the functions and data objects that name it, then
those that name them, to DEPTH levels (default 3): a texture name leads to
its texture list, the list to the table of a room's assets, the table to
the room's code.
"""
import re
import sys
from collections import defaultdict
from pathlib import Path

NAME = re.compile(r'\b((?:lbl|fn)_[0-9A-Za-z_]+|[A-Za-z_][A-Za-z0-9_]*)\b')


def index(split, module):
    """(referrers: symbol -> {referrer}, strings: label -> text)"""
    folder = Path(split) / module / 'asm' if module != 'main' else Path(split) / 'asm'
    refs = defaultdict(set)
    strings = {}
    for path in sorted(folder.glob('*.s')):
        owner = None
        for line in path.read_text(errors='replace').splitlines():
            if line.startswith(('.fn ', '.obj ')):
                owner = line.split()[1].rstrip(',')
                continue
            if line.startswith(('.endfn', '.endobj')):
                owner = None
                continue
            if owner is None:
                continue
            stripped = line.strip()
            if stripped.startswith('.string '):
                strings[owner] = stripped[8:].strip('"')
                continue
            body = line.split('*/', 1)[-1] if line.startswith('/*') else stripped
            for name in NAME.findall(body):
                if name.startswith(('lbl_', 'fn_')) or name in ('_prolog', '_epilog'):
                    if name != owner:
                        refs[name].add(owner)
    return refs, strings


def main(argv):
    split, module, target = argv[1], argv[2], argv[3]
    depth = int(argv[4]) if len(argv) > 4 else 3
    refs, strings = index(split, module)
    if target.startswith('"') or target not in refs:
        text = target.strip('"')
        roots = [label for label, s in strings.items() if s == text]
        if not roots:
            print(f'{target}: no such symbol or string')
            return
    else:
        roots = [target]
    seen = set()

    def walk(symbol, level):
        for referrer in sorted(refs.get(symbol, ())):
            print('  ' * level + referrer)
            if referrer not in seen and level < depth:
                seen.add(referrer)
                walk(referrer, level + 1)

    for root in roots:
        print(root, repr(strings.get(root, '')))
        walk(root, 1)


if __name__ == '__main__':
    main(sys.argv)
