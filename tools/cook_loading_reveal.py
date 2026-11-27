#!/usr/bin/env python3
"""Race loading screen (src/loading_screen.cpp, the course reveal): the coming course on the top screen
(Retro Rewind's logo, the cup medallion and cup, the course name, its Standings map drawn by a small gold
pen along the enemy route) and on the lower screen the cup's courses with the coming one in the course
info box's gold frame, or in Time Trials the track's records. Everything is made from what the port
already cooks from the player's disc and Retro Rewind download: the Standings silhouettes and colours
(cook_race_standings.py), the course info box's frame art and medallion ring (cook_rr_hud.py), the race
font, the menus' and Retro Rewind's cup icons, the lower screen's character faces, the KMP routes and
start lines, Retro Rewind's name colours (its configs' BMG escapes) and its logo (rr_logo.py).

The game composes the screens on the CPU straight into the framebuffers while the race loads, so the files
hold plain pixels (premultiplied) and small tables; nothing is built at load time.

Writes sd-card/3ds/mkw-3ds/loading/reveal/ (packed into menu.pak):
- art.bin: the logo and its place; the frame's long edges as periodic strips (4 samples per screen px
  over one border loop period); its short edges per phase; the medallion's ring at 64 and 128 px.
- medal-NNN.bin (emblem NNN, cook_rr_hud.py's numbering: 0-9 the retail cups, 10 + k Retro Rewind's
  cup k): the cup's icon, sized for its medallion (64 px; battle cups 128 px).
- faces.bin: the 24 character faces at 24 px.
- font-SS.bin: the race font at scale SS/100 (the footer line, the record times), printable ASCII.
- cup-NNN.bin (emblem NNN): the cup's name and its courses' names as pictures with their colour runs.
- course-NNN.bin (catalog course NNN): colour, cup, slot, its name as a picture with its colour runs;
  races also the map: its pixels in the order the pen reveals them and the pen's path
  (tools/loading_reveal.cjs: CommonJS, so the converters stage, which watches tools/*.mjs, does not take it as a converter).
Formats: see write_image, art_file, font_file and course_file below (little endian).
"""
import argparse
import concurrent.futures
import json
import math
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
ROOT = TOOLS.parent

# Layout shared with src/loading_screen.cpp (screen px).
LOGO = (14, 9, 212)          # the logo's place and width (Retro Rewind's; the port's own when absent: LOGO_FALLBACK)
LOGO_FALLBACK = (12, 6, 132)
MEDAL = (64, 128)            # a race cup's medallion, a battle cup's
ICON_SHARE = (.6, .66)       # a retail cup icon's share of its medallion, any other's
NAME_SCALE, NAME_MIN, NAME_WIDTH = .82, .46, 206   # the course name: one line, stepping down to fit
TWO_SCALE, NAME_LAST, TWO_PITCH = .62, .40, .92   # a two-line name: its largest scale, its smallest, line pitch (cells)
CUP_SCALE = .42
ROW_SCALE, ROW_MIN, ROW_SPACING, ROW_WIDTH = .40, .30, .4, 290
FONTS = ((30, .3), (44, .4))  # runtime fonts: the footer line, the record times (scale x 100, spacing)
FACE = 24
SS = 4                       # supersampling of the course pictures' lettering
SIL_X, SIL_Y = 150, 22       # the Standings silhouette texture's place on the lower screen (cook_race_standings.py)
MAP_X = 226                  # the silhouette texture's place on the top screen (loading_screen.cpp MapX, MapY 4)
VIS_W, VIS_H = 400 - 226, 222 - 4   # its part on the screen above the bottom edge (EdgeY 222)
NAME_X, ARENA_MEDAL_LEFT = 13, 308 - 64
RETAIL_CUP_NAMES = ['Mushroom Cup', 'Flower Cup', 'Star Cup', 'Special Cup', 'Shell Cup', 'Banana Cup', 'Leaf Cup',
                    'Lightning Cup', 'Wii Stages', 'Retro Stages']
RUNTIME_CHARS = ''.join(chr(c) for c in range(32, 127))


def le(fmt, *values):
    return struct.pack('<' + fmt, *values)


def premultiplied(image):
    a = np.asarray(image.convert('RGBA'), np.float32)
    a[..., :3] *= a[..., 3:] / 255
    return np.clip(a + .5, 0, 255).astype(np.uint8)


def write_image(pixels, cap=(0, 0)):
    """An image block: u16 w, h, u8 channels (4 premultiplied RGBA, 2 premultiplied grey + alpha), u8 0,
    i16 cap top, cap bottom (lettering: the capitals' rows from the top, 1/16 px), then rows top first."""
    h, w, c = pixels.shape
    return le('HHBBhh', w, h, c, 0, round(cap[0] * 16), round(cap[1] * 16)) + np.ascontiguousarray(pixels).tobytes()


