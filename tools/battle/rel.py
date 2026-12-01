"""GameCube relocatable modules (REL), as SA2 PC ships Battle's Chao areas
(ChaoStg*.prs: PRS-compressed REL, big-endian PowerPC). ULTIMATE.md.

    python3 -I tools/battle/rel.py MODULE.prs [--dump DIR]

Prints the module's header, sections, imports and relocation counts. With
--dump, writes each section's bytes as DIR/sectionN.bin and the relocations
as DIR/relocations.txt (section, offset, type, target module, section,
addend), the inputs for translating its code and lifting its data.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gvm import load_prs  # noqa: E402

TYPES = {0: 'NONE', 1: 'ADDR32', 2: 'ADDR24', 3: 'ADDR16', 4: 'ADDR16_LO', 5: 'ADDR16_HI',
         6: 'ADDR16_HA', 7: 'ADDR14', 10: 'REL24', 11: 'REL14', 201: 'NOP', 202: 'SECTION',
         203: 'END'}


def parse(data):
    (mid, _next, _prev, sections, section_off, name_off, name_size, version, bss_size,
     rel_off, imp_off, imp_size, prolog_s, epilog_s, unres_s, bss_s, prolog, epilog,
     unresolved) = struct.unpack_from('>IIIIIIIIIIIIBBBBIII', data, 0)
    info = {'id': mid, 'version': version, 'bss': bss_size,
            'prolog': (prolog_s, prolog), 'epilog': (epilog_s, epilog),
            'unresolved': (unres_s, unresolved)}
    table = []
    for i in range(sections):
        off, size = struct.unpack_from('>II', data, section_off + i * 8)
        table.append({'index': i, 'offset': off & ~1, 'exec': bool(off & 1), 'size': size})
    imports = []
    for i in range(imp_size // 8):
        module, at = struct.unpack_from('>II', data, imp_off + i * 8)
        relocs = []
        section = 0
        offset = 0
        while True:
            delta, kind, sect, addend = struct.unpack_from('>HBBI', data, at)
            at += 8
            offset += delta
            if kind == 203:
                break
            if kind == 202:
                section, offset = sect, 0
                continue
            if kind == 201:
                continue
            relocs.append((section, offset, TYPES.get(kind, kind), module, sect, addend))
        imports.append((module, relocs))
    return info, table, imports


BASE = 0x40000000  # where link() places a module


def link(data, base=BASE):
    """the module with its own relocations applied, as one image at base:
    each section at base + its file offset (bss after the file). returns
    (image, address of section n's start). a pointer into main.dol keeps its
    address; one into another module becomes 0"""
    info, table, imports = parse(data)
    bss_at = (len(data) + 31) & ~31
    image = bytearray(data) + bytes(bss_at - len(data) + info['bss'])
    starts = {}
    for s in table:
        starts[s['index']] = base + (s['offset'] if s['offset'] else bss_at)
    mid = info['id']
    for module, relocs in imports:
        for section, offset, kind, _m, target, addend in relocs:
            if module == mid:
                value = starts[target] + addend
            elif module == 0:
                value = addend
            else:
                value = 0
            at = starts[section] - base + offset
            if kind == 'ADDR32':
                struct.pack_into('>I', image, at, value & 0xffffffff)
            elif kind == 'ADDR16_LO':
                struct.pack_into('>H', image, at, value & 0xffff)
            elif kind == 'ADDR16_HA':
                struct.pack_into('>H', image, at, ((value + 0x8000) >> 16) & 0xffff)
            elif kind == 'ADDR16_HI':
                struct.pack_into('>H', image, at, (value >> 16) & 0xffff)
            # REL24 and the rest are code: models need only data pointers
    return bytes(image), starts


def main(argv):
    data = load_prs(argv[1])
    info, table, imports = parse(data)
    print(f"module {info['id']:#x} version {info['version']} bss {info['bss']:#x}")
    print(f"prolog {info['prolog']} epilog {info['epilog']} unresolved {info['unresolved']}")
    for s in table:
        if s['size']:
            print(f"  section {s['index']}: {'code' if s['exec'] else 'data'} "
                  f"at {s['offset']:#x} size {s['size']:#x}")
    for module, relocs in imports:
        print(f"  imports from module {module:#x}: {len(relocs)} relocations")
    if '--dump' in argv:
        folder = Path(argv[argv.index('--dump') + 1])
        folder.mkdir(parents=True, exist_ok=True)
        for s in table:
            if s['size'] and s['offset']:
                (folder / f"section{s['index']}.bin").write_bytes(
                    data[s['offset']:s['offset'] + s['size']])
        with open(folder / 'relocations.txt', 'w') as out:
            for module, relocs in imports:
                for r in relocs:
                    out.write('%d %#x %s %#x %d %#x\n' % r)


if __name__ == '__main__':
    main(sys.argv)
