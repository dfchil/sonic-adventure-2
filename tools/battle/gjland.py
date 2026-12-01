"""A Battle land table (a room's or a stage's ground and scenery) as the
port's C (ULTIMATE.md, step 2): its texture list, each entry's model by
tools/battle/gjmodel.py, the entries and the table, in one directory.

    python3 -I tools/battle/gjland.py MODULE SECTION:OFFSET NAME OUTDIR

writes OUTDIR/NAME.c, which defines `struct land_table NAME_land` and
`NJS_TEXLIST NAME_texlist`, and the .inc files it includes (as
OUTDIR's name/...). Drawn entries (flag 0x80000000) are chunk objects;
collision entries' basic models are not converted yet, and are left out
with a note.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gjmodel  # noqa: E402
import rel  # noqa: E402
from gvm import load_prs  # noqa: E402

DRAWN = 0x80000000


def c_string(img, address, limit=64):
    out = bytearray()
    while address and len(out) < limit:
        b = img.u8(address)
        if b == 0:
            break
        out.append(b)
        address += 1
    return out.decode('latin-1')


def main(argv):
    module, where, name, outdir = argv[1], argv[2], argv[3], Path(argv[4])
    data = load_prs(module)
    image, starts = rel.link(data)
    img = gjmodel.Image(image, starts)
    section, offset = where.split(':')
    land = starts[int(section)] + int(offset, 16)
    count, drawn, unk, motions, flags, users = (img.u16(land + i * 2) for i in range(6))
    count = struct.unpack('>h', struct.pack('>H', count))[0]
    drawn = struct.unpack('>h', struct.pack('>H', drawn))[0]
    clip = img.f32(land + 12)
    entries, pvm, texlist = img.u32(land + 16), img.u32(land + 24), img.u32(land + 28)
    outdir.mkdir(parents=True, exist_ok=True)
    lines = ['/* made by tools/battle/gjland.py from the owner\'s Battle disc */',
             '#include <ninja.h>', '#include <sg_xpt.h>', '', '#include "collision/world.h"', '']
    # the texture list
    names = []
    if texlist:
        textures, number = img.u32(texlist), img.u32(texlist + 4)
        names = [c_string(img, img.u32(textures + i * 12)) for i in range(number)]
    for i, tex in enumerate(names):
        lines.append(f'static char {name}_texture_{i}[] = "{tex}";')
    lines.append(f'static NJS_TEXNAME {name}_textures[{max(len(names), 1)}] = {{')
    lines += [f'    {{{name}_texture_{i}, 0, 0}},' for i in range(len(names))] or ['    {0, 0, 0},']
    lines.append('};')
    lines.append(f'NJS_TEXLIST {name}_texlist = {{{name}_textures, {len(names)}}};')
    lines.append(f'static char {name}_pvm[] = "{c_string(img, pvm)}";')
    # each entry's object
    rows = []
    for i in range(count):
        e = entries + i * 0x20
        center = [img.f32(e + k * 4) for k in range(3)]
        radius = img.f32(e + 12)
        obj, blocks, eflags = img.u32(e + 16), img.u32(e + 24), img.u32(e + 28)
        if not eflags & DRAWN:
            lines.append(f'/* entry {i}: collision (flags {eflags:#x}) left out */')
            continue
        tree = gjmodel.read_object(img, obj)
        node = f'{name}_entry_{i}'
        gjmodel.write(tree, node, outdir)
        lines.append(f'#include "{node}.c"')
        rows.append(f'    {{{{{", ".join(gjmodel.fmt(v) for v in center)}}}, {gjmodel.fmt(radius)}, '
                    f'(NJS_OBJECT *)&{node}, 0, {blocks}, {eflags}U}},')
    lines.append(f'static struct land_entry {name}_entries[{max(len(rows), 1)}] = {{')
    lines += rows or ['    {{0.0F, 0.0F, 0.0F}, 0.0F, 0, 0, 0, 0},']
    lines.append('};')
    lines.append(f'struct land_table {name}_land = {{{len(rows)}, -1, {struct.unpack(">h", struct.pack(">H", unk))[0]}, '
                 f'0, {flags}, 0, {gjmodel.fmt(clip)}, {name}_entries, 0, {name}_pvm, &{name}_texlist}};')
    (outdir / f'{name}.c').write_text('\n'.join(lines) + '\n')
    print(f'{name}: {len(rows)} of {count} entries, {len(names)} textures ({c_string(img, pvm)})')


if __name__ == '__main__':
    main(sys.argv)
