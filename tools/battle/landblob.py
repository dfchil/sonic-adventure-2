"""A Battle land as a relocatable blob the port loads from the disc while
its room is open (ULTIMATE.md, step 4): the Kindergarten's Battle rooms
don't fit the module beside the Dreamcast's, so each loads on its own.

    python3 -I tools/battle/landblob.py [--color-only] MODULE SECTION:OFFSET PVM OUT [NAMES]

--color-only writes vertices with colours and no normals as NJD_CV_D8
(gjmodel.COLOR_ONLY): Battle's 2P stage lands, at 4 words a vertex for 7.

NAMES, joined by +, follow the land's own in its texture list: the
textures a Battle 2P stage's PVM gains (tools/battle/assets.py,
BATTLE_STAGES) for the Dreamcast stage objects that look them up there.

OUT (PRS-compressed when it ends in .prs) is:
    'ULB1', u32 size, u32 the land table's offset, u32 relocations,
    u32 the offset of each pointer to fix, then the data,
little-endian, every offset from the blob's start. Each pointer holds an
offset from the blob's start until engine/dc/ultimate/land_blob.c adds
the blob's address. The data lay out the port's own structs under
-fpack-struct=4: struct land_table and struct land_entry
(src/collision/world.h), NJS_CNK_OBJECT and NJS_CNK_MODEL (sdk ninja.h),
NJS_TEXLIST and NJS_TEXNAME. PVM names the texture archive the land loads.
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gjland  # noqa: E402
import gjmodel  # noqa: E402
import rel  # noqa: E402
from gvm import load_prs  # noqa: E402

PRSKIT = Path(__file__).resolve().parents[2] / 'build' / 'prskit'
HEADER = 16


class Blob:
    def __init__(self):
        self.data = bytearray()
        self.relocs = []

    def align(self, n=4):
        self.data += bytes(-len(self.data) % n)

    def here(self):
        return HEADER + len(self.data)

    def put(self, fmt, *values):
        self.data += struct.pack('<' + fmt, *values)

    def pointer(self, target):
        """a pointer field: target is an offset from the blob's start, or
        None for null"""
        if target is None:
            self.put('I', 0)
        else:
            self.relocs.append(self.here())
            self.put('I', target)

    def patch_pointer(self, at, target):
        struct.pack_into('<I', self.data, at - HEADER, target)
        self.relocs.append(at)

    def bytes(self, root):
        body = bytes(self.data)
        relocs = sorted(self.relocs)
        head = b'ULB1' + struct.pack('<III', 0, 0, 0)
        # the header grows by the relocation table, so offsets move by it
        shift = len(relocs) * 4
        fixed = bytearray(body)
        for at in relocs:
            value = struct.unpack_from('<I', fixed, at - HEADER)[0]
            struct.pack_into('<I', fixed, at - HEADER, value + shift if value else 0)
        table = b''.join(struct.pack('<I', at + shift) for at in relocs)
        size = HEADER + shift + len(fixed)
        head = b'ULB1' + struct.pack('<III', size, root + shift, len(relocs))
        return head + table + bytes(fixed)


def put_tree(blob, tree):
    """the node tree's models then nodes; returns the root node's offset"""
    nodes = []

    def walk(o):
        nodes.append(o)
        if o['child']:
            walk(o['child'])
        if o['sibling']:
            walk(o['sibling'])

    walk(tree)
    models = {}
    for o in nodes:
        if o['model']:
            words, polys, center, radius = gjmodel.chunk_model(o['model'])
            blob.align(4)
            vlist = blob.here()
            for w in words:
                blob.put('i', w)
            blob.align(4)
            plist = blob.here()
            for p in polys:
                blob.put('h', p)
            blob.align(4)
            models[id(o)] = blob.here()
            blob.pointer(vlist)
            blob.pointer(plist)
            blob.put('ffff', *center, radius)
    blob.align(4)
    first = blob.here()
    places = {id(o): first + i * 52 for i, o in enumerate(nodes)}
    for o in nodes:
        blob.put('I', o['flags'])
        blob.pointer(models.get(id(o)))
        blob.put('fff', *o['pos'])
        blob.put('iii', *o['ang'])
        blob.put('fff', *o['scl'])
        blob.pointer(places[id(o['child'])] if o['child'] else None)
        blob.pointer(places[id(o['sibling'])] if o['sibling'] else None)
    return places[id(tree)]


def put_basic_model(blob, img, model):
    """a basic model (NJS_MODEL), as collision takes it: points, normals,
    meshsets with their polygons, materials"""
    points, normals, nb_point = img.u32(model), img.u32(model + 4), img.s32(model + 8)
    meshsets, mats = img.u32(model + 12), img.u32(model + 16)
    nb_meshset, nb_mat = img.u16(model + 20), img.u16(model + 22)
    center = [img.f32(model + 24 + k * 4) for k in range(3)]
    radius = img.f32(model + 36)
    blob.align(4)
    points_at = blob.here()
    for i in range(nb_point * 3):
        blob.put('f', img.f32(points + i * 4))
    normals_at = None
    if normals:
        normals_at = blob.here()
        for i in range(nb_point * 3):
            blob.put('f', img.f32(normals + i * 4))
    sets = []
    for k in range(nb_meshset):
        m = meshsets + k * 0x18
        type_mat, nb_mesh = img.u16(m), img.u16(m + 2)
        meshes = img.u32(m + 4)
        kind = type_mat >> 14
        shorts = []
        at = meshes
        corners = 0
        for _ in range(nb_mesh):
            if kind in (0, 1):
                n = 3 if kind == 0 else 4
                shorts += [img.u16(at + i * 2) for i in range(n)]
                at += n * 2
                corners += n
            else:
                head = img.u16(at)
                n = head & 0x3fff
                shorts += [head] + [img.u16(at + 2 + i * 2) for i in range(n)]
                at += 2 + n * 2
                corners += n
        blob.align(4)
        meshes_at = blob.here()
        for v in shorts:
            blob.put('H', v)
        extras = []
        for offset, per in ((8, 4), (12, 12), (16, 4), (20, 4)):  # attrs, normals, colours, uvs
            source = img.u32(m + offset)
            if not source:
                extras.append(None)
                continue
            count = nb_mesh if offset == 8 else corners
            blob.align(4)
            extras.append(blob.here())
            for i in range(count * per // 4):
                if offset == 12:
                    blob.put('f', img.f32(source + i * 4))
                else:
                    blob.put('I', img.u32(source + i * 4))
        sets.append((type_mat, nb_mesh, meshes_at, extras))
    blob.align(4)
    sets_at = blob.here()
    for type_mat, nb_mesh, meshes_at, extras in sets:
        blob.put('HH', type_mat, nb_mesh)
        blob.pointer(meshes_at)
        for e in extras:
            blob.pointer(e)
    mats_at = None
    if mats and nb_mat:
        mats_at = blob.here()
        for i in range(nb_mat):
            m = mats + i * 20
            blob.put('IIfII', img.u32(m), img.u32(m + 4), img.f32(m + 8), img.u32(m + 12),
                     img.u32(m + 16))
    model_at = blob.here()
    blob.pointer(points_at)
    blob.pointer(normals_at)
    blob.put('i', nb_point)
    blob.pointer(sets_at)
    blob.pointer(mats_at)
    blob.put('HH', nb_meshset, nb_mat)
    blob.put('ffff', *center, radius)
    return model_at


def put_basic_tree(blob, img, address):
    """a basic NJS_OBJECT tree; returns the root's offset"""
    nodes = []

    def walk(a):
        nodes.append(a)
        if img.u32(a + 44):
            walk(img.u32(a + 44))
        if img.u32(a + 48):
            walk(img.u32(a + 48))

    walk(address)
    models = {a: put_basic_model(blob, img, img.u32(a + 4)) for a in nodes if img.u32(a + 4)}
    blob.align(4)
    first = blob.here()
    places = {a: first + i * 52 for i, a in enumerate(nodes)}
    for a in nodes:
        blob.put('I', img.u32(a))
        blob.pointer(models.get(a))
        blob.put('fff', *(img.f32(a + 8 + k * 4) for k in range(3)))
        blob.put('iii', *(img.s32(a + 20 + k * 4) for k in range(3)))
        blob.put('fff', *(img.f32(a + 32 + k * 4) for k in range(3)))
        blob.pointer(places[img.u32(a + 44)] if img.u32(a + 44) else None)
        blob.pointer(places[img.u32(a + 48)] if img.u32(a + 48) else None)
    return places[address]


