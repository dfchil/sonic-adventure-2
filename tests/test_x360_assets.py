"""The 360 leaderboard art tools (tools/x360): the PVR decoder, the .pak
reader, the composites and the STFS reader, on synthetic inputs; and, where
the owner's 360 files are on this machine, assets.py's whole run."""

import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'tools/x360'))
sys.path.insert(0, str(ROOT / 'tools/battle'))
import composite  # noqa: E402
import gvm  # noqa: E402
import pak  # noqa: E402
import pvr  # noqa: E402
import stfs  # noqa: E402

X360_SOC = Path.home() / '.local/state/sa2-ultimate/x360_soc'
DC_DISC = ROOT / 'build/dc/disc'


def pvrt(fmt, kind, w, h, body):
    """a PVRT chunk with body after its 8-byte head"""
    data = struct.pack('<BBHHH', fmt, kind, 0, w, h) + body
    return b'PVRT' + struct.pack('<I', len(data)) + data


def halfwords(values):
    return b''.join(struct.pack('<H', v) for v in values)


def grid(w, h, colour):
    """rows of RGBA, colour(x, y) each"""
    return [[colour(x, y) for x in range(w)] for y in range(h)]


def image_rows(im):
    return [[im.getpixel((x, y)) for x in range(im.width)] for y in range(im.height)]


