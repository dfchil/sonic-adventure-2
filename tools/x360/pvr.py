"""Dreamcast PVM/PVR textures decoded to PIL images: ARGB1555, RGB565 and
ARGB4444 in twiddled (1), twiddled with mipmaps (2), VQ (3, 4), rectangle
(9), rectangle twiddled (0xd) and small VQ (0x10, 0x11) data.

    python3 -I tools/x360/pvr.py FILE OUTDIR
"""
import os
import struct
import sys

from PIL import Image



def mip_skip(w):
    """halfwords before a 16-bit mipmapped texture's full level: three of
    padding, then every smaller level (Flycast's MipPoint)"""
    return (w * w - 1) // 3 + 3


def twiddle(x, y):
    r = b = 0
    while (1 << b) <= max(x, y):
        r |= ((y >> b) & 1) << (2 * b) | ((x >> b) & 1) << (2 * b + 1)
        b += 1
    return r


def colour(v, fmt):
    if fmt == 0:
        return ((v >> 10 & 31) * 255 // 31, (v >> 5 & 31) * 255 // 31, (v & 31) * 255 // 31,
                255 if v & 0x8000 else 0)
    if fmt == 1:
        return ((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31, 255)
    return ((v >> 8 & 15) * 17, (v >> 4 & 15) * 17, (v & 15) * 17, (v >> 12) * 17)


def decode(data):
    """a PVRT chunk's body (from its format byte) as an RGBA image"""
    fmt, kind = data[0], data[1]
    w, h = struct.unpack('<HH', data[4:8])
    p = data[8:]
    im = Image.new('RGBA', (w, h))
    px = im.load()
    if kind in (1, 2, 0xd):
        if kind == 2:
            p = p[mip_skip(w) * 2:]
        side = min(w, h)
        for y in range(h):
            for x in range(w):
                square = (y // side) * (w // side) + x // side if kind == 0xd else 0
                i = square * side * side + twiddle(x % side, y % side)
                px[x, y] = colour(struct.unpack_from('<H', p, i * 2)[0], fmt)
    elif kind == 9:
        for y in range(h):
            for x in range(w):
                px[x, y] = colour(struct.unpack_from('<H', p, (y * w + x) * 2)[0], fmt)
    elif kind in (3, 4, 0x10, 0x11):
        indices = (w // 2) * (h // 2)
        if kind in (4, 0x11):
            s, mips = w // 2, 1
            while s > 1:
                s //= 2
                mips += s * s
            indices += mips
        n = 256 if kind in (3, 4) else (len(p) - indices) // 8
        book = [[colour(struct.unpack_from('<H', p, (e * 4 + t) * 2)[0], fmt) for t in range(4)]
                for e in range(n)]
        index = p[n * 8:]
        if kind in (4, 0x11):
            index = index[indices - (w // 2) * (h // 2):]
        for y in range(0, h, 2):
            for x in range(0, w, 2):
                e = book[index[twiddle(x // 2, y // 2)]]
                px[x, y], px[x, y + 1], px[x + 1, y], px[x + 1, y + 1] = e
    else:
        raise ValueError(f'PVR data kind {kind:#x}')
    return im


def textures(data, only=None):
    """[(name, image)] of a PVM, or of one PVR; with only, that index's
    image alone is decoded (the others None)"""
    names = []
    if data[:4] == b'PVMH':
        size, flags, count = struct.unpack_from('<IHH', data, 4)
        entry = 2 + (28 if flags & 8 else 0) + (2 if flags & 4 else 0) + \
            (2 if flags & 2 else 0) + (4 if flags & 1 else 0)
        for i in range(count):
            e = data[12 + i * entry:12 + (i + 1) * entry]
            names.append(e[2:30].split(b'\0')[0].decode('latin1') if flags & 8 else str(i))
        at = 8 + size
    else:
        names, at = ['texture'], 0
    out = []
    for name in names:
        while data[at:at + 4] != b'PVRT':
            if data[at:at + 4] == b'GBIX':
                at += 8 + struct.unpack_from('<I', data, at + 4)[0]
            else:
                at += 1
        length = struct.unpack_from('<I', data, at + 4)[0]
        body = data[at + 8:at + 8 + length]
        out.append((name, decode(body) if only is None or only == len(out) else None))
        at += 8 + length
    return out


def main(argv):
    os.makedirs(argv[2], exist_ok=True)
    with open(argv[1], 'rb') as f:
        for i, (name, im) in enumerate(textures(f.read())):
            im.save(os.path.join(argv[2], f'{i:02d}_{name}.png'))
            print(i, name, im.size)


if __name__ == '__main__':
    main(sys.argv)
