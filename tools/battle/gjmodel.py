"""GameCube Ninja models (Battle's GJ format) to Dreamcast chunk models, as
the port's own model sources take them (ULTIMATE.md, step 2).

    python3 -I tools/battle/gjmodel.py MODULE.prs SECTION:OFFSET NAME OUTDIR

reads the NJS_OBJECT tree at SECTION:OFFSET of the module (a Battle REL,
PRS or not; ChaoMain's .data is section 5) and writes, for each node, the
.inc files the port's model C includes (modules/chao/ball_models.c):
NAME_node_N_vertices.inc (the chunk vertex list, Sint32 words),
NAME_node_N_polygons.inc (the chunk polygon list, Sint16 words),
NAME_node_N_model.inc (NJS_CNK_MODEL) and NAME_node_N.inc (NJS_CNK_OBJECT),
plus NAME.c, the declarations in the tree's order. The root is NAME.

Conversion: each corner's position, normal and colour indices make one
chunk vertex (deduplicated); UVs stay per corner in the strips, in the
chunk's UVN scale (GC's Sint16 at 1/256, the same). GC triangle strips
keep their order; triangles and fans become three-index strips. Materials:
diffuse/ambient colours, texture id with clamp/flip from the tile mode,
blend factors (GX and Ninja number them alike) and strip flags.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rel  # noqa: E402
from gvm import load_prs  # noqa: E402


class Image:
    def __init__(self, data, starts):
        self.data = data
        self.starts = starts

    def at(self, address):
        return address - rel.BASE

    def u8(self, a):
        return self.data[self.at(a)]

    def u16(self, a):
        return struct.unpack_from('>H', self.data, self.at(a))[0]

    def s16(self, a):
        return struct.unpack_from('>h', self.data, self.at(a))[0]

    def u32(self, a):
        return struct.unpack_from('>I', self.data, self.at(a))[0]

    def s32(self, a):
        return struct.unpack_from('>i', self.data, self.at(a))[0]

    def f32(self, a):
        return struct.unpack_from('>f', self.data, self.at(a))[0]

    def valid(self, a):
        return rel.BASE <= a < rel.BASE + len(self.data)


# ---- reading GJ ---------------------------------------------------------

POSITION, NORMAL, COLOR0, TEX0 = 1, 2, 3, 5


def read_vertex_sets(img, address):
    sets = {}
    while img.u8(address) != 0xff:
        attribute = img.u8(address)
        count = img.u16(address + 2)
        structure = img.u32(address + 4)
        data = img.u32(address + 8)
        kind, dtype = structure & 15, structure >> 4 & 15
        items = []
        for i in range(count):
            if attribute in (POSITION, NORMAL):
                items.append(tuple(img.f32(data + i * 12 + k * 4) for k in range(3)))
            elif attribute == COLOR0:
                if dtype == 10:  # RGBA8
                    items.append(tuple(img.u8(data + i * 4 + k) for k in range(4)))
                else:
                    raise ValueError(f'colour data type {dtype}')
            elif attribute == TEX0:
                items.append((img.s16(data + i * 4), img.s16(data + i * 4 + 2)))
        sets[attribute] = items
        address += 16
    return sets


def read_mesh(img, address, state):
    params, count, prims, size = img.u32(address), img.u32(address + 4), \
        img.u32(address + 8), img.u32(address + 12)
    for i in range(count):
        kind = img.u8(params + i * 8)
        data = img.u32(params + i * 8 + 4)
        state[kind] = data
    flags = state.get(1, 0)  # IndexAttributeFlags
    sizes = []
    for has, wide, attribute in ((0x8, 0x4, POSITION), (0x20, 0x10, NORMAL),
                                 (0x80, 0x40, COLOR0), (0x800, 0x400, TEX0)):
        if flags & has:
            sizes.append((attribute, 2 if flags & wide else 1))
    primitives = []
    at = prims
    end = prims + size
    while at < end:
        kind = img.u8(at)
        if kind == 0:
            break
        n = img.u16(at + 1)
        at += 3
        corners = []
        for _ in range(n):
            corner = {}
            for attribute, width in sizes:
                corner[attribute] = img.u16(at) if width == 2 else img.u8(at)
                at += width
            corners.append(corner)
        primitives.append((kind, corners))
    return dict(state), primitives


def read_attach(img, address):
    vertices = img.u32(address)
    opaque, translucent = img.u32(address + 8), img.u32(address + 12)
    n_opaque, n_trans = img.u16(address + 16), img.u16(address + 18)
    center = tuple(img.f32(address + 20 + k * 4) for k in range(3))
    radius = img.f32(address + 32)
    sets = read_vertex_sets(img, vertices) if vertices else {}
    meshes = []
    state = {}
    for base, n, alpha in ((opaque, n_opaque, False), (translucent, n_trans, True)):
        for i in range(n):
            params, prims = read_mesh(img, base + i * 16, state)
            meshes.append((params, prims, alpha))
    return sets, meshes, center, radius


def is_gj(img, model):
    """a GJ attach's first pointer leads to vertex sets (position first:
    attribute 1, struct size 12); a chunk attach's to a vertex chunk list"""
    vertices = img.u32(model)
    return bool(vertices) and img.valid(vertices) and img.u8(vertices) == 1 and \
        img.u8(vertices + 1) == 12