class PvrTest(unittest.TestCase):
    def test_twiddle_interleaves_y_low(self):
        self.assertEqual([pvr.twiddle(x, y) for x, y in ((0, 0), (0, 1), (1, 0), (1, 1), (2, 0), (0, 2), (3, 3))],
                         [0, 1, 2, 3, 8, 4, 15])
        # the writer's twiddle agrees
        for x in range(16):
            for y in range(16):
                self.assertEqual(pvr.twiddle(x, y), gvm.twiddle(x, y))

    def test_colours(self):
        self.assertEqual(pvr.colour(0xffff, 0), (255, 255, 255, 255))
        self.assertEqual(pvr.colour(0x7c00, 0), (255, 0, 0, 0))
        self.assertEqual(pvr.colour(0x07e0, 1), (0, 255, 0, 255))
        self.assertEqual(pvr.colour(0x001f, 1), (0, 0, 255, 255))
        self.assertEqual(pvr.colour(0x8f21, 2), (255, 34, 17, 136))

    def test_rectangle_and_twiddled(self):
        values = list(range(0xf000, 0xf000 + 8))  # ARGB4444, 4 x 2
        im = pvr.decode(pvrt(2, 9, 4, 2, halfwords(values))[8:])
        self.assertEqual(im.size, (4, 2))
        self.assertEqual(im.getpixel((3, 1)), pvr.colour(values[7], 2))
        # 4 x 4 twiddled: texel (x, y) at twiddle(x, y)
        body = bytearray(32)
        struct.pack_into('<H', body, pvr.twiddle(2, 1) * 2, 0xf00f)
        im = pvr.decode(pvrt(2, 1, 4, 4, bytes(body))[8:])
        self.assertEqual(im.getpixel((2, 1)), (0, 0, 255, 255))
        self.assertEqual(im.getpixel((1, 2)), (0, 0, 0, 0))

    def test_mipmaps_are_skipped(self):
        # kind 2 (16-bit twiddled, mipmapped): 3 halfwords then the 1x1
        # level, the 2x2, then the full 4x4: (w * w - 1) / 3 + 3 = 8
        # halfwords before it (Flycast's MipPoint)
        body = halfwords([0x1234] * 8 + [0xffff] * 16)
        im = pvr.decode(pvrt(2, 2, 4, 4, body)[8:])
        self.assertEqual({im.getpixel((x, y)) for x in range(4) for y in range(4)}, {(255, 255, 255, 255)})

    def test_pvm_round_trip_square_rectangle_and_vq(self):
        square = grid(8, 8, lambda x, y: (x * 34, y * 34, 255 - x * 17, 255 if (x + y) % 2 else 0))
        wide = grid(16, 8, lambda x, y: (x * 17, 0, y * 34, 255))
        # 2 x 2 blocks of four colours in ARGB4444: VQ keeps them exactly
        blocks = [(255, 0, 0, 136), (0, 255, 0, 255), (0, 0, 255, 17), (255, 255, 255, 255)]
        vq = grid(16, 16, lambda x, y: blocks[(x // 2 + y // 2) % 4])
        data = gvm.write_pvm([(0, 'square', 0, square, 8, 8), (1, 'wide', 0, wide, 16, 8),
                              (2, 'vq', 0, vq, 16, 16)], 0xC0, 16)
        out = pvr.textures(data)
        self.assertEqual([name for name, _ in out], ['square', 'wide', 'vq'])
        # each texel back as its format holds it: the layout, not the depth
        held = lambda rows, fmt: [[pvr.colour(gvm.pack(c, fmt), fmt) for c in row] for row in rows]
        self.assertEqual(image_rows(out[0][1]), held(square, gvm.ARGB1555))
        self.assertEqual(image_rows(out[1][1]), held(wide, gvm.RGB565))  # a rectangle twiddled (0xd)
        second = data.index(b'PVRT', data.index(b'PVRT') + 4)  # wide's chunk
        self.assertEqual(data[second + 9], 0x0d)
        self.assertEqual(image_rows(out[2][1]), vq)
        # only: the others are not decoded
        self.assertEqual([im is None for _, im in pvr.textures(data, 1)], [True, False, True])

    def test_a_lone_pvr_and_small_vq(self):
        # small VQ (0x10): a codebook of n entries, n from the size left
        book = halfwords([0xf00f] * 4 + [0xff00] * 4)
        index = bytes([0, 1, 0, 1])  # 4 x 4: 2 x 2 blocks, twiddled
        chunk = pvrt(2, 0x10, 4, 4, book + index)
        gbix = b'GBIX' + struct.pack('<II', 8, 7) + bytes(4)
        ((name, im),) = pvr.textures(gbix + chunk)
        self.assertEqual(name, 'texture')
        # blocks (x, y) in twiddled order: (0,0) e0, (0,1) e1, (1,0) e0, (1,1) e1
        self.assertEqual(im.getpixel((0, 0)), (0, 0, 255, 255))
        self.assertEqual(im.getpixel((1, 3)), (255, 0, 0, 255))  # block (0, 1)
        self.assertEqual(im.getpixel((3, 0)), (0, 0, 255, 255))  # block (1, 0)
        self.assertEqual(im.getpixel((3, 3)), (255, 0, 0, 255))  # block (1, 1)

    def test_an_unknown_kind_is_refused(self):
        with self.assertRaises(ValueError):
            pvr.decode(pvrt(2, 0x7f, 4, 4, bytes(32))[8:])


def make_pak(files):
    """a .pak of [(path, bytes)]"""
    out = bytearray(b'\x01pak') + bytes(0x39 - 4) + struct.pack('<I', len(files))
    for path, data in files:
        source = ('C:\\src\\' + path).encode('latin1')
        name = path.encode('latin1')
        out += struct.pack('<I', len(source)) + source + struct.pack('<I', len(name)) + name
        out += struct.pack('<II', len(data), len(data))
    for _, data in files:
        out += data
    return bytes(out)


class PakTest(unittest.TestCase):
    def test_entries(self):
        data = make_pak([('sheets\\leaderboard_bg.png', b'PNG1'), ('font.png', b''), ('x.bin', bytes(range(9)))])
        self.assertEqual(pak.entries(data), [('leaderboard_bg.png', b'PNG1'), ('font.png', b''),
                                             ('x.bin', bytes(range(9)))])
        self.assertEqual(pak.entries(make_pak([])), [])

    def test_not_a_pak(self):
        with self.assertRaises(ValueError):
            pak.entries(b'\x02pak' + bytes(0x40))

    def test_main_extracts(self):
        with tempfile.TemporaryDirectory() as scratch:
            src = Path(scratch, 'a.pak')
            src.write_bytes(make_pak([('dir\\one.png', b'abc')]))
            pak.main(['pak.py', str(src), str(Path(scratch, 'out'))])
            self.assertEqual(Path(scratch, 'out/one.png').read_bytes(), b'abc')


def disc(size=32):
    """a B-like prompt: a blue disc with a white letter block"""
    im = Image.new('RGBA', (size, size))
    for y in range(size):
        for x in range(size):
            if (x - 15.5) ** 2 + (y - 15.5) ** 2 < 15 ** 2:
                im.putpixel((x, y), (255, 255, 255, 255) if 11 <= x < 21 and 10 <= y < 22 else composite.DISC_BLUE)
    return im


def font_sheet():
    im = Image.new('RGBA', (512, 128))
    u0, v0, u1, v1, _ = composite.FONT['X']
    im.paste((10, 10, 10, 255), (u0, v0, u1, v1))
    return im


def heads_sheet(rank_letters=4, time_letters=4):
    """a text sheet with white letter blocks in RANK and TIME, 1 texel of
    dark outline between, and GAMERTAG's box filled"""
    im = Image.new('RGBA', (512, 256))
    for box, count in ((composite.RANK, rank_letters), (composite.TIME, time_letters)):
        for i in range(count):
            x0 = box[0] + 4 + i * 20
            im.paste((0, 0, 0, 255), (x0 - 1, box[1] + 4, x0 + 15, box[1] + 30))
            im.paste((255, 255, 255, 255), (x0, box[1] + 5, x0 + 14, box[1] + 29))
    im.paste((200, 0, 0, 255), composite.HEADER)
    return im


class CompositeTest(unittest.TestCase):
    def test_row_box(self):
        self.assertEqual(composite.row_box(9), (2, 549, 48, 596))
        self.assertEqual(composite.row_box(11)[1] - composite.row_box(9)[1], 2 * composite.ROW_PITCH)

    def test_glyph_b_and_put_glyph(self):
        g = composite.glyph_b(disc(), 46)
        self.assertEqual(g.size, (46, 46))
        sheet = Image.new('RGBA', (512, 1024), (9, 9, 9, 255))
        composite.put_glyph(sheet, 9, g)
        box = composite.row_box(9)
        self.assertEqual(sheet.getpixel((box[0], box[1])), (0, 0, 0, 0))  # cleared, the disc's corner
        self.assertEqual(sheet.getpixel((box[0] + 23, box[1] + 23))[3], 255)
        self.assertEqual(sheet.getpixel((box[2] + 1, box[1] + 5)), (9, 9, 9, 255))  # beside it untouched

    def test_glyph_x_is_yellow_with_the_fonts_x(self):
        g = composite.glyph_x(disc(), font_sheet(), 48)
        self.assertEqual(g.size, (48, 48))
        self.assertEqual(g.getpixel((0, 0))[3], 0)
        r, gg, b, a = g.getpixel((24, 6))  # the disc, above the X
        self.assertEqual(a, 255)
        self.assertGreater(min(r, gg), 200)
        self.assertLess(b, 80)
        self.assertLess(max(g.getpixel((24, 24))[:3]), 40)  # the font's dark X over the centre

    def test_letters_splits_on_the_fill(self):
        cell, runs = composite.letters(heads_sheet(), composite.RANK)
        self.assertEqual(cell.size, (200, 37))
        self.assertEqual(len(runs), 4)
        self.assertEqual(runs[0][0], 1)  # 3 before the first fill
        self.assertEqual([b - a for a, b in runs[1:3]], [20, 20])  # cut halfway between
        self.assertEqual(composite.letters(Image.new('RGBA', (512, 256)), composite.RANK)[1], [])

    def test_name_cell(self):
        english = heads_sheet()
        text = composite.name_cell(english, english)
        self.assertEqual(english.getpixel(composite.HEADER[:2]), (200, 0, 0, 255))  # the input kept
        x0, y0, x1, y1 = composite.HEADER
        found = {text.getpixel((x, y)) for x in range(x0, x1) for y in range(y0, y1)}
        self.assertNotIn((200, 0, 0, 255), found)
        self.assertIn((255, 255, 255, 255), found)
        # four letters, 20 + 20 + 20 + the last's (to its fill + 3) wide, from x0 + 3
        self.assertEqual(text.getpixel((x0 + 2, y0 + 10))[3], 0)
        self.assertEqual(text.getpixel((x0 + 3 + 60 + 6, y0 + 10)), (255, 255, 255, 255))
        with self.assertRaises(ValueError):
            composite.name_cell(english, heads_sheet(rank_letters=3))


def make_stfs(path, files, shift):
    """an STFS package of files [(name, bytes, contiguous, [blocks])] under
    gd/SOC, its file table in block 0; flags bit 0 set where shift is 0"""
    base = 0x1000
    blocks = {}
    table = bytearray(0x1000)

    def entry(i, name, flags, start, parent, size):
        e = bytearray(0x40)
        e[:len(name)] = name.encode('latin1')
        e[0x28] = len(name) | flags
        e[0x2f:0x32] = start.to_bytes(3, 'little')
        e[0x32:0x34] = struct.pack('>h', parent)
        e[0x34:0x38] = struct.pack('>I', size)
        table[i * 0x40:(i + 1) * 0x40] = e

    entry(0, 'gd', 0x80, 0, -1, 0)
    entry(1, 'SOC', 0x80, 0, 0, 0)
    hashes = bytearray(0x1000)
    for i, (name, data, contiguous, chain) in enumerate(files):
        entry(2 + i, name, 0x40 if contiguous else 0, chain[0], 1, len(data))
        for k, n in enumerate(chain):
            blocks[n] = data[k * 0x1000:(k + 1) * 0x1000]
            nxt = chain[k + 1] if k + 1 < len(chain) else 0xffffff
            hashes[n * 0x18 + 0x15:n * 0x18 + 0x18] = nxt.to_bytes(3, 'big')
    blocks[0] = bytes(table)
    hashes[0x15:0x18] = (0xffffff).to_bytes(3, 'big')
    head = bytearray(base)
    head[0x340:0x344] = struct.pack('>I', 0x0a00)  # rounds up to base
    volume = bytes((0x24, 0, 0 if shift else 1)) + struct.pack('<H', 1) + (0).to_bytes(3, 'little')
    head[0x379:0x379 + len(volume)] = volume
    # hash block 0 at base, data block n (< 0xAA) after 1 << shift tables
    out = bytearray(base + ((max(blocks) + 1 + (1 << shift)) << 12))
    out[:base] = head
    out[base:base + 0x1000] = hashes
    for n, data in blocks.items():
        at = base + ((n + (1 << shift)) << 12)
        out[at:at + len(data)] = data
    Path(path).write_bytes(bytes(out))


class StfsTest(unittest.TestCase):
    def check(self, shift):
        a = bytes(i * 7 % 251 for i in range(5000))
        b = bytes(i * 13 % 253 for i in range(0x1800))
        with tempfile.TemporaryDirectory() as scratch:
            path = Path(scratch, 'package')
            # b's blocks out of order: only the hash table's chain finds them
            make_stfs(path, [('a.pak', a, True, [1, 2]), ('b.bin', b, False, [4, 3])], shift)
            package = stfs.Package(path)
            try:
                files = package.files()
                self.assertEqual([p for p, _ in files], ['gd/SOC/a.pak', 'gd/SOC/b.bin'])
                self.assertEqual(package.read(files[0][1]), a)
                self.assertEqual(package.read(files[1][1]), b)
            finally:
                package.close()
            stfs.main(['stfs.py', str(path), str(Path(scratch, 'out')), r'b\.bin$'])
            self.assertEqual(Path(scratch, 'out/gd/SOC/b.bin').read_bytes(), b)
            self.assertFalse(Path(scratch, 'out/gd/SOC/a.pak').exists())

    def test_one_hash_table_a_level(self):
        self.check(0)

    def test_two_hash_tables_a_level(self):
        self.check(1)

    def test_block_map_past_the_first_hash_table(self):
        with tempfile.TemporaryDirectory() as scratch:
            path = Path(scratch, 'package')
            make_stfs(path, [], 0)
            package = stfs.Package(path)
            try:
                # 0xAA blocks a level-0 table: block 0xAA follows two more
                # tables (level 1, then level 0's second)
                self.assertEqual(package._block(0), 0x1000 + (1 << 12))
                self.assertEqual(package._block(0xa9), 0x1000 + (0xaa << 12))
                self.assertEqual(package._block(0xaa), 0x1000 + (0xad << 12))
            finally:
                package.close()


@unittest.skipUnless(X360_SOC.is_dir(), f'no {X360_SOC}')
class AssetsRunTest(unittest.TestCase):
    """assets.py over the owner's 360 sheets and the built Dreamcast disc"""

    def test_cells(self):
        missing = [p for p in (ROOT / 'build/prskit', ROOT / 'build/gdi') if not p.exists()]
        if missing or not list(DC_DISC.glob('*.gdi')):
            self.skipTest(f'needs {", ".join(map(str, missing)) or DC_DISC / "*.gdi"}')
        with tempfile.TemporaryDirectory(prefix='x360-assets-') as out:
            run = subprocess.run([sys.executable, '-I', str(ROOT / 'tools/x360/assets.py'), str(X360_SOC),
                                  str(DC_DISC), out], capture_output=True, text=True,
                                 env=dict(os.environ, TMPDIR=os.environ.get('TMPDIR', '/tmp')))
            self.assertEqual(run.returncode, 0, run.stderr)
            sonic2 = Path(out, 'SONIC2')
            names = ['LB_UI.PRS'] + [f'LB_TEXT_{c}.PRS' for c in 'JEFSG'] + ['LB_CELLS.BIN']
            for name in names:
                self.assertGreater((sonic2 / name).stat().st_size, 0, name)
            table = (sonic2 / 'LB_CELLS.BIN').read_bytes()
            (count,) = struct.unpack_from('<H', table)
            self.assertEqual(count, 57)
            self.assertEqual(len(table), 2 + 57 * 10)
            # texture sizes: UI 0 panel, 1 parts 512x128, 2 font; TEXT the
            # text's 512 pages, then messages 512, then prompts 256x64
            cells = [struct.unpack_from('<BBHHHH', table, 2 + 10 * i) for i in range(count)]
            self.assertEqual([c[0] for c in cells], [0] * 4 + [1] * 53)
            text = [c[1] for c in cells[4:50]]
            pages = max(text) + 1
            self.assertEqual(set(text), set(range(pages)))
            self.assertEqual([c[1] for c in cells[:4]], [1] * 4)
            self.assertEqual([c[1] for c in cells[50:]], [pages] * 5 + [pages + 1] * 2)
            sizes = {(0, 1): (512, 128), (1, pages + 1): (256, 64)}
            sizes.update({(1, page): (512, 512) for page in range(pages + 1)})
            for pvm, texture, u0, v0, u1, v1 in cells:
                w, h = sizes[pvm, texture]
                self.assertTrue(0 <= u0 < u1 <= w and 0 <= v0 < v1 <= h, (pvm, texture, u0, v0, u1, v1))
            self.assertEqual(len(Path(out, 'files.txt').read_text().splitlines()), len(names))


if __name__ == '__main__':
    unittest.main()
