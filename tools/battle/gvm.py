"""GameCube texture archives (GVM, from SA2 Battle / SA2 PC) to Dreamcast
ones (PVM), for the Ultimate Edition's Battle remakes (ULTIMATE.md).

    python3 -I tools/battle/gvm.py IN.gvm OUT.pvm [--png DIR]

IN may be PRS-compressed (build/prskit decompresses it first). Each GVR
becomes a square-twiddled PVR, as the Dreamcast disc's own Chao textures are:
RGB565 where the texture is opaque, ARGB1555 where its alpha is only on or
off, ARGB4444 otherwise. Names and global indices carry over; mipmaps are
dropped, as the Dreamcast Chao textures have none. A texture that is not
square is stored rectangle-twiddled (squares side by side).
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

PRSKIT = Path(__file__).resolve().parent.parent.parent / 'build' / 'prskit'


# ---- reading GVM / GVR ---------------------------------------------------

def read_gvm(data, keep=None):
    """[(id, name, gbix, rgba rows, width, height)] of a GVM's textures.
    keep, a range of indices, makes the others (and any this reader can't
    decode) 8 by 8 placeholders, so an archive keeps its ids"""
    if data[:4] != b'GVMH':
        raise ValueError('not a GVM')
    header = struct.unpack_from('<I', data, 4)[0]
    flags, count = struct.unpack_from('>HH', data, 8)
    # the entry flags (names 8, global index 1, ...) sit in the low byte, or
    # in the high one where the low is 0 (0x0F, 0x0109, 0x0509 all occur)
    flags = flags & 0xff if flags & 0xff else flags >> 8
    entry = 2 + (28 if flags & 8 else 0) + (2 if flags & 4 else 0) + \
        (2 if flags & 2 else 0) + (4 if flags & 1 else 0)
    names = []
    at = 12
    for _ in range(count):
        number = struct.unpack_from('>H', data, at)[0]
        name = data[at + 2:at + 30].split(b'\0', 1)[0].decode('latin-1') if flags & 8 else ''
        names.append((number, name))
        at += entry
    at = 8 + header
    out = []
    for number, name in names:
        gbix = 0
        if data[at:at + 4] in (b'GBIX', b'GCIX'):
            gbix = struct.unpack_from('>I', data, at + 8)[0]
            at += 8 + struct.unpack_from('<I', data, at + 4)[0]
        if data[at:at + 4] != b'GVRT':
            raise ValueError(f'texture {number} {name}: no GVRT at {at:#x}')
        size = struct.unpack_from('<I', data, at + 4)[0]
        if keep is not None and len(out) not in keep:
            pixels, width, height = [[(0, 0, 0, 0)] * 8 for _ in range(8)], 8, 8
        else:
            pixels, width, height = decode_gvr(data, at)
        out.append((number, name, gbix, pixels, width, height))
        at += 8 + size
    return out


def rgb565(v):
    return ((v >> 11 & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31, 255)


def rgb5a3(v):
    if v & 0x8000:
        return ((v >> 10 & 31) * 255 // 31, (v >> 5 & 31) * 255 // 31, (v & 31) * 255 // 31, 255)
    return ((v >> 8 & 15) * 17, (v >> 4 & 15) * 17, (v & 15) * 17, (v >> 12 & 7) * 255 // 7)


def ia8(v):
    return (v & 0xff, v & 0xff, v & 0xff, v >> 8)


# (block width, block height, bits per pixel) by GVR data format
BLOCKS = {0x0: (8, 8, 4), 0x1: (8, 4, 8), 0x2: (8, 4, 8), 0x3: (4, 4, 16), 0x4: (4, 4, 16),
          0x5: (4, 4, 16), 0x6: (4, 4, 32), 0x8: (8, 8, 4), 0x9: (8, 4, 8), 0xe: (8, 8, 4)}


def decode_gvr(data, at):
    flags_fmt = data[at + 10]
    palette_format, flags = flags_fmt >> 4, flags_fmt & 15
    fmt = data[at + 11]
    width, height = struct.unpack_from('>HH', data, at + 12)
    body = at + 16
    palette = None
    if fmt in (8, 9):
        if not flags & 8:
            raise ValueError('external palettes are not supported')
        entries = 16 if fmt == 8 else 256
        decode = {0: ia8, 1: rgb565, 2: rgb5a3}[palette_format]
        palette = [decode(v) for v in struct.unpack_from(f'>{entries}H', data, body)]
        body += entries * 2
    if fmt not in BLOCKS:
        raise ValueError(f'GVR data format {fmt:#x}')
    bw, bh, bpp = BLOCKS[fmt]
    px = [[(0, 0, 0, 0)] * width for _ in range(height)]
    p = body

    def put(x, y, c):
        if x < width and y < height:
            px[y][x] = c

    for by in range(0, height, bh):
        for bx in range(0, width, bw):
            if fmt == 0xe:  # CMPR: 2x2 DXT1 sub-blocks
                for sub in range(4):
                    sx, sy = bx + (sub & 1) * 4, by + (sub >> 1) * 4
                    c0, c1, bits = struct.unpack_from('>HHI', data, p)
                    p += 8
                    a, b = rgb565(c0), rgb565(c1)
                    if c0 > c1:
                        cs = [a, b, tuple((2 * a[i] + b[i]) // 3 for i in range(3)) + (255,),
                              tuple((a[i] + 2 * b[i]) // 3 for i in range(3)) + (255,)]
                    else:
                        cs = [a, b, tuple((a[i] + b[i]) // 2 for i in range(3)) + (255,), (0, 0, 0, 0)]
                    for i in range(16):
                        put(sx + (i & 3), sy + (i >> 2), cs[bits >> (30 - 2 * i) & 3])
                continue
            if fmt == 0x6:  # RGBA8: AR then GB, 32 bytes each
                ar = data[p:p + 32]
                gb = data[p + 32:p + 64]
                p += 64
                for i in range(16):
                    put(bx + (i & 3), by + (i >> 2),
                        (ar[2 * i + 1], gb[2 * i], gb[2 * i + 1], ar[2 * i]))
                continue
            for y in range(bh):
                for x in range(bw):
                    if bpp == 4:
                        byte = data[p + (y * bw + x) // 2]
                        v = byte >> 4 if x % 2 == 0 else byte & 15
                        c = palette[v] if fmt == 8 else (v * 17,) * 4
                    elif bpp == 8:
                        v = data[p + y * bw + x]
                        if fmt == 9:
                            c = palette[v]
                        elif fmt == 1:
                            c = (v,) * 4
                        else:  # IA4
                            c = ((v & 15) * 17,) * 3 + ((v >> 4) * 17,)
                    else:
                        v = struct.unpack_from('>H', data, p + (y * bw + x) * 2)[0]
                        c = {3: ia8, 4: rgb565, 5: rgb5a3}[fmt](v)
                    put(bx + x, by + y, c)
            p += bw * bh * bpp // 8
    return px, width, height


# ---- writing PVM / PVR ---------------------------------------------------

def twiddle(x, y):
    r = 0
    for i in range(11):
        r |= ((y >> i) & 1) << (2 * i) | ((x >> i) & 1) << (2 * i + 1)
    return r


ARGB1555, RGB565, ARGB4444 = 0, 1, 2


def pick_format(px):
    alphas = {c[3] for row in px for c in row}
    if alphas == {255}:
        return RGB565
    if alphas <= {0, 255}:
        return ARGB1555
    return ARGB4444


def pack(c, fmt):
    r, g, b, a = c
    if fmt == RGB565:
        return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3
    if fmt == ARGB1555:
        return (0x8000 if a >= 128 else 0) | (r >> 3) << 10 | (g >> 3) << 5 | b >> 3
    return (a >> 4) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | b >> 4


def encode_pvr(px, width, height, gbix):
    fmt = pick_format(px)
    side = min(width, height)
    if width & (width - 1) or height & (height - 1):
        raise ValueError(f'{width}x{height} is not a power of two')
    kind = 0x01 if width == height else 0x0d
    body = bytearray(width * height * 2)
    squares_across = width // side
    for y in range(height):
        for x in range(width):
            square = (y // side) * squares_across + x // side
            at = (square * side * side + twiddle(x % side, y % side)) * 2
            struct.pack_into('<H', body, at, pack(px[y][x], fmt))
    data = struct.pack('<BBHHH', fmt, kind, 0, width, height) + bytes(body)
    data += bytes(-len(data) % 32)  # the disc's own PVRs end on 32 bytes
    gbix_chunk = b'GBIX' + struct.pack('<II', 8, gbix) + bytes(4)
    return gbix_chunk + b'PVRT' + struct.pack('<I', len(data)) + data


def encode_pvr_vq(px, width, height, gbix, rounds=8):
    """a square texture as a VQ PVR (data type 3): a codebook of 256 entries
    of four texels (a 2 x 2 block, in twiddled order, in px's format), then
    a byte a block, the blocks twiddled; about 2 bits a texel, as the
    Dreamcast's own stage textures. the codebook is k-means over the
    blocks' colours"""
    import numpy as np
    fmt = pick_format(px)
    if width != height or width < 16:
        return encode_pvr(px, width, height, gbix)
    side = width // 2
    img = np.array(px, dtype=np.float32)  # height, width, 4
    # each block's texels in twiddled order: (0,0), (0,1), (1,0), (1,1)
    blocks = np.concatenate([img[0::2, 0::2], img[1::2, 0::2], img[0::2, 1::2], img[1::2, 1::2]],
                            axis=2).reshape(-1, 16)
    count = len(blocks)
    rng = np.random.default_rng(gbix)
    centers = blocks[rng.choice(count, size=min(256, count), replace=False)].copy()
    if len(centers) < 256:
        centers = np.concatenate([centers, np.repeat(centers[:1], 256 - len(centers), axis=0)])

    def assign(points):
        labels = np.empty(len(points), dtype=np.int32)
        cn = (centers * centers).sum(1)
        for at in range(0, len(points), 16384):
            chunk = points[at:at + 16384]
            labels[at:at + 16384] = np.argmin(cn[None, :] - 2.0 * chunk @ centers.T, axis=1)
        return labels

    for _ in range(rounds):
        labels = assign(blocks)
        sums = np.zeros_like(centers)
        np.add.at(sums, labels, blocks)
        counts = np.bincount(labels, minlength=256).astype(np.float32)
        used = counts > 0
        centers[used] = sums[used] / counts[used, None]
        # an empty entry takes the block worst served
        if not used.all():
            worst = np.argsort(((blocks - centers[labels]) ** 2).sum(1))[::-1]
            for k, entry in enumerate(np.nonzero(~used)[0]):
                centers[entry] = blocks[worst[k % len(worst)]]
    labels = assign(blocks)
    book = bytearray()
    for entry in np.clip(np.rint(centers), 0, 255).astype(int):
        for t in range(4):
            book += struct.pack('<H', pack(tuple(entry[t * 4:t * 4 + 4]), fmt))
    index = bytearray(side * side)
    grid = labels.reshape(side, side)  # [by][bx]
    for by in range(side):
        for bx in range(side):
            index[twiddle(bx, by)] = grid[by][bx]
    data = struct.pack('<BBHHH', fmt, 0x03, 0, width, height) + bytes(book) + bytes(index)
    data += bytes(-len(data) % 32)
    gbix_chunk = b'GBIX' + struct.pack('<II', 8, gbix) + bytes(4)
    return gbix_chunk + b'PVRT' + struct.pack('<I', len(data)) + data


# converted textures take global indices from here, an archive's 0x100 apart:
# the Dreamcast's own lie near 0x2c000, and the texture cache keys on them,
# so Battle's (often all 0) would otherwise fold into one texture
GBIX_BASE = 0x00b70000


def write_pvm(textures, archive=0, vq_from=0):
    """A PVM laid out as the Dreamcast disc's Chao PVMs are: flags 0x0109
    (names and global indices), each entry an id, a 28-byte name, a gbix.
    archive numbers the archive among those converted, for its indices."""
    # each entry's number is the texlist slot its texture loads to: kept
    # where the GVM's numbers are 0 to n-1, else the order they come in
    # (al_tex_stadium_obj's entries read as 0, 3, 12338, ...)
    numbers = sorted(t[0] for t in textures)
    renumber = numbers != list(range(len(textures)))
    textures = [(i if renumber else number, name, GBIX_BASE + archive * 0x100 + i, px, w, h)
                for i, (number, name, _gbix, px, w, h) in enumerate(textures)]
    entries = bytearray()
    for number, name, gbix, *_ in textures:
        entries += struct.pack('<H', number) + name.encode('latin-1')[:27].ljust(28, b'\0') + \
            struct.pack('<I', gbix)
    head = struct.pack('<HH', 0x0109, len(textures)) + entries
    head += bytes(-(len(head) + 8) % 16)
    out = bytearray(b'PVMH' + struct.pack('<I', len(head)) + head)
    for number, name, gbix, px, width, height in textures:
        if vq_from and width == height and width >= vq_from:
            out += encode_pvr_vq(px, width, height, gbix)
        else:
            out += encode_pvr(px, width, height, gbix)
    return bytes(out)


def load_prs(path):
    """path's bytes, decompressed first where they are PRS"""
    data = Path(path).read_bytes()
    if data[:4] in (b'GVMH', b'PVMH') or Path(path).suffix.lower() != '.prs':
        return data
    with tempfile.TemporaryDirectory() as scratch:
        out = Path(scratch) / 'out'
        subprocess.run([str(PRSKIT), 'decompress', str(path), str(out)], check=True)
        return out.read_bytes()


def main(argv):
    textures = read_gvm(load_prs(argv[1]))
    Path(argv[2]).write_bytes(write_pvm(textures))
    if '--png' in argv:
        from PIL import Image
        folder = Path(argv[argv.index('--png') + 1])
        folder.mkdir(parents=True, exist_ok=True)
        for number, name, gbix, px, width, height in textures:
            image = Image.new('RGBA', (width, height))
            image.putdata([c for row in px for c in row])
            image.save(folder / f'{number:03d}_{name or "tex"}.png')
    print(f'{argv[2]}: {len(textures)} textures')


if __name__ == '__main__':
    main(sys.argv)