# a chunk model's texture ids less this, where they reach it: Battle's hats
# name AL_BODY's 69 to 95, which ship alone as 0 to 26
TEX_OFFSET = 0
# or an explicit map of texture ids, old to new (it wins over TEX_OFFSET)
TEX_MAP = {}
# where a model's vertices carry colours and no normals (Battle's lands,
# lit by their colours alone), write them as NJD_CV_D8 (4 words: the point
# and the colour) in place of NJD_CV_VN_D8 with a made-up normal (7)
COLOR_ONLY = False


def read_chunk_attach(img, address):
    """a chunk model stored big-endian: its vertex list as 32-bit words and
    polygon list as 16-bit words, each chunk copied whole"""
    vlist, plist = img.u32(address), img.u32(address + 4)
    center = tuple(img.f32(address + 8 + k * 4) for k in range(3))
    radius = img.f32(address + 20)
    words = []
    at = vlist
    while vlist:
        head = img.u32(at)
        words.append(head)
        if head & 0xff == 0xff:
            break
        size = head >> 16
        words += [img.u32(at + 4 + i * 4) for i in range(size)]
        at += 4 + size * 4
    shorts = []
    at = plist
    while plist:
        head = img.u16(at)
        kind = head & 0xff
        shorts.append(head)
        at += 2
        if kind == 0xff:
            break
        if kind == 0 or 1 <= kind <= 7:
            continue
        if kind in (8, 9):
            tiny = img.u16(at)
            if TEX_MAP and (tiny & 0x1fff) in TEX_MAP:
                tiny = (tiny & ~0x1fff) | TEX_MAP[tiny & 0x1fff]
            elif TEX_OFFSET and (tiny & 0x1fff) >= TEX_OFFSET:
                tiny = (tiny & ~0x1fff) | ((tiny & 0x1fff) - TEX_OFFSET)
            shorts.append(tiny)
            at += 2
            continue
        size = img.u16(at)
        body = [img.u16(at + 2 + i * 2) for i in range(size)]
        if 16 <= kind <= 31:
            # colours are 32-bit: stored big-endian, the high half first
            body = [x for i in range(0, len(body) - 1, 2) for x in (body[i + 1], body[i])] + \
                (body[-1:] if len(body) % 2 else [])
        shorts += [size] + body
        at += 2 + size * 2
    signed = [struct.unpack('<i', struct.pack('<I', w))[0] for w in words]
    polys = [struct.unpack('<h', struct.pack('<H', h))[0] for h in shorts]
    return ('chunk', signed, polys, center, radius)