# ---------------------------------------------------------------- lettering

class Font:
    """The race font (kart_kanji_font): white fill, black edge; grey = the fill's share."""

    def __init__(self, root, chars):
        from cook_race_flow import font_glyphs
        self.info, self.glyphs = font_glyphs(root / 'assets/race-ui/Font/kart_kanji_font.brfnt', chars, preserve_ink='1')
        self.cell = self.info['cellH']
        h = np.asarray(self.glyphs['H']['image'].convert('RGBA'))[..., 3]
        rows = np.nonzero(h.max(axis=1) > 64)[0]
        self.cap = (int(rows.min()), int(rows.max()) + 1)   # the capitals' rows in the cell

    def glyph(self, c):
        return self.glyphs.get(c) or self.glyphs['?']

    def width(self, text, s, sp):
        return sum(self.glyph(c)['advance'] * s + sp for c in text)

    def picture(self, text, s, sp):
        """The text at scale s (spacing sp px after each glyph) as premultiplied grey + alpha, with the
        capitals' rows and the pen's place (picture px) before each character. Drawn at SS x and reduced,
        so glyphs sit at fractional places."""
        k = s * SS
        h = math.ceil(self.cell * s) + 2
        w = math.ceil(self.width(text, s, sp) + 4)
        big = Image.new('RGBA', (w * SS, h * SS))
        pen, pens = 1.0, []
        for c in text:
            pens.append(pen)
            g = self.glyph(c)
            a = np.asarray(g['image'].convert('RGBA')).copy()
            a[..., 1] = a[..., 2] = a[..., 0]
            if g['width'] and a[..., 3].any():
                im = Image.fromarray(a, 'RGBA').convert('RGBa')
                im = im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.Resampling.LANCZOS).convert('RGBA')
                big.alpha_composite(im, (max(0, round((pen + g['left'] * s) * SS)), SS))
            pen += g['advance'] * s + sp
        pens.append(pen)
        small = np.asarray(big.convert('RGBa').reduce(SS))
        grey = np.stack([small[..., 0], small[..., 3]], -1)
        return grey, (1 + self.cap[0] * s, 1 + self.cap[1] * s), pens

    def runtime(self, s, chars):
        """font-SS.bin: u16 cell px, i16 cap top, cap bottom (1/16 px), u16 glyphs; per glyph u16 code,
        i8 dx (its picture from the pen), u8 w, u16 advance (1/16 px), u32 offset; then the pictures
        (w x cell px, premultiplied grey + alpha)."""
        px = round(self.cell * s)
        table, data = b'', b''
        for c in sorted(set(chars)):
            g = self.glyph(c)
            adv = round(g['advance'] * s * 16)
            a = np.asarray(g['image'].convert('RGBA')).copy()
            if not g['width'] or not a[..., 3].any():
                table += le('HbBHI', ord(c), 0, 0, adv, len(data)); continue
            a[..., 1] = a[..., 2] = a[..., 0]
            x0 = g['left'] * s
            dx = math.floor(x0)
            w = math.ceil(x0 + g['width'] * s) - dx
            big = Image.new('RGBA', (round(w / s) + 2, self.cell))
            big.alpha_composite(Image.fromarray(a, 'RGBA'), (round((x0 - dx) / s), 0))
            im = big.convert('RGBa').resize((w, px), Image.Resampling.LANCZOS, box=(0, 0, w / s, self.cell))
            q = np.asarray(im)
            table += le('HbBHI', ord(c), dx, w, adv, len(data))
            data += np.ascontiguousarray(np.stack([q[..., 0], q[..., 3]], -1)).tobytes()
        k = px / self.cell
        return le('HhhH', px, round(self.cap[0] * k * 16), round(self.cap[1] * k * 16), len(set(chars))) + table + data


def text_colours(root):
    """bmgTextColour (include/mkw/text_colour.hpp): BMG colour escape index -> (r, g, b), None for 0 (the
    text's own colours); any other index white."""
    text = (root / 'include/mkw/text_colour.hpp').read_text(encoding='utf-8')
    table = {}
    for cases, value in re.findall(r'((?:case 0x[0-9a-fA-F]+:)+)return (0x[0-9a-fA-F]+|0)u?;', text):
        v = int(value, 16) if value != '0' else 0
        for c in re.findall(r'case (0x[0-9a-fA-F]+):', cases):
            table[int(c, 16)] = None if v == 0 else (v >> 24 & 255, v >> 16 & 255, v >> 8 & 255)
    return lambda i: table.get(i, (255, 255, 255))


# ---------------------------------------------------------------- art

