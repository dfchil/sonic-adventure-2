"""The leaderboard's Dreamcast files from the owner's Xbox 360 package
(ULTIMATE.md, Leaderboards; never committed):

    python3 -I tools/x360/assets.py X360 DC_DISC_DIR OUT_DIR [BLOB]

X360 is the package's .rar, its STFS file, or a directory holding
leaderboards.pak and menuButton0.pak to menuButton4.pak (gd/SOC). The
Dreamcast disc (DC_DISC_DIR's .gdi) gives the HUD's B glyph (CONSOLE.PRS
texture 13, actionw02). Writes OUT_DIR/SONIC2/LB_UI.PRS, LB_TEXT_<J|E|F|S|G>.PRS
and LB_CELLS.BIN, and OUT_DIR/files.txt for tools/disc_add.py, which lists
BLOB (the leaderboard's code, LBOARD.PRS) where given.

Cells are made at the PC's draw size (2/3 of the 360's texels), so they draw
1:1. LB_CELLS.BIN: u16 count, then count x {u8 pvm (0 UI, 1 TEXT), u8
texture, u16 u0, v0, u1, v1} texels, little-endian.
"""
import io
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(REPO / 'tools/battle'))
import composite  # noqa: E402
import gvm  # noqa: E402
import pak  # noqa: E402
import pvr  # noqa: E402
import stfs  # noqa: E402

SCALE = 2 / 3  # the PC draws every leaderboard cell at 0.667 of its texels
# Dreamcast text_language: menu_button_N and the 360's sheet letter
LANGUAGES = {'j': 0, 'e': 1, 'f': 2, 's': 3, 'g': 4}
ARCHIVE = 0xC0  # gvm.write_pvm archive numbers 0xC0 on (Battle's run from 0)
PAKS = ['leaderboards.pak'] + [f'menuButton{n}.pak' for n in range(5)]
RAR_MEMBER = 'Sonic Adventure 2/58411202/000D0000/525E7BB1E72A2DB99AB79281BA24938048198FAD58'
TEXT_SOURCES = [(0, 6, 633, 62), (0, 103, 200, 139), (0, 63, 200, 99), (257, 63, 512, 99),
                (257, 103, 512, 139), (0, 140, 200, 177), (250, 140, 512, 177), (0, 179, 200, 216),
                (254, 179, 512, 216)]
BOARDS = [(0, 220 + 40 * i, 512, 260 + 40 * i) for i in range(20)] + \
         [(512, 60 + 40 * i, 1024, 100 + 40 * i) for i in range(17)]
MESSAGES = [(0, 0, 272, 34), (0, 34, 1024, 102), (0, 102, 1024, 170), (0, 170, 1024, 238),
            (0, 238, 1024, 306)]
PARTS = [(10, 20, 42, 57), (648, 20, 680, 57), (48, 12, 643, 65), (10, 510, 770, 543)]
PANEL = (10, 80, 828, 500)
CELLS = 57


class Packer:
    """shelf packing, cells in order, a texel apart"""

    def __init__(self, w, h):
        self.w, self.h, self.x, self.y, self.row = w, h, 0, 0, 0
        self.image = Image.new('RGBA', (w, h))

    def put(self, im):
        if self.x + im.width > self.w:
            self.x, self.y, self.row = 0, self.y + self.row + 1, 0
        if self.y + im.height > self.h:
            raise ValueError('sheet full')
        at = (self.x, self.y)
        self.image.alpha_composite(im, at)
        self.x += im.width + 1
        self.row = max(self.row, im.height)
        return at + (at[0] + im.width, at[1] + im.height)


class Pages:
    """Packer over as many square pages as the cells take: a cell is (page,
    u0, v0, u1, v1). The Dreamcast's VRAM is fragmented by the menus' and
    stages' textures, so the text is kept to 512 x 512 VQ pages (66 KB each)
    and never one 1024 x 1024 (258 KB in one block), which fails to load"""

    def __init__(self, side):
        self.side, self.pages = side, [Packer(side, side)]

    def put(self, im):
        try:
            return (len(self.pages) - 1,) + self.pages[-1].put(im)
        except ValueError:
            self.pages.append(Packer(self.side, self.side))
            return (len(self.pages) - 1,) + self.pages[-1].put(im)


