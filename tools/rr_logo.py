#!/usr/bin/env python3
"""Retro Rewind's logo ("MARIO KART / RETRO REWIND"), lifted at build time from
the player's Retro Rewind title art.

Retro Rewind ships its logo only painted into its title pictures
(Title_U.szs title/timg/tt_title_screen_mario0.tpl, 832x316, no alpha). The
logo has a near-black outline all round, so it is cut out along that outline:
everything the picture's edge reaches without crossing a dark pixel is
background, the rest is the logo (less a few enclosed background specks). The
outline's soft outer edge keeps a partial alpha, from how much darker it is
than the background around it, in the outline's colour.

Nothing of it is stored in the repository: the HOME banner and the race
loading picture call logo() on the player's own Title_U.szs.

    python3 tools/rr_logo.py Title_U.szs out.png
"""
import io
import struct
import sys
from collections import deque
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'vendor/gclib'))
from gclib.yaz0_yay0 import Yaz0  # noqa: E402
from gclib.texture_utils import decode_image  # noqa: E402
from gclib.gx_enums import ImageFormat, PaletteFormat  # noqa: E402

ART = 'title/timg/tt_title_screen_mario0.tpl'
TITLE_U = ROOT / 'data/retro-rewind/ui-extra/Title_U.szs'
BOX = (120, 70, 712, 205)      # around the logo in the 832x316 art
DARK = 70.0                    # outline luminance limit
EDGE = 4                       # soft outer edge, pixels beyond the outline
OUTLINE = np.array([18.0, 18.0, 18.0])
LUMA = np.array([.299, .587, .114], np.float32)


def archive_file(szs, name):
    """One file from a Yaz0/U8 archive, in memory."""
    b = szs.read_bytes() if isinstance(szs, Path) else szs
    if b[:4] == b'Yaz0':
        b = Yaz0.decompress(io.BytesIO(b)).getvalue()
    if b[:4] != b'U\xaa8-':
        raise ValueError('not a U8 archive')
    root = struct.unpack_from('>I', b, 4)[0]
    count = struct.unpack_from('>I', b, root + 8)[0]
    strings = root + count * 12
    stack, want = [('', count)], name.strip('/')
    for i in range(1, count):
        while i >= stack[-1][1]:
            stack.pop()
        info, offset, size = struct.unpack_from('>III', b, root + i * 12)
        start = strings + (info & 0xffffff)
        path = (stack[-1][0] + '/' + b[start:b.index(0, start)].decode()).strip('/')
        if info >> 24:
            stack.append((path, size))
        elif path.split('/', 1)[-1] == want or path == want:
            return b[offset:offset + size]
    raise FileNotFoundError(f'{name} not in the archive')


def decode_tpl(data):
    magic, count, table = struct.unpack_from('>3I', data)
    if magic != 0x0020AF30 or count != 1:
        raise ValueError('expected a one-image TPL')
    image_header, palette_header = struct.unpack_from('>2I', data, table)
    height, width, fmt, pixels = struct.unpack_from('>HHII', data, image_header)
    if palette_header:
        raise ValueError('unexpected palette')
    return decode_image(io.BytesIO(data[pixels:]), io.BytesIO(b''), ImageFormat(fmt), PaletteFormat(0), 0, width, height).convert('RGB')


def grow(seed, allowed):
    reach = seed & allowed
    while True:
        n = reach.copy()
        n[1:] |= reach[:-1]
        n[:-1] |= reach[1:]
        n[:, 1:] |= reach[:, :-1]
        n[:, :-1] |= reach[:, 1:]
        n &= allowed
        if (n == reach).all():
            return reach
        reach = n