def fly_rects(root):
    """The course info box's art rectangles and loop constants (include/mkw/rr_hud_assets.hpp)."""
    text = (root / 'include/mkw/rr_hud_assets.hpp').read_text(encoding='utf-8')
    rects = {name: tuple(int(v) for v in re.search(r'\b' + name + r'\{(\d+),(\d+),(\d+),(\d+)\}', text).groups())
             for name in ('RrFlyTop', 'RrFlyBottom', 'RrFlySide', 'RrFlyLine')}
    period = float(re.search(r'RrFlyPeriod=([\d.]+)f', text)[1])
    start = float(re.search(r'RrFlyStripStart=([\d.]+)f', text)[1])
    phases = int(re.search(r'RrFlyPhases=(\d+)', text)[1])
    return rects, period, start, phases


def strip(art, rect, period):
    """One long edge over one loop period, 4 samples per box px (bilinear, as the box draws it)."""
    x0, y0, w, h = rect
    per = (w - 2) / period
    n = math.ceil(period * 4)
    out = np.zeros((h, n, 4), np.float32)
    for k in range(n):
        f = x0 + 1 + (k / 4 + .5) * per - .5
        i = int(math.floor(f)); t = f - i
        i0, i1 = max(x0, min(x0 + w - 1, i)), max(x0, min(x0 + w - 1, i + 1))
        out[:, k] = art[y0:y0 + h, i0] * (1 - t) + art[y0:y0 + h, i1] * t
    return np.clip(out + .5, 0, 255).astype(np.uint8)


def source_logo(root):
    """Retro Rewind's logo from the player's download (tools/rr_logo.py), else the port's; its place."""
    import rr_logo
    title = root / 'data/retro-rewind/ui-extra/Title_U.szs'
    if title.is_file():
        return rr_logo.logo(title), LOGO
    return Image.open(root / 'tools/release/artwork/logo.png').convert('RGBA'), LOGO_FALLBACK