def read_object(img, address):
    flags = img.u32(address)
    model = img.u32(address + 4)
    pos = tuple(img.f32(address + 8 + k * 4) for k in range(3))
    ang = tuple(img.s32(address + 20 + k * 4) for k in range(3))
    scl = tuple(img.f32(address + 32 + k * 4) for k in range(3))
    child, sibling = img.u32(address + 44), img.u32(address + 48)
    if model:
        model = read_attach(img, model) if is_gj(img, model) else read_chunk_attach(img, model)
    return {'flags': flags, 'model': model or None,
            'pos': pos, 'ang': ang, 'scl': scl,
            'child': read_object(img, child) if child else None,
            'sibling': read_object(img, sibling) if sibling else None}


# ---- writing chunk ------------------------------------------------------

def f2i(v):
    return struct.unpack('<i', struct.pack('<f', v))[0]


def triangles_to_strips(kind, corners):
    if kind == 0x98:  # strip
        return [corners]
    if kind == 0x90:
        return [corners[i:i + 3] for i in range(0, len(corners) - 2, 3)]
    if kind == 0xa0:  # fan
        return [[corners[0], corners[i], corners[i + 1]] for i in range(1, len(corners) - 1)]
    return []


def chunk_model(model):
    if model[0] == 'chunk':
        return model[1:]
    sets, meshes, center, radius = model
    positions = sets.get(POSITION, [])
    normals = sets.get(NORMAL)
    colors = sets.get(COLOR0)
    uvs = sets.get(TEX0)
    vertex_index = {}
    vertices = []
    polygons = []
    for params, prims, alpha in meshes:
        # material: diffuse (5) and ambient (6) colours, as ARGB
        diffuse = params.get(5)
        if diffuse is not None:
            r, g, b, a = diffuse >> 24, diffuse >> 16 & 255, diffuse >> 8 & 255, diffuse & 255
            argb = a << 24 | r << 16 | g << 8 | b
            blend = params.get(4)
            src = (blend >> 11 & 7) if blend is not None else 4
            dst = (blend >> 8 & 7) if blend is not None else 5
            header = 17 | (dst | src << 3) << 8  # Material_Diffuse, blend in flags
            if len(polygons) % 2:
                polygons.append(0)  # a null chunk: the colours lie on 4 bytes
            polygons += [header, 2, argb & 0xffff, argb >> 16 & 0xffff]
        texture = params.get(8)
        if texture is not None:
            tid, tile = texture & 0xffff, texture >> 16
            flags = 0
            if not tile & 0x1 and not tile & 0x2:
                flags |= 0x10  # clamp V
            if not tile & 0x4 and not tile & 0x8:
                flags |= 0x20  # clamp U
            if tile & 0x2:
                flags |= 0x40
            if tile & 0x8:
                flags |= 0x80
            polygons += [8 | flags << 8, (tid & 0x1fff) | 1 << 14]
        strip_flags = 0
        fst = params.get(2)
        if fst is not None:
            for gc, nj in ((1, 1), (2, 2), (4, 4), (0x20, 8), (0x80, 0x10)):
                if fst & gc:
                    strip_flags |= nj
        if alpha:
            strip_flags |= 8
        strips = []
        for kind, corners in prims:
            strips += triangles_to_strips(kind, corners)
        has_uv = uvs is not None and any(TEX0 in c for s in strips for c in s)
        body = []
        for strip in strips:
            if len(strip) < 3:
                continue
            body.append(len(strip))
            for corner in strip:
                key = (corner.get(POSITION), corner.get(NORMAL), corner.get(COLOR0))
                if key not in vertex_index:
                    vertex_index[key] = len(vertices)
                    vertices.append(key)
                body.append(vertex_index[key])
                if has_uv:
                    u, v = uvs[corner[TEX0]]
                    body += [u, v]
        if not body:
            continue
        kind = 65 if has_uv else 64  # Strip_UVN or Strip
        count = sum(1 for _ in strips if len(_) >= 3)
        polygons += [kind | strip_flags << 8, len(body) + 1, count] + body
    polygons.append(255)
    # vertex chunk: VN (41) or VN with diffuse (42), or D8 (35) under
    # COLOR_ONLY for a model with colours and no normals
    with_color = colors is not None and any(k[2] is not None for k in vertices)
    color_only = COLOR_ONLY and with_color and normals is None
    kind = 35 if color_only else 42 if with_color else 41
    per = 4 if color_only else 7 if with_color else 6
    words = [kind | ((len(vertices) * per + 1) << 16), len(vertices) << 16]
    for p, n, c in vertices:
        x, y, z = positions[p]
        words += [f2i(x), f2i(y), f2i(z)]
        if not color_only:
            nx, ny, nz = normals[n] if normals and n is not None else (0.0, 1.0, 0.0)
            words += [f2i(nx), f2i(ny), f2i(nz)]
        if with_color:
            r, g, b, a = colors[c] if c is not None else (255, 255, 255, 255)
            words.append(struct.unpack('<i', struct.pack('<I', a << 24 | r << 16 | g << 8 | b))[0])
    words.append(255)
    polygons = [struct.unpack('<h', struct.pack('<H', v & 0xffff))[0] for v in polygons]
    return words, polygons, center, radius