def dilate(mask, steps):
    m = mask.copy()
    for _ in range(steps):
        o = m.copy()
        o[1:] |= m[:-1]
        o[:-1] |= m[1:]
        o[:, 1:] |= m[:, :-1]
        o[:, :-1] |= m[:, 1:]
        o[1:, 1:] |= m[:-1, :-1]
        o[:-1, :-1] |= m[1:, 1:]
        o[1:, :-1] |= m[:-1, 1:]
        o[:-1, 1:] |= m[1:, :-1]
        m = o
    return m


def blur(a, r):
    x = np.arange(-3 * r, 3 * r + 1)
    k = np.exp(-x * x / (2.0 * r * r))
    k /= k.sum()
    pad = 3 * r
    b = np.pad(a, ((pad, pad), (0, 0)), mode='edge')
    b = sum(k[i] * b[i:i + a.shape[0]] for i in range(len(k)))
    b = np.pad(b, ((0, 0), (pad, pad)), mode='edge')
    return sum(k[i] * b[:, i:i + a.shape[1]] for i in range(len(k)))


def background_specks(enclosed, colours):
    """Enclosed non-dark areas coloured like the green background, not the
    logo's silver or yellow: gaps between letters to cut out."""
    seen = np.zeros(enclosed.shape, bool)
    out = np.zeros(enclosed.shape, bool)
    h, w = enclosed.shape
    for y, x in zip(*np.nonzero(enclosed)):
        if seen[y, x]:
            continue
        q, pts = deque([(y, x)]), []
        seen[y, x] = True
        while q:
            cy, cx = q.popleft()
            pts.append((cy, cx))
            for ny, nx in ((cy + 1, cx), (cy - 1, cx), (cy, cx + 1), (cy, cx - 1)):
                if 0 <= ny < h and 0 <= nx < w and enclosed[ny, nx] and not seen[ny, nx]:
                    seen[ny, nx] = True
                    q.append((ny, nx))
        ys, xs = np.array(pts).T
        r, g, _ = colours[ys, xs].mean(0)
        if g > 90 and r < 80 and g - r > 40:
            out[ys, xs] = True
    return out


def logo(title_u=None):
    """The logo as an RGBA image (straight alpha), cropped to its pixels."""
    art = decode_tpl(archive_file(Path(title_u or TITLE_U), ART))
    if art.size != (832, 316):
        raise ValueError(f'unexpected Retro Rewind title art size {art.size}')
    c = np.array(art.crop(BOX), np.float32)
    lum = c @ LUMA
    dark = lum < DARK
    border = np.zeros(dark.shape, bool)
    border[0] = border[-1] = True
    border[:, 0] = border[:, -1] = True
    outside = grow(border, ~dark)
    core = ~outside & ~background_specks(~outside & ~dark, c)
    ring = dilate(core, EDGE) & ~core
    far = (~dilate(core, EDGE + 3)).astype(np.float32)
    bg = np.stack([blur(c[..., i] * far, 6) for i in range(3)], -1) / np.maximum(blur(far, 6), 1e-6)[..., None]
    lb, lo = bg @ LUMA, float(OUTLINE @ LUMA)
    alpha = np.where(core, 1.0, np.where(ring, np.clip((lb - lum) / np.maximum(lb - lo, 1), 0, 1), 0.0))
    # The outline and the logo's dark bevels are neutral: drop the green the
    # background's glow left in them.
    rgb = np.where((core & dark)[..., None], np.repeat(lum[..., None], 3, -1), c)
    rgb = np.where(core[..., None], rgb, OUTLINE)
    out = Image.fromarray(np.dstack([rgb, alpha * 255]).round().clip(0, 255).astype(np.uint8), 'RGBA')
    out = out.crop(out.getbbox())
    # Retro Rewind 6.13.5's logo is 550x101 here; anything far off is not it.
    if not (500 <= out.width <= 600 and 85 <= out.height <= 120) or core.sum() < 20000:
        raise ValueError(f'Retro Rewind logo not found in its title art ({out.size}, {int(core.sum())} px)')
    return out


if __name__ == '__main__':
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    logo(Path(sys.argv[1])).save(sys.argv[2])