def scaled(sheet, box, s=SCALE):
    im = sheet.crop(box)
    return im.resize((max(1, round(im.width * s)), max(1, round(im.height * s))), Image.LANCZOS)


def pixels(im):
    return [[im.getpixel((x, y)) for x in range(im.width)] for y in range(im.height)]


def prs(data, scratch, name):
    raw = scratch / name
    raw.write_bytes(data)
    out = scratch / (name + '.prs')
    subprocess.run([str(REPO / 'build/prskit'), 'compress', str(raw), str(out)], check=True)
    return out.read_bytes()


def find_paks(x360, scratch):
    """{name: bytes} of the six .pak files"""
    x360 = Path(x360)
    if x360.is_dir():
        found = {}
        for name in PAKS:
            hits = sorted(x360.rglob(name))
            if not hits:
                raise SystemExit(f'{x360}: no {name}')
            found[name] = hits[0].read_bytes()
        return found
    package = x360
    if x360.suffix.lower() == '.rar':
        # the package alone, about 2.5 GB: on disk beside OUT_DIR, removed after
        subprocess.run(['7z', 'e', '-y', f'-o{scratch}', str(x360), RAR_MEMBER], check=True,
                       stdout=subprocess.DEVNULL)
        package = scratch / Path(RAR_MEMBER).name
    reader = stfs.Package(package)
    try:
        found = {}
        for path, entry in reader.files():
            name = path.split('/')[-1]
            if path.startswith('gd/SOC/') and name in PAKS:
                found[name] = reader.read(entry)
    finally:
        reader.close()
        if package != x360:
            package.unlink()
    missing = [n for n in PAKS if n not in found]
    if missing:
        raise SystemExit(f'{x360}: no {", ".join(missing)}')
    return found


def sheets(paks):
    """{file name: image} of the paks' PNGs"""
    out = {}
    for data in paks.values():
        for name, body in pak.entries(data):
            if name.lower().endswith('.png'):
                out[name] = Image.open(io.BytesIO(body)).convert('RGBA')
    return out


def b_glyph(disc, scratch):
    """the HUD's B (CONSOLE.PRS texture 13, actionw02) from the disc"""
    gdi = sorted(Path(disc).glob('*.gdi'))
    if not gdi:
        raise SystemExit(f'{disc}: no .gdi')
    subprocess.run([str(REPO / 'build/gdi'), 'extract', str(gdi[0]), str(scratch / 'dc'),
                    'SONIC2/CONSOLE.PRS'], check=True, stdout=subprocess.DEVNULL)
    plain = scratch / 'console.pvm'
    subprocess.run([str(REPO / 'build/prskit'), 'decompress', str(scratch / 'dc/SONIC2/CONSOLE.PRS'),
                    str(plain)], check=True, stdout=subprocess.DEVNULL)
    return pvr.textures(plain.read_bytes(), 13)[13][1]