def fmt(v):
    return f'{v!r}F'.replace('e', 'e').replace('inf', 'HUGE_VAL')


def write(obj, name, out):
    nodes = []

    def walk(o):
        nodes.append(o)
        if o['child']:
            walk(o['child'])
        if o['sibling']:
            walk(o['sibling'])

    walk(obj)
    names = {id(o): (name if i == 0 else f'{name}_node_{i}') for i, o in enumerate(nodes)}
    out.mkdir(parents=True, exist_ok=True)
    decls = []
    for o in reversed(nodes):
        n = names[id(o)]
        model = 'NULL'
        if o['model']:
            words, polys, center, radius = chunk_model(o['model'])
            (out / f'{n}_vertices.inc').write_text(wrap(words))
            (out / f'{n}_polygons.inc').write_text(wrap(polys))
            (out / f'{n}_model.inc').write_text(
                f'    {n}_vertices, {n}_polygons, {{{", ".join(fmt(v) for v in center)}}},\n'
                f'    {fmt(radius)}\n')
            decls += [f'static Sint32 {n}_vertices[{len(words)}] __attribute__((aligned(4))) = {{\n#include "{n}_vertices.inc"\n}};',
                      f'static Sint16 {n}_polygons[{len(polys)}] __attribute__((aligned(4))) = {{\n#include "{n}_polygons.inc"\n}};',
                      f'static NJS_CNK_MODEL {n}_model = {{\n#include "{n}_model.inc"\n}};']
            model = f'&{n}_model'
        child = f'&{names[id(o["child"])]}' if o['child'] else '0'
        sibling = f'&{names[id(o["sibling"])]}' if o['sibling'] else '0'
        (out / f'{n}.inc').write_text(
            f'    {o["flags"]}, {model}, {{{", ".join(fmt(v) for v in o["pos"])}}}, '
            f'{{{", ".join(str(v) for v in o["ang"])}}}, {{{", ".join(fmt(v) for v in o["scl"])}}}, '
            f'{child}, {sibling}\n')
        storage = '' if o is obj else 'static '
        decls.append(f'{storage}NJS_CNK_OBJECT {n} = {{\n#include "{n}.inc"\n}};')
    (out / f'{name}.c').write_text('\n'.join(decls) + '\n')
    return nodes


def wrap(values):
    lines = []
    for i in range(0, len(values), 8):
        lines.append('    ' + ', '.join(str(v) for v in values[i:i + 8]) + ',')
    return '\n'.join(lines).rstrip(',') + '\n'


def load_object(module_path, where):
    data = load_prs(module_path)
    image, starts = rel.link(data)
    section, offset = where.split(':')
    img = Image(image, starts)
    return read_object(img, starts[int(section)] + int(offset, 16))


def main(argv):
    obj = load_object(argv[1], argv[2])
    nodes = write(obj, argv[3], Path(argv[4]))
    models = sum(1 for n in nodes if n['model'])
    print(f'{argv[3]}: {len(nodes)} nodes, {models} with models')


if __name__ == '__main__':
    main(sys.argv)
