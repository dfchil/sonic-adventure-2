"""One memory image of Battle's main.dol and its Chao modules, every module
linked in place, for a decompiler (ULTIMATE.md).

    python3 -I tools/battle/image.py GSBJ8P_DIR OUT_DIR

GSBJ8P_DIR holds main.dol, rel/*.rel and split/ (decomp-toolkit). Writes
OUT_DIR/image.bin, loaded at 0x80000000 (the DOL's sections at their own
addresses; module N at its base in BASES, within a branch's reach of the
DOL), and OUT_DIR/symbols.txt, one "address name kind" a line: each
function (f) and object (o) decomp-toolkit named, at its place in the image.
"""
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rel  # noqa: E402

LOAD = 0x80000000
SIZE = 0x02000000  # 32 MB covers the DOL and every module


def place_dol(image, dol):
    offs = struct.unpack_from('>18I', dol, 0)
    addrs = struct.unpack_from('>18I', dol, 0x48)
    sizes = struct.unpack_from('>18I', dol, 0x90)
    for off, addr, size in zip(offs, addrs, sizes):
        if size:
            image[addr - LOAD:addr - LOAD + size] = dol[off:off + size]


def link_into(image, data, base, bases):
    """place a module at base and apply every relocation whose target is
    known: its own, main.dol's, and the modules' in bases (id -> base)"""
    info, table, imports = rel.parse(data)
    bss_at = (len(data) + 31) & ~31
    starts = {}
    for s in table:
        starts[s['index']] = base + (s['offset'] if s['offset'] else bss_at)
    at = base - LOAD
    image[at:at + len(data)] = data
    other_starts = {}
    for module, relocs in imports:
        if module == 0:
            target_start = None
        elif module == info['id']:
            target_start = starts
        elif module in bases:
            target_start = other_starts.setdefault(module, bases[module][1])
        else:
            continue
        for section, offset, kind, _m, target, addend in relocs:
            value = addend if module == 0 else target_start[target] + addend
            p = starts[section] + offset
            i = p - LOAD
            if kind == 'ADDR32':
                struct.pack_into('>I', image, i, value & 0xffffffff)
            elif kind == 'ADDR16_LO':
                struct.pack_into('>H', image, i, value & 0xffff)
            elif kind == 'ADDR16_HI':
                struct.pack_into('>H', image, i, value >> 16 & 0xffff)
            elif kind == 'ADDR16_HA':
                struct.pack_into('>H', image, i, (value + 0x8000) >> 16 & 0xffff)
            elif kind == 'REL24':
                word = struct.unpack_from('>I', image, i)[0]
                delta = (value - p) & 0x03fffffc
                struct.pack_into('>I', image, i, (word & 0xfc000003) | delta)
            elif kind == 'REL14':
                word = struct.unpack_from('>I', image, i)[0]
                delta = (value - p) & 0xfffc
                struct.pack_into('>I', image, i, (word & 0xffff0003) | delta)
    return info['id'], starts


SECTION_NAMES = {'.text': 1, '.ctors': 2, '.dtors': 3, '.rodata': 4, '.data': 5, '.bss': 6}


def symbols_of(split_module, starts, out, absolute=False):
    """each .fn/.obj label of a module's split asm at its image address"""
    for path in sorted(split_module.glob('*.s')):
        section = None
        base_offset = None
        for line in path.read_text(errors='replace').splitlines():
            m = re.match(r'# \.(\w+):0x([0-9A-Fa-f]+) \| 0x([0-9A-Fa-f]+)', line)
            if m:
                section = '.' + m.group(1)
                base_offset = int(m.group(3 if absolute else 2), 16)
                continue
            if line.startswith(('.fn ', '.obj ')) and section is not None:
                name = line.split()[1].rstrip(',')
                kind = 'f' if line.startswith('.fn') else 'o'
                if absolute:
                    address = base_offset
                else:
                    index = SECTION_NAMES.get(section)
                    if index is None or index not in starts:
                        continue
                    address = starts[index] + base_offset
                out.append((address, name, kind))


def main(argv):
    src, out = Path(argv[1]), Path(argv[2])
    out.mkdir(parents=True, exist_ok=True)
    image = bytearray(SIZE)
    place_dol(image, (src / 'main.dol').read_bytes())
    modules = {}
    base = 0x80800000
    datas = {}
    for path in sorted((src / 'rel').glob('*.rel')):
        data = path.read_bytes()
        info, table, _ = rel.parse(data)
        size = ((len(data) + 31) & ~31) + info['bss']
        datas[info['id']] = (path.stem, data, base)
        base = (base + size + 0xffff) & ~0xffff
    # starts of every module first, so cross-module relocations resolve
    bases = {}
    for mid, (name, data, at) in datas.items():
        info, table, _ = rel.parse(data)
        bss_at = (len(data) + 31) & ~31
        bases[mid] = (at, {s['index']: at + (s['offset'] if s['offset'] else bss_at) for s in table})
    symbols = []
    split = src / 'split'
    for mid, (name, data, at) in datas.items():
        _, starts = link_into(image, data, at, bases)
        if (split / name / 'asm').is_dir():
            symbols_of(split / name / 'asm', starts, symbols)
        print(f'{name:20s} id {mid:#x} at {at:#x}')
    symbols_of(split / 'asm', None, symbols, absolute=True)
    (out / 'image.bin').write_bytes(bytes(image))
    with open(out / 'symbols.txt', 'w') as f:
        for address, name, kind in sorted(symbols):
            f.write(f'{address:08x} {name} {kind}\n')
    print(f'{len(symbols)} symbols')


if __name__ == '__main__':
    main(sys.argv)
