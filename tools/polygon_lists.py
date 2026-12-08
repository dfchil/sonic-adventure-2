"""Write GCC declarations that align polygon lists on 4-byte boundaries.

    python3 tools/polygon_lists.py SOURCE OUT

njCnkSetMaterial reads colors as Uint32. SHC aligns the polygon list data
on 4 bytes. GCC can align a Sint16 array on 2, causing the SH-4 load to fault.

Each chunk model's plist binding identifies the datum to align. GCC compiles
OUT with SOURCE included first, so __typeof__ can reuse the declared type.
The extern preserves static linkage. A function-local target is an error
because the declaration cannot name it.

OUT also records each list for the linked image's color check.
"""
import argparse
from pathlib import Path
import re

import body_bindings
from body_data import bodies, declared_kinds, typed_bodies
from config import NAME, fail, save
from decls import declarations
from kinds import DECLARED, KINDS
from layout import LayoutError

WORD = 4


def polygon_lists(source):
    """Return sorted (datum name, datum size in bytes, list offset in bytes) tuples."""
    texts, types, declarators = declarations(source)
    definitions = bodies(source, texts, declarators)
    layouts = typed_bodies(source, types, definitions)
    _, pointers, _, _ = body_bindings.read_all(source)
    declared = {}
    for ctype, kind in DECLARED.items():
        try:
            declared[types.resolve(types.term(ctype))] = kind
        except LayoutError:
            continue  # a type that no header of the source declares
    scoped = {each.name for each in definitions if each.function is not None}
    found = set()
    for each in definitions:
        for at, kind in declared_kinds(types, each.term, declared):
            for field in KINDS[kind].pointers:
                target, addend = pointers.get((each.name, at + field.offset), (None, None))
                if field.target != 'chunk_polygons' or target not in layouts:
                    continue
                if target in scoped:
                    fail(f"{source}: {target} holds a polygon list, and a function's block declares it")
                found.add((target, layouts[target][0].size, addend))
    return sorted(found)


COUNT = '/* polygon lists: {} */\n'
LIST = '/* polygon list {} {} {} */\n'


def declarations_text(source):
    return render(polygon_lists(source))


def render(found):
    names = sorted({name for name, _, _ in found})
    return (COUNT.format(len(found)) + ''.join(LIST.format(*each) for each in found)
            + ''.join(f'extern __typeof__({name}) {name} __attribute__((aligned({WORD})));\n' for name in names))


def recorded(path):
    """Read the recorded lists. An empty list is valid. None means to parse the source."""
    try:
        text = Path(path).read_text(encoding='ascii')
    except (OSError, UnicodeDecodeError):
        return None
    if not text.startswith('/* polygon lists: '):
        return None
    rows = re.findall(rf'^/\* polygon list ({NAME.pattern}) ([0-9]{{1,10}}) ([0-9]{{1,10}}) \*/$', text, re.M)
    found = sorted({(name, int(size), int(offset)) for name, size, offset in rows})
    if any(not offset < size <= 0xffffffff for _, size, offset in found):
        return None
    return found if text == render(found) else None


def main(argv=None):
    parser = argparse.ArgumentParser(prog='polygon_lists', description=__doc__.split('\n\n')[0])
    parser.add_argument('source', metavar='SOURCE', help='a body source, such as modules/shared/gold_beetle.c')
    parser.add_argument('out', metavar='OUT', help='where to write the declarations')
    args = parser.parse_args(argv)
    save(args.out, declarations_text(Path(args.source)).encode())


if __name__ == '__main__':
    main()