def build(art, glyph, out, scratch):
    """the five PVMs and the cell table, from the sheets: [file names]"""
    cells, written = [], []
    bg, font = art['leaderboard_bg.png'], art['leaderboard_font.png']
    panel = scaled(bg, PANEL).resize((512, 512), Image.LANCZOS)  # drawn back at 545.6 x 280.1
    parts = Packer(512, 128)
    cells += [(0, 1) + parts.put(scaled(bg, b)) for b in PARTS]
    small_font = font.resize((256, 64), Image.LANCZOS)  # drawn at 0.5336: half is about 1:1
    ui = gvm.write_pvm([(0, 'lb_panel', 0, pixels(panel), 512, 512),
                        (1, 'lb_parts', 0, pixels(parts.image), 512, 128),
                        (2, 'lb_font', 0, pixels(small_font), 256, 64)], ARCHIVE, 512)
    (out / 'SONIC2/LB_UI.PRS').write_bytes(prs(ui, scratch, 'ui'))
    written.append('LB_UI.PRS')
    english = art['leaderboard_text_e.png']
    english_pages = None
    # English first: every language's cells take its places
    for letter, n in sorted(LANGUAGES.items(), key=lambda item: item[0] != 'e'):
        text = composite.name_cell(art[f'leaderboard_text_{letter}.png'], english)
        message = art[f'leaderboard_message_{letter}.png']
        buttons = art[f'menu_button_{n}.png'].copy()
        composite.put_glyph(buttons, composite.ROWS['back'], composite.glyph_b(glyph, 46))
        composite.put_glyph(buttons, composite.ROWS['filter'], composite.glyph_x(glyph, font, 46))
        sheet = Pages(512)
        text_cells = [sheet.put(scaled(text, b)) for b in TEXT_SOURCES + BOARDS]
        pages = len(sheet.pages)
        messages = Packer(512, 512)
        message_cells = [messages.put(scaled(message, b, 0.5)) for b in MESSAGES]
        prompts = Packer(256, 64)
        prompt_cells = []
        for row in (composite.ROWS['back'], composite.ROWS['filter']):
            box = composite.row_box(row)
            prompt_cells.append(prompts.put(scaled(buttons, (box[0], box[1], 512, box[3]), 0.5)
                                            .crop((0, 0, 256, 24))))
        if letter != 'e' and pages != english_pages:
            raise SystemExit(f'{letter}: {pages} text pages, English has {english_pages}')
        english_pages = pages
        pvm = gvm.write_pvm([(i, f'lb_text{i}_{letter}', 0, pixels(page.image), 512, 512)
                             for i, page in enumerate(sheet.pages)] +
                            [(pages, f'lb_msg_{letter}', 0, pixels(messages.image), 512, 512),
                             (pages + 1, f'lb_prompt_{letter}', 0, pixels(prompts.image), 256, 64)],
                            ARCHIVE + 1 + n, 512)
        name = f'LB_TEXT_{letter.upper()}.PRS'
        (out / 'SONIC2' / name).write_bytes(prs(pvm, scratch, letter))
        written.append(name)
        if letter == 'e':
            # every language's sheets take the English one's places
            cells += [(1,) + c for c in text_cells]
            cells += [(1, pages) + c for c in message_cells]
            cells += [(1, pages + 1) + c for c in prompt_cells]
            buttons.crop((0, composite.row_box(9)[1], 512, composite.row_box(12)[1])).save(
                out / 'preview_prompts_e.png')
            text.crop((0, 140, 512, 216)).save(out / 'preview_heads_e.png')
    if len(cells) != CELLS:
        raise SystemExit(f'{len(cells)} cells, not {CELLS}')
    table = struct.pack('<H', len(cells)) + b''.join(struct.pack('<BBHHHH', *c) for c in cells)
    (out / 'SONIC2/LB_CELLS.BIN').write_bytes(table)
    written.append('LB_CELLS.BIN')
    return written


def main(argv):
    x360, disc, out = argv[1], argv[2], Path(argv[3])
    blob = Path(argv[4]) if len(argv) > 4 else None
    (out / 'SONIC2').mkdir(parents=True, exist_ok=True)
    scratch = Path(tempfile.mkdtemp(prefix='x360-', dir=out))
    try:
        art = sheets(find_paks(x360, scratch))
        written = build(art, b_glyph(disc, scratch), out, scratch)
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
    lines = [f'SONIC2/{name}={out / "SONIC2" / name}' for name in written]
    if blob is not None:
        shutil.copyfile(blob, out / 'SONIC2/LBOARD.PRS')
        lines.append(f'SONIC2/LBOARD.PRS={out / "SONIC2/LBOARD.PRS"}')
    (out / 'files.txt').write_text('\n'.join(lines) + '\n')
    print(f'{len(written)} leaderboard files in {out}')


if __name__ == '__main__':
    main(sys.argv)