def main(argv):
    if '--color-only' in argv:
        argv = [a for a in argv if a != '--color-only']
        gjmodel.COLOR_ONLY = True
    module, where, pvm_name, out = argv[1], argv[2], argv[3], Path(argv[4])
    image, starts = rel.link(load_prs(module))
    img = gjmodel.Image(image, starts)
    section, offset = where.split(':')
    land = starts[int(section)] + int(offset, 16)
    count = struct.unpack('>h', struct.pack('>H', img.u16(land)))[0]
    drawn = struct.unpack('>h', struct.pack('>H', img.u16(land + 2)))[0]
    unk = struct.unpack('>h', struct.pack('>H', img.u16(land + 4)))[0]
    flags = img.u16(land + 8)
    clip = img.f32(land + 12)
    entries, texlist = img.u32(land + 16), img.u32(land + 28)
    blob = Blob()
    # texture names, then the texture list
    names = []
    if texlist:
        textures, number = img.u32(texlist), img.u32(texlist + 4)
        names = [gjland.c_string(img, img.u32(textures + i * 12)) for i in range(number)]
    if len(argv) > 5 and argv[5]:
        names += argv[5].split('+')
    strings = []
    for n in names + [pvm_name]:
        strings.append(blob.here())
        blob.data += n.encode('latin-1') + b'\0'
    blob.align(4)
    texnames = blob.here()
    for at in strings[:-1]:
        blob.pointer(at)
        blob.put('II', 0, 0)
    texlist_at = blob.here()
    blob.pointer(texnames if names else None)
    blob.put('I', len(names))
    # each drawn entry's tree
    rows = []
    for i in range(count):
        e = entries + i * 0x20
        eflags = img.u32(e + 28)
        center = [img.f32(e + k * 4) for k in range(3)]
        radius = img.f32(e + 12)
        if eflags & gjland.DRAWN:
            root = put_tree(blob, gjmodel.read_object(img, img.u32(e + 16)))
        else:
            # collision: a basic model, as the Dreamcast's lands keep it
            root = put_basic_tree(blob, img, img.u32(e + 16))
        rows.append((center, radius, root, img.u32(e + 24), eflags))
    blob.align(4)
    entries_at = blob.here()
    for center, radius, root, blocks, eflags in rows:
        blob.put('ffff', *center, radius)
        blob.pointer(root)
        blob.put('III', 0, blocks, eflags)
    table = blob.here()
    # Battle's own count of drawn entries, which lead: collision follows
    blob.put('hhhhhh', len(rows), drawn, unk, 0, flags, 0)
    blob.put('f', clip)
    blob.pointer(entries_at)
    blob.pointer(None)
    blob.pointer(strings[-1])
    blob.pointer(texlist_at)
    data = blob.bytes(table)
    if out.suffix.lower() == '.prs':
        raw = out.with_suffix('.ulb')
        raw.write_bytes(data)
        subprocess.run([str(PRSKIT), 'compress', str(raw), str(out)], check=True)
        raw.unlink()
    else:
        out.write_bytes(data)
    print(f'{out.name}: {len(rows)} entries, {len(names)} textures, {len(data)} bytes, '
          f'{len(blob.relocs)} pointers')


if __name__ == '__main__':
    main(sys.argv)
