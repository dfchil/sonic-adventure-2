"""The leaderboard's composed art (ULTIMATE.md, Leaderboards): the prompt
rows of the 360's menu_button sheets with the Dreamcast's own glyphs in
place of the Xbox ones, and the NAME column head in place of GAMERTAG."""
import colorsys

from PIL import Image

# leaderboard_font cells (u0, v0, u1, v1, advance), its 512x128 texels (the
# PC's table 0x8aea30)
FONT = {'X': (468, 52, 492, 76, 23)}
# menu_button rows: y0 = 10 + 60 * row, 46 tall, the glyph x 2 to 48
ROW_PITCH, GLYPH = 60, (2, 48)
ROWS = {'back': 9, 'filter': 11}  # 'B Back', 'X Change Filter'
# leaderboard_text cells: GAMERTAG (made NAME), RANK and TIME (its letters)
HEADER = (250, 140, 512, 177)
RANK = (0, 140, 200, 177)
TIME = (0, 179, 200, 216)
# the Dreamcast pad's X: yellow (A red, B blue, Y green)
PAD_YELLOW = (255, 204, 0)
DISC_BLUE = (17, 119, 221, 255)


def row_box(row):
    y0 = 10 + ROW_PITCH * row - 1
    return (GLYPH[0], y0, GLYPH[1], y0 + 47)


def glyph_b(b, size):
    return b.resize((size, size), Image.LANCZOS)


def glyph_x(b, font, size):
    """the B disc, its letter painted over with the disc's blue, turned to
    the pad's yellow (hue and saturation, each pixel's lightness kept), then
    the font's X"""
    g = b.copy()
    px = g.load()
    for y in range(8, 24):
        for x in range(9, 23):
            r, gg, bb, a = px[x, y]
            if a > 0 and r > 200 and gg > 200:
                px[x, y] = DISC_BLUE
    hue, _, sat = colorsys.rgb_to_hls(*(c / 255 for c in PAD_YELLOW))
    base_light = colorsys.rgb_to_hls(*(c / 255 for c in DISC_BLUE[:3]))[1]
    for y in range(g.height):
        for x in range(g.width):
            r, gg, bb, a = px[x, y]
            if a == 0:
                continue
            light = colorsys.rgb_to_hls(r / 255, gg / 255, bb / 255)[1]
            # the disc's lightness, moved so its base blue lands on the yellow's
            light = min(1.0, max(0.0, light - base_light + colorsys.rgb_to_hls(
                *(c / 255 for c in PAD_YELLOW))[1]))
            rgb = colorsys.hls_to_rgb(hue, light, sat)
            px[x, y] = tuple(round(c * 255) for c in rgb) + (a,)
    g = g.resize((size, size), Image.LANCZOS)
    u0, v0, u1, v1, _ = FONT['X']
    x = font.crop((u0, v0, u1, v1)).resize((size * 2 // 3, size * 2 // 3), Image.LANCZOS)
    g.alpha_composite(x, ((size - x.width) // 2, (size - x.height) // 2))
    return g


def put_glyph(sheet, row, glyph):
    box = row_box(row)
    sheet.paste((0, 0, 0, 0), box)
    sheet.alpha_composite(glyph, (box[0], box[1]))


def letters(sheet, box):
    """the head's letters as (x0, x1) in its box: split on the white fill (the
    outlines touch), cut halfway between letters"""
    cell = sheet.crop(box)
    px = cell.load()
    filled = [any(px[x, y][3] > 200 and min(px[x, y][:3]) > 180 for y in range(cell.height))
              for x in range(cell.width)]
    runs, start = [], None
    for x, f in enumerate(filled + [False]):
        if f and start is None:
            start = x
        elif not f and start is not None:
            runs.append([start, x])
            start = None
    if not runs:
        return cell, []
    edges = [max(0, runs[0][0] - 3)]
    for left, right in zip(runs, runs[1:]):
        edges.append((left[1] + right[0]) // 2)
    edges.append(min(cell.width, runs[-1][1] + 3))
    return cell, list(zip(edges, edges[1:]))


def name_cell(text, english):
    """NAME in GAMERTAG's place: N and A of RANK, M and E of TIME, the
    English sheet's own heads in the same font, so the outline, fill and
    baseline are the neighbours' (GAMERTAG's own letters touch, fill and
    all)"""
    sheet = text.copy()
    rank, rank_runs = letters(english, RANK)
    time_, time_runs = letters(english, TIME)
    if len(rank_runs) != 4 or len(time_runs) != 4:
        raise ValueError(f'RANK {len(rank_runs)} letters, TIME {len(time_runs)}')
    sheet.paste((0, 0, 0, 0), HEADER)
    parts = [(rank, rank_runs[2]), (rank, rank_runs[1]), (time_, time_runs[2]), (time_, time_runs[3])]
    x = HEADER[0] + 3
    for cell, (x0, x1) in parts:
        sheet.alpha_composite(cell.crop((x0, 0, x1, cell.height)), (x, HEADER[1]))
        x += x1 - x0
    return sheet