def art_file(root):
    """art.bin: u32 "MKRA", f32 period, f32 strip start, u16 phases, u16 0, i16 logo x, y; the logo
    (RGBA); the top, line and bottom strips (RGBA, n = ceil(4 x period) samples wide); the short edges:
    per phase, left then right (RGBA 4 x 34); the medallion ring at 64 and 128 px (RGBA)."""
    import cook_rr_hud as fly
    logo, (lx, ly, lw) = source_logo(root)
    logo = logo.crop(logo.getbbox())
    logo = logo.convert('RGBa').resize((lw, round(lw * logo.height / logo.width)), Image.Resampling.LANCZOS).convert('RGBA')
    rects, period, start, phases = fly_rects(root)
    art = premultiplied(Image.open(root / 'build/rr-hud/textures/rr_hud_flyinfo_art.png')).astype(np.float32)
    data = b'MKRA' + le('ffHHhh', period, start, phases, 0, lx, ly) + write_image(premultiplied(logo))
    for name in ('RrFlyTop', 'RrFlyLine', 'RrFlyBottom'):
        data += write_image(strip(art, rects[name], period))
    sx, sy, sw, sh = rects['RrFlySide']
    for k in range(phases):
        x, y = sx + (k % 15) * 10, sy + (k // 15) * (sh + 2)
        for right in (0, 5):
            data += write_image(art[y:y + sh, x + right:x + right + sw].astype(np.uint8))
    for size in MEDAL:
        data += write_image(premultiplied(fly.fly_ring(size)))
    return data, logo.size


def emblem_source(root, emblem):
    """An emblem's icon (cook_rr_hud.py fly_emblems' numbering)."""
    import cook_rr_hud as fly
    import rr_menu_assets
    if emblem < len(fly.FLY_CUP_ICONS):
        return root / 'assets/menu-ui/MenuSingle/button/timg' / fly.FLY_CUP_ICONS[emblem]
    rr = rr_menu_assets.ui_assets() if root == ROOT else root / 'assets/menu-ui/UIAssets'
    return Path(rr) / 'button/timg' / f'icon_{emblem - len(fly.FLY_CUP_ICONS):03d}.tpl'


def medal_file(root, emblem, size):
    """medal-NNN.bin: the cup icon at its share of the medallion (no farther out than the ring's dark plate:
    a square icon's corners), premultiplied RGBA; the game centres it in the ring."""
    from cook_race_items import decode_tpl
    icon = decode_tpl(emblem_source(root, emblem)).convert('RGBA')
    icon = icon.crop(icon.getbbox())
    a = np.asarray(icon)[..., 3]
    ys, xs = np.nonzero(a > 32)
    reach = np.hypot(xs + .5 - icon.width / 2, ys + .5 - icon.height / 2).max()
    share = ICON_SHARE[0] if emblem < 8 else ICON_SHARE[1]
    fit = min(size * share / max(icon.size), .92 * size * 13.2 / 36 / reach)
    icon = icon.convert('RGBa').resize((max(1, round(icon.width * fit)), max(1, round(icon.height * fit))), Image.Resampling.LANCZOS).convert('RGBA')
    return write_image(premultiplied(icon))


def faces_file(root):
    """faces.bin: the lower screen's 24 character faces (retail character id order), RGBA 24 x 24 each."""
    text = (root / 'include/mkw/race_map_assets.hpp').read_text(encoding='utf-8')
    ui = text.split('inline constexpr RaceMapAtlas RaceMapUi{')[1].split('};')[0]
    nums = [int(x) for x in re.findall(r'-?\d+', ui.split('{256,256},', 1)[1])]
    atlas = Image.open(root / 'build/race-map/textures/race_bottom_ui_256.png').convert('RGBA')
    data = b''
    for i in range(24):
        x, y, w, h = nums[4 * i:4 * i + 4]
        face = atlas.crop((x, y, x + w, y + h)).convert('RGBa').resize((FACE, FACE), Image.Resampling.LANCZOS).convert('RGBA')
        data += write_image(premultiplied(face))
    return data


# ---------------------------------------------------------------- one course

def main_loop(groups, budget=200000):
    """The enemy route's groups the pen follows: the loop through group 0 (back to it along ENPH next
    links) with the most route points, the first links preferred on a tie (a retail course: its links[0]
    loop, kept when it holds at least 3/4 of the most points). Retro Rewind tracks branch more, and some
    first links close a short side loop (Pandora Palace: a group linked to itself) that a links[0] walk
    takes for the lap. Without a loop through group 0 (or past the search budget), the walk along
    unvisited links from group 0."""
    links = [[n for n in nxt if n != 0xFF and n < len(groups)] for _, _, nxt in groups]
    size = [count for _, count, _ in groups]
    best, steps = (0, []), 0
    stack = [(0, [0], size[0], 0)]
    while stack and steps < budget:
        g, path, points, k = stack.pop()
        steps += 1
        if k < len(links[g]):
            stack.append((g, path, points, k + 1))
            n = links[g][k]
            if n == 0:
                if points > best[0]:
                    best = (points, path)
            elif n not in path:
                stack.append((n, path + [n], points + size[n], 0))
    # The links[0] walk when it is a lap itself (no shorter than 3/4 of the longest).
    first, g = [], 0
    while g not in first:
        first.append(g)
        if not links[g]:
            break
        g = links[g][0]
    if g == 0 and 4 * sum(size[n] for n in first) >= 3 * best[0]:
        return first
    if best[1]:
        return best[1]
    order, g = [], 0
    while g not in order:
        order.append(g)
        free = [n for n in links[g] if n not in order]
        if not free:
            break
        g = free[0]
    return order


def route_points(folder, affine):
    """The closed enemy route (ENPT along the ENPH next links) in silhouette texture px."""
    from cook_race_standings import enpt, enph
    pts, groups = enpt(folder / 'course.kmp'), enph(folder / 'course.kmp')
    if not pts or not groups:
        return []
    order = []
    for g in main_loop(groups):
        first, count, _ = groups[g]
        order += range(first, first + count)
    a, b, c, d, e, f = affine
    return [(a * pts[i][0] + b * pts[i][2] + e - SIL_X, c * pts[i][0] + d * pts[i][2] + f - SIL_Y) for i in order]


def checker(affine, start):
    """The start line as the Standings draws it (KMP checkpoint 0, the road's middle 13 px, two rows of
    2.6 px cells in a black frame), as an RGBA layer over the silhouette texture."""
    a, b, c, d, e, f = affine
    (lx, lz), (rx, rz) = start
    ax, ay = a * lx + b * lz + e - SIL_X, c * lx + d * lz + f - SIL_Y
    bx, by = a * rx + b * rz + e - SIL_X, c * rx + d * rz + f - SIL_Y
    l = math.hypot(bx - ax, by - ay)
    k = 8
    layer = Image.new('RGBA', (256 * k, 256 * k))
    if l < 1:
        return np.zeros((256, 256, 4), np.uint8)
    ux, uy = (bx - ax) / l, (by - ay) / l
    nx, ny = -uy, ux
    mx, my = (ax + bx) / 2, (ay + by) / 2
    half = min(l / 2, 6.5)
    draw = ImageDraw.Draw(layer)

    def cell(s0, s1, o0, o1, colour):
        pts = [(mx + ux * s + nx * o, my + uy * s + ny * o) for s, o in ((s0, o0), (s1, o0), (s1, o1), (s0, o1))]
        draw.polygon([(x * k, y * k) for x, y in pts], fill=colour)
    cell(-half - 1, half + 1, -3.6, 3.6, (0, 0, 0, 255))
    n = max(3, int(2 * half / 2.6))
    for i in range(min(n, 10)):
        for row in range(2):
            cell(-half + 2 * half * i / n, -half + 2 * half * (i + 1) / n, (row - 1) * 2.6, row * 2.6,
                 (24, 24, 24, 255) if (i + row) % 2 else (255, 255, 255, 255))
    return np.asarray(layer.convert('RGBa').reduce(k).convert('RGBA'))


def reveal(job):
    """The map block of one race course: its pixels by reveal order and the pen's path. A route that does
    not lie along its map (smaller than half the map's size: SW2 Peach Beach's enemy route is a seventh of
    its Standings map) gets no pen: the whole map is the rest, which then fades in from the pen's start."""
    root, index, key, affine, start, work = job
    folder = root / 'assets/courses' / key
    sil = np.asarray(Image.open(root / f'build/race-standings/textures/race_map_{index:02d}_standings.png').convert('RGBA')).astype(np.float32)
    # The Standings' grey: 250 at the screen's top to 216 at its bottom (race_bottom_screen.cpp), blue + 4.
    rows = 22 + np.arange(256, dtype=np.float32)
    g = np.round(250 - 34 * rows / 240)
    shade = np.stack([g, g, np.minimum(255, g + 4)], -1)[:, None, :]
    rgba = sil.copy()
    rgba[..., :3] = np.round(sil[..., :3] * shade / 255)
    rgba = np.clip(rgba, 0, 255).astype(np.uint8)
    route = route_points(folder, affine)
    if len(route) < 3:
        return index, None
    sy, sx = np.nonzero(rgba[..., 3] >= 250)
    rx, ry = [x for x, _ in route], [y for _, y in route]
    spread = max((max(rx) - min(rx)) / max(1, sx.max() - sx.min()), (max(ry) - min(ry)) / max(1, sy.max() - sy.min()))
    pen = spread >= .5
    if pen:
        work.mkdir(parents=True, exist_ok=True)
        src, dst = work / f'{index:03d}.in', work / f'{index:03d}.out'
        src.write_bytes(le('I', len(route)) + b''.join(le('ff', x, y) for x, y in route) + rgba.tobytes())
        subprocess.run(['node', str(TOOLS / 'loading_reveal.cjs'), str(src), str(dst)], check=True)
        out = dst.read_bytes()
        src.unlink(); dst.unlink()
        n, length, top = struct.unpack_from('<Iff', out, 0)
        path = np.frombuffer(out, np.float32, n * 3, 12).reshape(n, 3)
        arc = np.frombuffer(out, np.float32, 65536, 12 + 12 * n).reshape(256, 256)
    else:
        n, length, top = 0, 0.0, 0.0
        path = np.zeros((0, 3), np.float32)
        arc = np.full((256, 256), -1, np.float32)
    # The start line over the map, shown from the pen's start (a map without a pen: none, its checkpoints
    # are as far off the map as its route).
    flag = checker(affine, start).astype(np.float32) if pen else np.zeros((256, 256, 4), np.float32)
    fa = flag[..., 3:] / 255
    pic = rgba.astype(np.float32)
    pic[..., :3] = pic[..., :3] * (1 - fa) + flag[..., :3]       # the layer is premultiplied
    pic[..., 3] = pic[..., 3] * (1 - fa[..., 0]) + flag[..., 3]
    pic = np.clip(pic + .5, 0, 255).astype(np.uint8)
    if pen:
        arc = np.where(flag[..., 3] > 0, 0, arc)
    # Only what the top screen shows: the silhouette texture at (MAP_X, MAP_Y), above the bottom edge.
    alpha = pic[..., 3].copy()
    alpha[VIS_H:] = 0
    alpha[:, VIS_W:] = 0
    clipped = int((pic[..., 3] > 0).sum() - (alpha > 0).sum())
    ys, xs = np.nonzero(alpha > 0)
    px0, py0, px1, py1 = xs.min(), ys.min(), xs.max() + 1, ys.max() + 1
    if pen:
        px0, py0 = min(px0, math.floor(path[:, 0].min()) - 6), min(py0, math.floor(path[:, 1].min()) - 6)
        px1, py1 = max(px1, math.ceil(path[:, 0].max()) + 6), max(py1, math.ceil(path[:, 1].max()) + 6)
    px0, py0, px1, py1 = max(0, px0), max(0, py0), min(VIS_W, px1), min(VIS_H, py1)
    # The map's pixels in rows (ys, xs: row by row, left to right), as row spans and planes; the game
    # sorts them by arc at load (a stable sort: by arc, then row, then column).
    shown = arc[ys, xs] >= 0
    fixed = np.where(shown, np.minimum(65534, np.round(arc[ys, xs] * 16)), 65535).astype(np.uint16)
    first_rest = int((fixed != 65535).sum())
    rest = fixed == 65535
    if rest.any():
        qx, qy = xs[rest], ys[rest]
        rest_box = (int(qx.min()) - px0, int(qy.min()) - py0, int(qx.max() + 1 - qx.min()), int(qy.max() + 1 - qy.min()))
    else:
        rest_box = (0, 0, 0, 0)
    counts, spans = bytearray(py1 - py0), bytearray()
    for y in range(py0, py1):
        row = np.nonzero(alpha[y, px0:px1] > 0)[0]
        if not len(row):
            continue
        breaks = np.nonzero(np.diff(row) > 1)[0]
        starts, ends = np.r_[row[0], row[breaks + 1]], np.r_[row[breaks], row[-1]] + 1
        if len(starts) > 255:
            raise ValueError(f'course {index}: {len(starts)} spans in a row')
        counts[y - py0] = len(starts)
        for s0, s1 in zip(starts, ends):
            spans += bytes([int(s0), int(s1 - s0)])
    p = pic[ys, xs]
    pts = path.copy(); pts[:, 0] -= px0; pts[:, 1] -= py0
    block = le('HHHH', px0, py0, px1 - px0, py1 - py0) + le('II', len(xs), first_rest) + le('HHHH', *rest_box)
    block += le('IffHH', n, float(length), float(top), len(spans) // 2, 0) + bytes(counts) + bytes(spans)
    block += bytes(len(block) % 2) + fixed.astype('<u2').tobytes()
    block += p[:, 1].tobytes() + p[:, 2].tobytes() + p[:, 3].tobytes()   # premultiplied green (= red), blue, alpha
    block += bytes(-len(block) % 4) + np.ascontiguousarray(pts, np.float32).tobytes()
    stats = {'pixels': int(len(xs)), 'rest': int(len(xs) - first_rest), 'box': [int(px0), int(py0), int(px1 - px0), int(py1 - py0)],
             'path': int(n), 'length': round(float(length), 1), 'arcMax': round(float(top), 1), 'routeSpread': round(float(spread), 2)}
    if clipped:
        stats['clipped'] = clipped
    return index, (block, stats)


def course_file(kind, emblem, slot, colour, lines, pitch, row, block):
    """course-NNN.bin: u32 "MKRC", u8 kind (0 race, 1 arena), emblem (cup-NNN.bin and medal-NNN.bin),
    slot, u8 1 when the course's own row follows (a variant: its main track's row in the cup file is not
    its name), else 0; u8 r, g, b; u8 the name's second line below its first (px; 0: one line); the
    name's lines (image and colour runs each); the own row (image, runs); a race then has, from the next
    multiple of 4 bytes, its map: u16 box x, y, w, h (in the silhouette texture), u32 pixels n, u32
    pixels shown by the pen (the others are the rest, which fades in once the lap is closed; with no
    path, from the pen's start), u16 rest box x, y, w, h, u32 path samples (0: no pen), f32 path length,
    f32 last arc, u16 spans, u16 0; per box row its number of spans (u8), then the spans (u8 x, length)
    row by row; from the next even byte the pixels' planes in span order: u16 arc (1/16 px of path;
    0xFFFF the rest), u8 premultiplied green (= red), u8 blue, u8 alpha; from the next multiple of 4
    the path (f32 x, y, length so far, in the box).
    Colour runs: u8 runs, then per run u16 x (picture px, from there on), u8 r, g, b, u8 0 (all 0: the
    line's own colours)."""
    data = b'MKRC' + bytes([kind, emblem, slot, 1 if row else 0]) + bytes(colour) + bytes([pitch if len(lines) > 1 else 0])
    for picture, runs in lines:
        data += write_image(*picture) + runs_block(runs)
    if row:
        data += write_image(*row[0]) + runs_block(row[1])
    if block:
        data += bytes(-len(data) % 4)   # the map's 16- and 32-bit fields on whole words
    return data + (block or b'')


def runs_block(runs):
    return bytes([len(runs)]) + b''.join(le('HBBBB', x, *(c or (0, 0, 0)), 0) for x, c in runs)


def cup_file(name, rows):
    """cup-NNN.bin: u32 "MKRU", u8 members, u8 0, 0, 0; the cup's name (image); each member's name
    (image) and its colour runs (as course_file's)."""
    data = b'MKRU' + bytes([len(rows), 0, 0, 0]) + write_image(*name)
    for picture, runs in rows:
        data += write_image(*picture) + runs_block(runs)
    return data


# ---------------------------------------------------------------- the catalog's cups

def cups_of(root, catalog):
    """Per catalog course: (emblem, cup name, members, slot), as the cup pages group them
    (include/mkw/course_cups.hpp courseCup / cupFirstCourse): the retail cups (four courses; the
    retail arenas five, Wii and Retro Stages), Retro Rewind's race cups (four main tracks; a variant
    keeps its main track's cup and slot) and its battle cups (four arenas). Emblems as cook_rr_hud.py
    numbers them: 0-9 retail, 10 + k Retro Rewind cup k (race cups, then battle cups)."""
    cup_names = []
    hpp = root / 'include/mkw/retro_rewind_courses.hpp'
    if hpp.is_file():
        cup_names = re.findall(r'"([^"]*)"', hpp.read_text(encoding='utf-8').split('RetroCupNames')[1].split('};')[0])
    rr = [i for i, c in enumerate(catalog) if c.get('retro_rewind')]
    mains = [i for i in rr if catalog[i]['kind'] == 'race' and catalog[i].get('parent') is None]
    arenas = [i for i in rr if catalog[i]['kind'] == 'arena']
    if mains and mains != list(range(42, 42 + len(mains))):
        raise ValueError('Retro Rewind main tracks are not catalog 42 on')
    race_cups = (len(mains) + 3) // 4
    out = {}
    for i, c in enumerate(catalog):
        if i < 32:
            cup = i // 4
            out[i] = (cup, RETAIL_CUP_NAMES[cup], list(range(cup * 4, cup * 4 + 4)), i % 4)
        elif i < 42:
            cup = 8 + (i - 32) // 5
            first = 32 + (cup - 8) * 5
            out[i] = (cup, RETAIL_CUP_NAMES[cup], list(range(first, first + 5)), i - first)
        elif c['kind'] == 'race':
            main = 42 + c['parent'] if c.get('parent') is not None else i
            k = (main - 42) // 4
            first = 42 + 4 * k
            members = [m for m in range(first, first + 4) if m < 42 + len(mains)]
            name = cup_names[k] if k < len(cup_names) else c['cup']
            if name != c['cup']:
                raise ValueError(f'{c["name"]}: cup {c["cup"]} is not Retro Rewind cup {k} ({name})')
            members[members.index(main)] = i   # a variant shows in its main track's row
            out[i] = (10 + k, name, members, (main - 42) % 4)
        else:
            n = arenas.index(i)
            k = n // 4
            members = arenas[4 * k:4 * k + 4]
            out[i] = (10 + race_cups + k, c['cup'], members, n % 4)
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root', type=Path, default=ROOT, help='the cooked tree to read (default: this one)')
    p.add_argument('--output', type=Path, help='default <root>/sd-card/3ds/mkw-3ds/loading/reveal')
    p.add_argument('--report', type=Path, help='default <root>/build/loading-reveal.json (per-course numbers)')
    p.add_argument('--jobs', type=int, default=6)
    p.add_argument('--courses', default='', help='comma-separated catalog indices (checks)')
    a = p.parse_args()
    root = a.root.resolve()
    sys.path.insert(1, str(root / 'vendor/gclib'))   # the tree's own copy (a checkout without it: the cooked tree's)
    out =(a.output or root / 'sd-card/3ds/mkw-3ds/loading/reveal').resolve()
    needed = [root / 'build/race-standings/race-standings.json', root / 'build/rr-hud/textures/rr_hud_flyinfo_art.png',
              root / 'include/mkw/rr_hud_assets.hpp', root / 'build/race-map/textures/race_bottom_ui_256.png']
    if not all(n.is_file() for n in needed) or 'RrFlyAvailable=true' not in needed[2].read_text(encoding='utf-8'):
        print('race loading reveal: the Standings, course info box or lower screen cooks are missing, not cooked')
        return
    import course_catalog
    from cook_race_standings import ckpt, PALETTE
    course_catalog.ROOT = root
    course_catalog.RR_CATALOG = root / 'data/retro-rewind/catalog.json'
    catalog = course_catalog.courses()
    names = [c['name'] for c in catalog]
    cups = cups_of(root, catalog)
    standings = {r['index']: r for r in json.loads((root / 'build/race-standings/race-standings.json').read_text())['courses']}
    colour_of = text_colours(root)
    credits = {}
    menus = root / 'data/retro-rewind/menus.json'
    if menus.is_file():
        credits = json.loads(menus.read_text(encoding='utf-8')).get('credits', {})

    def name_colours(i):
        """Retro Rewind's colour escapes in a course name (its console prefix): (character, colour) runs."""
        rr = catalog[i].get('retro_rewind')
        entry = credits.get(f"{rr['set']}:{rr['index']}:{rr['variant']}", {}) if rr else {}
        return [(at, colour_of(colour)) for at, colour in entry.get('nameColours', []) if at < 255]

    cup_list = sorted({v[1] for v in cups.values()})
    font = Font(root, ''.join(sorted(set(''.join(names + cup_list) + RUNTIME_CHARS))))
    out.mkdir(parents=True, exist_ok=True)
    files = {}
    art, logo_size = art_file(root)
    files['art.bin'] = art
    battle = {e for i, (e, *_) in cups.items() if catalog[i]['kind'] == 'arena'}
    for emblem in sorted({v[0] for v in cups.values()}):
        files[f'medal-{emblem:03d}.bin'] = medal_file(root, emblem, MEDAL[emblem in battle])
    files['faces.bin'] = faces_file(root)
    for scale, _ in FONTS:
        files[f'font-{scale}.bin'] = font.runtime(scale / 100, RUNTIME_CHARS)

    wanted = [int(i) for i in a.courses.split(',')] if a.courses else list(range(len(catalog)))
    work = Path(tempfile.mkdtemp(prefix='loading-reveal-'))
    jobs = [(root, i, catalog[i]['key'], standings[i]['affine'], ckpt(root / 'assets/courses' / catalog[i]['key'] / 'course.kmp')[0], work)
            for i in wanted if catalog[i]['kind'] == 'race' and i in standings and 'affine' in standings[i]]
    maps, report = {}, {}
    with concurrent.futures.ProcessPoolExecutor(max_workers=a.jobs) as pool:
        for index, result in pool.map(reveal, jobs):
            if result:
                maps[index] = result[0]; report[index] = result[1]
    for f in work.iterdir():
        f.unlink()
    work.rmdir()

    def runs_of(i, pens):
        r = []
        for at, colour in name_colours(i):
            x = max(0, math.floor(pens[min(at, len(pens) - 1)]) - 1) if at else 0
            r.append((x, colour))
        return r

    def row_picture(j):
        r = ROW_SCALE
        while r > ROW_MIN + 1e-6 and font.width(names[j], r, ROW_SPACING) > ROW_WIDTH:
            r -= .01
        grey, cap, pens = font.picture(names[j], r, ROW_SPACING)
        return (grey, cap), runs_of(j, pens)

    # The cups: their names and their courses' rows (a main track's cup, with its main tracks).
    for emblem in sorted({v[0] for v in cups.values()}):
        first = min(i for i, v in cups.items() if v[0] == emblem and catalog[i].get('parent') is None)
        _, cup_name, members, _ = cups[first]
        files[f'cup-{emblem:03d}.bin'] = cup_file(font.picture(cup_name, CUP_SCALE, 0)[:2], [row_picture(j) for j in members])
    for i in wanted:
        emblem, cup_name, members, slot = cups[i]
        if catalog[i]['kind'] == 'race' and i in standings and 'colour' in standings[i]:
            colour = standings[i]['colour']
        else:
            colour = PALETTE[zlib.crc32(catalog[i]['key'].encode()) % len(PALETTE)]
        # The name: one line, stepping down from NAME_SCALE to fit NAME_WIDTH, at least NAME_MIN; a longer
        # name takes two lines (split at the space that leaves the shorter wider line), at most TWO_SCALE,
        # its second line in the open band below (the concept's "would need a second line").
        if i in maps:
            box_left = MAP_X + struct.unpack_from('<H', maps[i], 0)[0]
        else:
            box_left = ARENA_MEDAL_LEFT
        room = min(NAME_WIDTH, box_left - NAME_X - 6) if i in maps else NAME_WIDTH
        text = [names[i]]
        s = NAME_SCALE
        while s > NAME_MIN + 1e-6 and font.width(names[i], s, 0) > room:
            s -= .02
        words = names[i].split(' ')
        if font.width(names[i], s, 0) > room and len(words) > 1:
            k = min(range(1, len(words)), key=lambda k: max(font.width(' '.join(words[:k]), 1, 0), font.width(' '.join(words[k:]), 1, 0)))
            text = [' '.join(words[:k]), ' '.join(words[k:])]
            s = TWO_SCALE
            while s > NAME_LAST + 1e-6 and max(font.width(l, s, 0) for l in text) > room:
                s -= .02
        lines, pitch, offset, widest = [], round(font.cell * s * TWO_PITCH), 0, 0
        for line in text:
            grey, cap, pens = font.picture(line, s, 0)
            # Retro Rewind's escapes colour the console prefix: on the first line.
            colours = [(at - offset, c) for at, c in name_colours(i) if at >= offset] if offset else name_colours(i)
            lines.append(((grey, cap), [(max(0, math.floor(pens[min(at, len(pens) - 1)]) - 1) if at else 0, c) for at, c in colours]))
            offset += len(line) + 1
            widest = max(widest, grey.shape[1])
        kind = 0 if i in maps else 1
        own = row_picture(i) if catalog[i].get('parent') is not None else None
        files[f'course-{i:03d}.bin'] = course_file(kind, emblem, slot, colour, lines, pitch, own, maps.get(i))
        info = report.setdefault(i, {})
        info['name'] = f'{" / ".join(text)} at {s:.2f}'
        info['nameWidth'] = widest
        info['nameRoom'] = room
        info['cup'] = cup_name
        info['emblem'] = emblem
        info['bytes'] = len(files[f'course-{i:03d}.bin'])
    total = 0
    for name, data in files.items():
        target = out / name
        if not target.is_file() or target.read_bytes() != data:
            target.write_bytes(data)
        total += len(data)
    (a.report or root / 'build/loading-reveal.json').write_text(json.dumps({'logo': logo_size, 'courses': {str(k): report[k] for k in sorted(report)}}, indent=1) + '\n')
    print(f'race loading reveal: {len(files)} files, {total // 1024} KB, {len(maps)} maps')


if __name__ == '__main__':
    main()
