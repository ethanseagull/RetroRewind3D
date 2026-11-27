#!/usr/bin/env python3
"""Retro Rewind's race HUD controls from its RaceAssets.szs (Pulsar
UI/CtrlRaceBase): the speedometer (PULSpeedo, SETTING_SPEEDOMETER), the
input viewer (PULInputViewer / PULInputViewerChuk, SETTING_INPUTDISPLAY) and
the track info panel (CTInfo: InfoDisplay.cpp, the track name and author at
the countdown, the music credit after the start; the race intro's author line,
ExpansionUIMisc.cpp SetVSIntroBmgId), with the authors and music credits from
the pack's configs (data/retro-rewind/menus.json "credits"). Also the race
intro's course info box on the lower screen (flyover_info: its glyphs and
frame art; src/race_bottom_screen.cpp draws it, and the track info panel then
stays off).

Writes include/mkw/rr_hud_assets.hpp (the layouts as race flow tables, the
one-player control placements, the speedometer's digit textures) and
build/rr-hud/textures. src/race_flow_draw.cpp draws them; their state comes
from the race each frame (src/main.cpp). Without an imported Retro Rewind
pack the header says so (RrHudAvailable) and nothing is drawn.
"""
import json
from pathlib import Path

from cook_race_flow import ROOT, UI, parse_layout, controller_variants, controller_clips, texture_file, emit_layout, font_glyphs, pack_atlas, f
from cook_race_items import decode_tpl
import rr_menu_assets

OUT = ROOT / 'build/rr-hud'
FLY_PATHS = []  # the info box's textures (flyover_info): packaged, not in RrHudTextures
HEADER = ROOT / 'include/mkw/rr_hud_assets.hpp'
# PULSpeedo.brlan texture_pattern_0_9: frame n draws the n-th (10 none, 11 the dot).
DIGITS = [f'som_d_number_3d_{i:02d}.tpl' for i in range(10)] + ['som_d_none.tpl', 'som_d_number_3d_coron.tpl']
# One local player: Speedo_<count>_1 for a count of 1 (Speedometer.cpp Create),
# InputDisplay_1_0 (InputViewer.cpp Create).
# The Nunchuk viewer (PULInputViewerChuk): its ChukBg material has one texture
# map (chuckBG.tpl) but two SRTs and texture coordinate generators and no TEV
# stages, so nw4r's default single-texture stage samples map 0 with coordinate
# 0 only (the second generator feeds nothing): first_texture_only keeps exactly
# what the Wii draws.
CONTROLS = [('RrSpeedo', 'PULSpeedo', 'Speedo_1_1'), ('RrInput', 'PULInputViewer', 'InputDisplay_1_0'),
            ('RrChuk', 'PULInputViewerChuk', 'InputDisplay_1_0')]


def first_texture_only(path):
    """A copy of a BRLYT whose two-texture materials keep their first
    texture and SRT (PULInputViewerChuk's ChukBg: one map, chuckBG.tpl, and an
    unused second SRT / coordinate generator), for the race flow tables."""
    import struct
    data = bytearray(path.read_bytes())
    at = data.find(b'mat1')
    count = struct.unpack_from('>H', data, at + 8)[0]
    for i in range(count):
        o = at + struct.unpack_from('>I', data, at + 12 + i * 4)[0]
        flags = struct.unpack_from('>I', data, o + 60)[0]
        maps, srts = flags & 15, (flags >> 4) & 15
        if maps > 1 or srts > 1:
            first_srt = data[o + 64 + maps * 4:o + 64 + maps * 4 + 20]
            struct.pack_into('>I', data, o + 60, (flags & ~0xff) | 0x10 | 1)
            data[o + 68:o + 88] = first_srt
    out = OUT / 'layouts' / path.name
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(data))
    return out


def fixed_empty_arrays(lines):
    """emit_layout writes `X[]={` + `};` for a layout without animations: one
    value-initialised element instead (a C++ array can't be empty)."""
    out = []
    for line in lines:
        if out and line == '};' and out[-1].endswith('[]={'):
            out[-1] = out[-1][:-4] + '[1]={'
        out.append(line)
    return out


def track_info(base, lines, paths):
    """The track info panel: CTInfo.brctr places the retail live_message
    layout (one text box, kart_kanji_font); per catalog course its author
    and music credit ("" for retail courses: IsReg shows nothing); a glyph
    atlas of the same font for those and the course names."""
    import re
    from course_catalog import courses
    credits = {}
    menus = ROOT / 'data/retro-rewind/menus.json'
    if menus.is_file():
        credits = json.loads(menus.read_text(encoding='utf-8')).get('credits', {})
    names = [json.loads('"' + n + '"') for n in re.findall(r'\{"([^"]+)",Kinoko::Course::', (ROOT / 'include/mkw/course_catalog.hpp').read_text())]
    catalog = courses()
    if [c['name'] for c in catalog] != names[:len(catalog)] or len(names) != len(catalog):
        raise ValueError('course_catalog.hpp and the course catalog disagree')
    authors, music, experts, colour_first, colour_runs = [], [], [], [], []
    ghosts = ROOT / 'data/retro-rewind/ghosts'
    for course in catalog:
        rr = course.get('retro_rewind')
        entry = credits.get(f"{rr['set']}:{rr['index']}:{rr['variant']}", {}) if rr else {}
        authors.append(entry.get('author', ''))
        music.append(entry.get('music', ''))
        # CupsConfig::GetExpertPath: <set's track index>[_v<variant>], the TT mode's suffix added at runtime.
        stem = f"Experts{rr['set']}/{rr['index']}" + (f"_v{rr['variant']}" if rr['variant'] else '') if rr and rr['set'] in ('RT', 'CT') else ''
        experts.append(stem if stem and any((ghosts / (stem + f'_{m}.rkg')).is_file() for m in ('150', '200', '150F', '200F')) else '')
        colour_first.append(len(colour_runs))
        runs = [(at, colour) for at, colour in entry.get('nameColours', []) if at < 255]
        colour_runs += runs
        colour_first[-1] = colour_first[-1] << 4 | min(len(runs), 15)
    layout = parse_layout(UI / 'Race/game_image/blyt/live_message.brlyt')
    if [p['name'] for p in layout['panes']] != ['RootPane', 'TextBox_00'] or layout['panes'][1].get('fontName') != 'kart_kanji_font.brfnt':
        raise ValueError('live_message.brlyt changed')
    emitted = []
    emit_layout('RrInfo', layout, [], lambda name: -1, emitted)
    lines.extend(emitted)
    place = controller_variants(base / 'game_image/ctrl/CTInfo.brctr')['CTInfo']
    lines.append(f'inline constexpr RrHudPlace RrInfoPlace{{{place["x"]:.6f}f,{place["y"]:.6f}f,{place["sx"]:.6f}f,{place["sy"]:.6f}f}};')
    # And every skin name (CharaRR.bmg): the result rows draw a skinned racer's
    # name with this atlas (src/race_flow_draw.cpp, GetRaceResultCharacterNameBMGId).
    from cook_rr_skins import skin_texts, slots as skin_slots
    from cook_roster import ROSTER
    skin_names = [n for n, _ in skin_texts(skin_slots(), {d[3]: d[2] for d in ROSTER}).values() if n]
    # Extended Teams' irregular totals page (ExtendedTeamResultIrregularTotal): its warning in the
    # ExpandedTeamMessage control (the same live_message layout) and the team names of its rows.
    from menu_layout import messages
    common = messages(base / 'message/Common.bmg')
    xt_warning = common.get(0x8333A, '')
    xt_names = [common.get(0x83340 + t, '') for t in range(6)]
    xt_place = controller_variants(base / 'game_image/ctrl/ExpandedTeamMessage.brctr')['ExpandedTeamMessage']
    lines.append(f'inline constexpr RrHudPlace RrXtMessagePlace{{{xt_place["x"]:.6f}f,{xt_place["y"]:.6f}f,{xt_place["sx"]:.6f}f,{xt_place["sy"]:.6f}f}};')
    lines.append('inline constexpr const char* RrXtIrregularText=' + json.dumps(xt_warning) + '; // BMG_EXTENDEDTEAMS_IRREGULAR_WARNING')
    lines.append('inline constexpr const char* RrXtTeamNames[6]={' + ','.join(json.dumps(n) for n in xt_names) + '}; // BMG_EXTENDEDTEAMS_TEAM_NAME + team')
    chars = ''.join(sorted(set(''.join(names + authors + music + skin_names + xt_names) + xt_warning + 'Music: ')))
    info, glyphs = font_glyphs(UI / 'Font/kart_kanji_font.brfnt', chars, preserve_ink='1')
    atlas, rects = pack_atlas({c: g['image'] for c, g in glyphs.items()})
    paths.append(texture_file(atlas, 'rr_hud_info_font', OUT, 'la4'))
    lines.append('inline constexpr FlowGlyph RrInfoGlyphs[]={')
    for c in sorted(glyphs):
        x, y, w, _ = rects[c]
        g = glyphs[c]
        escaped = '\\' + c if c in "'\\" else c if ord(c) < 128 else '\\u%04x' % ord(c)
        lines.append(f"{{u'{escaped}',{x},{y},{g['width']},{g['left']},{g['advance']}}},")
    lines.append('};')
    lines.append(f'inline constexpr FlowFont RrInfoFont{{{len(paths) - 1},{atlas.width},{atlas.height},{info["cellH"]},{info["width"]},'
                 f'{info["height"]},{info["linefeed"]},RrInfoGlyphs,{len(glyphs)}}};')
    lines.append('// Per catalog course (course_catalog.hpp order): its author and music credit.')
    lines.append('inline constexpr const char* RrCourseAuthors[]={' + ','.join(json.dumps(a) for a in authors) + '};')
    lines.append('inline constexpr const char* RrCourseMusic[]={' + ','.join(json.dumps(m) for m in music) + '};')
    FLY_PATHS[:] = flyover_info(lines, names, authors, music)
    lines.append('// Per catalog course: its expert ghost (Race/Course/rr/ghosts/<stem>_<150|200|150F|200F>.rkg), "" for none.')
    lines.append('inline constexpr const char* RrCourseExpert[]={' + ','.join(json.dumps(e) for e in experts) + '};')
    lines.append('// Per catalog course: the name colour escapes (character index, retail text colour index):')
    lines.append('// first run << 4 | count into RrNameColourRuns.')
    lines.append('struct RrNameColour {unsigned char at,colour;};')
    lines.append('inline constexpr unsigned RrCourseNameColours[]={' + ','.join(map(str, colour_first)) + '};')
    lines.append('inline constexpr RrNameColour RrNameColourRuns[]={' + ','.join('{%d,%d}' % r for r in colour_runs or [(255, 0)]) + '};')
    print(f'Track info: {sum(1 for a in authors if a)} authors, {sum(1 for m in music if m)} music credits, {len(glyphs)} glyphs '
          f'({atlas.width}x{atlas.height})')


# The race intro's course info box on the lower screen (src/race_bottom_screen.cpp, info box):
# its glyphs in two sizes (kart_kanji_font, the font of CTInfo and of the standings' ordinals,
# area-resampled to whole 3DS pixels: the course name line and the credit lines) and its frame:
# the standings rows' frame (the menus' selected button common_w004_menu in the retail palette,
# its see-through inside darkened as tools/cook_race_map.py row_frames does) with the menus' own
# border loop (BattleSetting's Loop group, common_w004_menu_fuchi_check_loop: fuchi_pattern RLTS
# +0.025 a frame, one period of its pattern every 40 frames, moving left), baked as one periodic
# strip per long edge and the short edges (with the corners) per phase. Pinned on its top edge, a
# gold medallion (our own ring, its bright arc turned at run time) holds the course's cup emblem:
# a retail course's (or Retro Rewind's copy of one) its retail cup icon, any other the icon of its
# Retro Rewind cup as the cup page shows it (UIAssets icon_NNN, cook_menu_ui.py cup_10+), one small
# file each, copied into the frame art's emblem cell when the race loads; a checkered flag (ours)
# if none.
FLY_PX = (18, 14)
FLY_BOX_W = 312            # the box's width (race_bottom_screen.cpp InfoW)
FLY_EDGE = 4               # drawn border: cook_race_map.py nine_slice(corner=8, drawn=4)
FLY_CORNER = 8
FLY_SIDE_MID = 26          # stored height of a short edge's middle (stretched at run time)
FLY_PHASES = 30            # short-edge phases per loop period
FLY_LOOP = 40              # source frames per loop period
FLY_ROW_INSIDE = (10, 12, 14, 160)  # cook_race_map.py ROW_INSIDE
FLY_ICON = 24              # a retail cup icon's size (as the box drew them in its text column)
FLY_EMBLEM = 26            # a Retro Rewind cup icon's size (its round badge fills the ring's plate)
FLY_EMBLEM_CELL = 32       # an emblem file (RGBA8, the icon centred) = the frame art's emblem cell
FLY_RING = 40              # the medallion's ring (drawn 1:1 at rest)
# Retail cups: catalog 0-31 four to a cup, arenas 32-36 Wii Stages and 37-41 Retro Stages
# (menu_ui.cpp); their menu icons (cook_menu_ui.py cup_N / battle_cup_N).
FLY_CUP_NAMES = ['Mushroom Cup', 'Flower Cup', 'Star Cup', 'Special Cup', 'Shell Cup', 'Banana Cup', 'Leaf Cup',
                 'Lightning Cup', 'Wii Stages', 'Retro Stages']
FLY_CUP_ICONS = [f'tt_cup_icon_{n}_00.tpl' for n in ('kinoko', 'flower', 'star', 'oukan', 'koura', 'banana', 'konoha', 'thunder')] + \
                ['tt_wii_icon_128.tpl', 'tt_classic_icon_sphere_128.tpl']


def fly_retail_cups(names, authors):
    """Per catalog course: its retail cup (0-9) or 255. Retro Rewind's copies of the retail
    courses are the entries credited to "Nintendo" whose name is a retail course's, with or
    without the "Wii " prefix it gives the Wii courses and arenas."""
    retail = {n: i for i, n in enumerate(names[:42])}
    cup = lambda i: i // 4 if i < 32 else 8 + (i - 32) // 5
    out = []
    for i, name in enumerate(names):
        if i < 42:
            out.append(cup(i))
            continue
        base = name[4:] if name.startswith('Wii ') and name[4:] in retail else name
        out.append(cup(retail[base]) if authors[i] == 'Nintendo' and base in retail else 255)
    return out


def fly_button_frames(times, root):
    """The menus' selected button at loop times `times` (frames, may be fractional), as the rows'
    frame: cook_menu_ui.py bake_panel('button', select) with the retail palette slot 1
    (ui_button_retail_select.png), cropped to frame 0's bounds, inside darkened."""
    import struct
    import numpy as np
    from PIL import Image
    from menu_layout import render_layout, controller_animations
    from verify_menu_retail import BASE
    ui = root / 'assets/menu-ui/MenuSingle/button'
    layout = ui / 'blyt/common_w004_menu.brlyt'
    control = next(c for c in sorted((ui / 'ctrl').glob('*.brctr')) if not c.name.startswith('._') and
                   controller_animations(c)['layout'] == layout.stem)
    wanted = {'Select': 'Select', 'Loop': 'Loop', 'SelectIn': 'SelectStop', 'OK': 'OKStop', 'Active': 'Active'}
    anims, groups = [], []
    for g in controller_animations(control)['groups']:
        for e in g['animations']:
            if e['name'] == wanted.get(g['name']):
                anims.append(ui / 'anim' / e['file'])
                groups.append(g['panes'])
    loop = groups.index('fuchi_pattern')
    raw = (root / 'build/itembox-retail.rel').read_bytes()
    c0, c1, base = [list(struct.unpack_from('>4h', raw, 0x8088fd18 - BASE + 24 + i * 8)) for i in range(3)]
    colours = {'fuchi_pattern': [c0, c1, [255, 255, 255, 255]], 'color_base': [base, base, [255, 255, 255, 255]]}
    images = []
    for t in times:
        at = [0] * len(anims)
        at[loop] = t
        image, _, _ = render_layout(layout, lambda p: None, anims, exclude=('text',), material_overrides=colours,
                                    animation_groups=groups, animation_frames=at)
        images.append(image.convert('RGBA'))
    box = images[0].getbbox()
    out = []
    for image in images:
        a = np.asarray(image.crop(box)).copy()
        a[a[..., 3] < 160] = FLY_ROW_INSIDE
        out.append(Image.fromarray(a, 'RGBA'))
    return out


def fly_nine_slice(src, width, height):
    """cook_race_map.py nine_slice (corner 8, drawn 4)."""
    from PIL import Image
    out = Image.new('RGBA', (width, height))
    sw, sh = src.size
    c, d = FLY_CORNER, FLY_EDGE
    xs = [(0, c, 0, d), (c, sw - c, d, width - d), (sw - c, sw, width - d, width)]
    ys = [(0, c, 0, d), (c, sh - c, d, height - d), (sh - c, sh, height - d, height)]
    for a0, a1, b0, b1 in xs:
        for e0, e1, f0, f1 in ys:
            if b1 > b0 and f1 > f0:
                out.paste(src.crop((a0, e0, a1, e1)).resize((b1 - b0, f1 - f0), Image.Resampling.LANCZOS), (b0, f0))
    return out


def fly_coverage(size, r0, r1, ss=4):
    """Per pixel of a size x size image, the share of it between radii r0 and r1 of the centre."""
    import numpy as np
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    out = np.zeros((size, size), np.float32)
    for i in range(ss):
        for j in range(ss):
            r = np.hypot(x + (j + .5) / ss - size / 2, y + (i + .5) / ss - size / 2)
            out += (r >= r0) & (r < r1)
    return out / (ss * ss)


def fly_ring(size=FLY_RING):
    """The medallion's ring (our own shape at 40 px; the race
    loading screen draws it larger): gold with a radial bevel and one bright arc at the top (the box turns
    it once a border loop), a dark outline, a near-opaque dark plate inside for the emblem."""
    import math
    import numpy as np
    from PIL import Image
    s, k = size, size / 36
    y, x = np.mgrid[0:s, 0:s] + .5
    r, angle = np.hypot(x - s / 2, y - s / 2), np.arctan2(y - s / 2, x - s / 2)
    outer, ring, plate = fly_coverage(s, 0, 17.6 * k), fly_coverage(s, 13.2 * k, 17.0 * k), fly_coverage(s, 0, 13.2 * k)
    rim = np.clip(outer - ring - plate, 0, 1)
    arc = np.exp(-(np.angle(np.exp(1j * (angle + math.pi / 2))) / .55) ** 2)
    g = np.clip(.62 + .25 * (1 - np.abs((r - 15.1 * k) / (1.9 * k))) + .45 * arc, 0, 1.25)
    img = np.zeros((s, s, 4), np.float32)
    img[..., :3] = np.stack([g * 235, g * 205, g * 40], -1) * ring[..., None] + np.stack([plate * 16, plate * 18, plate * 26], -1)
    img[..., 3] = np.clip((ring + rim * .95) * 255 + plate * 235, 0, 255)
    return Image.fromarray(np.clip(img + .5, 0, 255).astype(np.uint8), 'RGBA')


def fly_flag():
    """A waved checkered flag on a pole (ours; flybox.py's), for a course in no cup."""
    import math
    import numpy as np
    from PIL import Image
    s = FLY_EMBLEM
    y, x = np.mgrid[0:s, 0:s] + .5
    wave = 1.6 * np.sin(x / s * math.pi * 2)
    cell = (np.floor((x - 1) / 4.3) + np.floor((y - 3 + wave) / 4.3)) % 2
    flag = (x > 3) & (x < 23) & (y - wave > 6) & (y - wave < 20)
    pole = (x > 2) & (x < 4) & (y > 4) & (y < 24)
    v = np.where(cell > 0, 240, 25) * (.85 + .15 * np.cos(x / s * math.pi * 2))
    img = np.zeros((s, s, 4), np.float32)
    img[flag] = np.stack([v, v, v, np.full_like(v, 255)], -1)[flag]
    img[pole] = (200, 200, 210, 255)
    return Image.fromarray(np.clip(img + .5, 0, 255).astype(np.uint8), 'RGBA')


def fly_emblems(root, out):
    """The cup emblems, one RGBA8 FLY_EMBLEM_CELL file each (the icon centred, transparent round it):
    0-9 the retail cups' menu icons at FLY_ICON (RrFlyCup's order), then Retro Rewind's cup icons at
    FLY_EMBLEM in its cup order (UIAssets button/timg/icon_NNN for cup NNN: race cups, then battle
    cups; cook_menu_ui.py cup_10 and up). Returns their paths."""
    from PIL import Image
    from cook_race_items import decode_tpl
    ui = root / 'assets/menu-ui/MenuSingle/button/timg'
    sources = [(ui / name, FLY_ICON) for name in FLY_CUP_ICONS]
    catalog = root / 'data/retro-rewind/catalog.json'
    rr = rr_menu_assets.ui_assets() if root == ROOT else root / 'assets/menu-ui/UIAssets'
    if catalog.is_file() and rr:
        count = sum(json.loads(catalog.read_text(encoding='utf-8'))['cups'].values())
        sources += [(rr / 'button/timg' / f'icon_{k:03d}.tpl', FLY_EMBLEM) for k in range(count)]
    paths = []
    for i, (source, size) in enumerate(sources):
        icon = decode_tpl(source).convert('RGBA')
        icon = icon.crop(icon.getbbox())
        f = size / max(icon.size)
        icon = icon.resize((max(1, round(icon.width * f)), max(1, round(icon.height * f))), Image.Resampling.LANCZOS)
        cell = Image.new('RGBA', (FLY_EMBLEM_CELL, FLY_EMBLEM_CELL))
        cell.paste(icon, ((FLY_EMBLEM_CELL - icon.width) // 2, (FLY_EMBLEM_CELL - icon.height) // 2))
        paths.append(texture_file(cell, f'rr_hud_flyinfo_cup_{i:03d}', out, 'rgba8'))
    return paths


def fly_art(root):
    """The frame art (RGBA8 256x128): the inside, the two long edges as periodic strips at half
    horizontal resolution (with a wrap texel each end), the short edges with their corners per
    phase, the medallion's ring, the checkered flag and the (empty) emblem cell. Returns the image, its rectangles, the
    loop period and the long edges' start in box pixels."""
    import numpy as np
    from PIL import Image
    half = FLY_LOOP // 2
    frames = fly_button_frames([0, half], root)
    sides = fly_button_frames([k * FLY_LOOP / FLY_PHASES for k in range(FLY_PHASES)], root)
    src_w, src_h = frames[0].size
    # The pattern's period: the 500-unit fuchi_pattern pane under the menus' 608/832 aspect.
    period_src = 500 * 608 / 832
    scale = (FLY_BOX_W - 2 * FLY_EDGE) / (src_w - 2 * FLY_CORNER)
    period_box = period_src * scale
    strip_w = round(period_box / 2)
    f0, fh = (np.asarray(f, np.float32) for f in frames)

    def band(rows, height=FLY_EDGE):
        # One period at quarter source pixels: frame 0's middle columns, the rest from the
        # half-period frame (content at column c of frame t is frame 0's at c + t * period / 40).
        n = round(period_src * 4)
        out = np.zeros((len(rows), n, 4), np.float32)
        for k in range(n):
            u = k * period_src / n
            if FLY_CORNER <= u <= src_w - FLY_CORNER - 1:
                img, c = f0, u
            else:
                img, c = fh, (u - period_src / 2) % period_src
                if not FLY_CORNER <= c <= src_w - FLY_CORNER - 1:
                    raise ValueError('flyover info: the border loop period is not covered')
            i = int(c)
            t = c - i
            out[:, k] = img[rows, i] * (1 - t) + img[rows, min(i + 1, src_w - 1)] * t
        image = Image.fromarray(np.clip(out + .5, 0, 255).astype(np.uint8), 'RGBA')
        strip = np.asarray(image.resize((strip_w, height), Image.Resampling.LANCZOS))
        return Image.fromarray(np.concatenate([strip[:, -1:], strip, strip[:, :1]], axis=1), 'RGBA')

    top = band(list(range(FLY_CORNER)))
    bottom = band(list(range(src_h - FLY_CORNER, src_h)))
    # The bottom gold is the stretched middle's last three rows (the drop shadow below takes the
    # bottom corner's rows): its own strip, kept at its three source rows, drawn at the middle's scale.
    low = src_h - FLY_CORNER - 3
    if (np.asarray(frames[0])[low:low + 3, FLY_CORNER:src_w - FLY_CORNER, 3] < 250).any():
        raise ValueError('flyover info: the button\'s bottom gold moved')
    line = band(list(range(low, low + 3)), 3)
    line_top = (low - FLY_CORNER) / (src_h - 2 * FLY_CORNER)
    art = Image.new('RGBA', (256, 128))
    rects = {}
    art.paste(top, (0, 0))
    rects['top'] = (0, 0, strip_w + 2, FLY_EDGE)
    art.paste(bottom, (0, FLY_EDGE + 2))
    rects['bottom'] = (0, FLY_EDGE + 2, strip_w + 2, FLY_EDGE)
    art.paste(line, (0, 2 * (FLY_EDGE + 2)))
    rects['line'] = (0, 2 * (FLY_EDGE + 2), strip_w + 2, 3)
    inside = Image.new('RGBA', (4, 4), FLY_ROW_INSIDE)
    art.paste(inside, (strip_w + 4, 0))
    rects['inside'] = (strip_w + 5, 1, 2, 2)
    # Short edges: phase k's left then right column, 4 x (4 + 26 + 4), 15 phases to a row.
    side_h = 2 * FLY_EDGE + FLY_SIDE_MID
    y0 = 2 * (FLY_EDGE + 2) + 4
    for k, image in enumerate(sides):
        sliced = fly_nine_slice(image, 16, side_h)
        x, y = 1 + (k % 15) * 10, y0 + 1 + (k // 15) * (side_h + 2)
        art.paste(sliced.crop((0, 0, FLY_EDGE, side_h)), (x, y))
        art.paste(sliced.crop((16 - FLY_EDGE, 0, 16, side_h)), (x + 5, y))
    rects['side'] = (1, y0 + 1, FLY_EDGE, side_h)
    # Right of the edges: the ring (a transparent texel round it: it is drawn turned), the flag, and
    # the emblem cell on whole 8x8 tiles (the race load copies an emblem file's tiles into it).
    ring, flag = fly_ring(), fly_flag()
    rects['ring'] = (161, 17, FLY_RING, FLY_RING)
    rects['flag'] = (161, 17 + FLY_RING + 2, FLY_EMBLEM, FLY_EMBLEM)
    rects['emblem'] = (224, 16, FLY_EMBLEM_CELL, FLY_EMBLEM_CELL)
    art.paste(ring, rects['ring'][:2])
    art.paste(flag, rects['flag'][:2])
    used = [(0, 0, strip_w + 2, 2 * (FLY_EDGE + 2) + 3), (strip_w + 4, 0, 4, 4), (1, y0 + 1, 15 * 10, 2 * (side_h + 2))]
    used += [(x - 1, y - 1, w + 2, h + 2) for x, y, w, h in (rects['ring'], rects['flag'])] + [rects['emblem']]
    for i, (x, y, w, h) in enumerate(used):
        if x + w > 256 or y + h > 128 or any(x < a + c and a < x + w and y < b + d and b < y + h for a, b, c, d in used[:i]):
            raise ValueError('flyover info: the frame art no longer fits 256x128')
    if rects['emblem'][0] % 8 or rects['emblem'][1] % 8:
        raise ValueError('flyover info: the emblem cell is not on whole tiles')
    # The strips at phase 0 against the rows' own frame (the same source, nine-sliced).
    whole = np.asarray(fly_nine_slice(frames[0], FLY_BOX_W, 4 * FLY_EDGE), np.int16)
    check = np.asarray(top.resize(((strip_w + 2) * 2, FLY_EDGE), Image.Resampling.BILINEAR), np.int16)
    print(f'Flyover info frame: border loop period {period_box:.2f} px, strip {strip_w} px; phase-0 top edge vs the '
          f'nine-sliced frame: mean difference {np.abs(whole[:FLY_EDGE, FLY_EDGE:FLY_EDGE + 200] - check[:, 2:202]).mean():.2f}')
    return art, rects, period_box, FLY_CORNER * scale, line_top


def flyover_info(lines, names, authors, music, root=ROOT, out=OUT):
    """The info box's glyph atlas (LA4) and frame art (RGBA8), and their header tables.
    Returns the two texture paths (packaged with the HUD's)."""
    import numpy as np
    from PIL import Image
    cups = fly_retail_cups(names, authors)
    chars = ''.join(sorted(set(''.join(names + authors + music + FLY_CUP_NAMES) + 'Music: ')))
    info, glyphs = font_glyphs(UI / 'Font/kart_kanji_font.brfnt', chars, preserve_ink='1')
    cell = info['cellH']
    baseline = info['baseline']
    images, metrics = {}, {}
    for size, px in enumerate(FLY_PX):
        s = px / cell
        for c, g in glyphs.items():
            a = np.asarray(g['image'].convert('RGBA'), np.float32)
            if not g['width'] or not a[..., 3].any():
                metrics[(size, c)] = (0, 0, 0, 0, round(g['advance'] * s * 16))
                continue
            rgba = np.zeros_like(a)
            rgba[..., :3] = a[..., :1]  # intensity: lerp(black, white), the board's colours
            rgba[..., 3] = a[..., 3]
            # The ink's fractional left edge kept: the glyph is drawn at a whole-pixel pen.
            x0 = g['left'] * s
            dx = int(np.floor(x0))
            w = int(np.ceil(x0 + g['width'] * s)) - dx
            big = Image.new('RGBA', (int(round(w / s)) + 2, cell))
            big.alpha_composite(Image.fromarray(rgba.astype(np.uint8), 'RGBA'), (int(round((x0 - dx) / s)), 0))
            image = big.resize((w, px), Image.Resampling.LANCZOS, box=(0, 0, w / s, cell))
            # Whole-pixel baseline: the cell's baseline lands at row round(baseline * s).
            images[(size, c)] = image
            metrics[(size, c)] = (dx, -round(baseline * s), w, px, round(g['advance'] * s * 16))
    atlas, rects = pack_atlas(images)
    if atlas.size != (256, 128):
        print(f'Flyover info glyph atlas {atlas.size}')
    font = texture_file(atlas, 'rr_hud_flyinfo_font', out, 'la4')
    art, art_rects, period, start, line_top = fly_art(root)
    art_path = texture_file(art, 'rr_hud_flyinfo_art', out, 'rgba8')
    emblems = fly_emblems(root, out)

    def ink(size, c, below):
        image = images.get((size, c))
        if image is None:
            return 0
        rows = np.nonzero(np.asarray(image)[..., 3].max(axis=1) > 64)[0]
        top = -round(baseline * FLY_PX[size] / cell)
        return int(top + (rows.max() + 1 if below else rows.min()))
    lines.append('// The race intro\'s course info box (tools/cook_rr_hud.py flyover_info, src/race_bottom_screen.cpp).')
    lines.append('// Glyph: atlas x, y, w, h; dx, dy: its picture from the pen and the baseline; advance in 1/16 px.')
    lines.append('struct RrFlyGlyph {char16_t c;unsigned char x,y,w,h;signed char dx,dy;unsigned short advance;};')
    lines.append('// A size: its glyphs (by character), cell px, cap top (H) and descender bottom (g) from the baseline.')
    lines.append('struct RrFlyFont {unsigned first,count,px;int capTop,descent;};')
    lines.append('struct RrFlyRect {unsigned short x,y,w,h;};')
    glyph_lines, fonts = [], []
    for size in range(len(FLY_PX)):
        first = len(glyph_lines)
        for c in sorted(glyphs):
            dx, dy, w, h, adv = metrics[(size, c)]
            x, y = rects[(size, c)][:2] if (size, c) in rects else (0, 0)
            escaped = '\\' + c if c in "'\\" else c if ord(c) < 128 else '\\u%04x' % ord(c)
            glyph_lines.append(f"{{u'{escaped}',{x},{y},{w},{h},{dx},{dy},{adv}}},")
        fonts.append(f'{{{first},{len(glyph_lines) - first},{FLY_PX[size]},{ink(size, "H", False)},{ink(size, "g", True)}}}')
    lines.append('inline constexpr RrFlyGlyph RrFlyGlyphs[]={')
    lines += glyph_lines
    lines.append('};')
    lines.append('inline constexpr RrFlyFont RrFlyFonts[2]={' + ','.join(fonts) + '}; // the name line, the credit lines')
    r = lambda t: '{%d,%d,%d,%d}' % t
    lines.append(f'inline constexpr const char* RrFlyFontTexture="{font}";inline constexpr unsigned RrFlyFontSize[2]={{{atlas.width},{atlas.height}}};')
    lines.append(f'inline constexpr const char* RrFlyArtTexture="{art_path}";inline constexpr unsigned RrFlyArtSize[2]={{{art.width},{art.height}}};')
    lines.append('// The frame: inside, the long edges\' periodic strips (one wrap texel each end), phase 0\'s short')
    lines.append('// edges (left; right 5 px on; phase k at +10 px x (k % 15), +(h + 2) px y (k / 15)), the medallion.')
    lines.append(f'inline constexpr RrFlyRect RrFlyInside{r(art_rects["inside"])},RrFlyTop{r(art_rects["top"])},'
                 f'RrFlyBottom{r(art_rects["bottom"])},RrFlySide{r(art_rects["side"])},RrFlyLine{r(art_rects["line"])};')
    lines.append(f'inline constexpr float RrFlyLineTop={line_top:.6f}f; // the bottom gold\'s top in the middle (0 top .. 1 bottom)')
    lines.append('// The medallion: its ring (a transparent texel round it), the flag (a course in no cup), the emblem cell (whole')
    lines.append('// 8x8 tiles: the race load copies emblem file n there; 0-9 the retail cups as RrFlyCup, 10 + k its Retro Rewind cup k).')
    lines.append(f'inline constexpr RrFlyRect RrFlyRing{r(art_rects["ring"])},RrFlyFlag{r(art_rects["flag"])},RrFlyEmblem{r(art_rects["emblem"])};')
    lines.append(f'inline constexpr unsigned RrFlyEmblemCount={len(emblems)};inline constexpr const char* RrFlyEmblemPath="textures/rr_hud_flyinfo_cup_%03u.t3x";')
    lines.append(f'inline constexpr unsigned RrFlyBoxW={FLY_BOX_W},RrFlyEdge={FLY_EDGE},RrFlyPhases={FLY_PHASES};')
    lines.append(f'inline constexpr float RrFlyPeriod={period:.4f}f; // box px per border loop period (the menus\' 40 frames)')
    lines.append(f'inline constexpr float RrFlyStripStart={start:.4f}f; // the long edges\' first box px in the period (the corner)')
    lines.append('inline constexpr const char* RrFlyCupNames[10]={' + ','.join(json.dumps(n) for n in FLY_CUP_NAMES) + '};')
    lines.append('// Per catalog course: its retail cup (0-7 races, 8-9 Wii/Retro Stages) or 255 (credits instead).')
    lines.append('inline constexpr unsigned char RrFlyCup[]={' + ','.join(map(str, cups)) + '};')
    lines.append('inline constexpr bool RrFlyAvailable=true;')
    widest = max(((sum(metrics[(0 if k == 0 else 1, ch)][4] for ch in text) / 16, text) for k, texts in
                  enumerate([names, authors, ['Music: ' + m for m in music if m], FLY_CUP_NAMES]) for text in texts), default=(0, ''))
    print(f'Flyover info: {len(glyphs)} glyphs at {FLY_PX} px ({atlas.width}x{atlas.height}), {sum(c != 255 for c in cups)} retail courses, '
          f'widest line {widest[0]:.0f} px ({widest[1]})')
    print(f'Flyover info medallion: {len(emblems)} cup emblems ({len(emblems) - len(FLY_CUP_ICONS)} Retro Rewind cups)')
    return [font, art_path] + emblems


FLY_FALLBACK = ['struct RrFlyGlyph {char16_t c;unsigned char x,y,w,h;signed char dx,dy;unsigned short advance;};',
                'struct RrFlyFont {unsigned first,count,px;int capTop,descent;};', 'struct RrFlyRect {unsigned short x,y,w,h;};',
                'inline constexpr RrFlyGlyph RrFlyGlyphs[1]{};', 'inline constexpr RrFlyFont RrFlyFonts[2]{};',
                'inline constexpr const char* RrFlyFontTexture="";inline constexpr unsigned RrFlyFontSize[2]{1,1};',
                'inline constexpr const char* RrFlyArtTexture="";inline constexpr unsigned RrFlyArtSize[2]{1,1};',
                'inline constexpr RrFlyRect RrFlyInside{},RrFlyTop{},RrFlyBottom{},RrFlySide{},RrFlyLine{};', 'inline constexpr float RrFlyLineTop=1.f;', 'inline constexpr RrFlyRect RrFlyRing{},RrFlyFlag{},RrFlyEmblem{};',
                'inline constexpr unsigned RrFlyEmblemCount=0;inline constexpr const char* RrFlyEmblemPath="";',
                'inline constexpr unsigned RrFlyBoxW=312,RrFlyEdge=4,RrFlyPhases=1;', 'inline constexpr float RrFlyPeriod=1.f,RrFlyStripStart=0.f;',
                'inline constexpr const char* RrFlyCupNames[10]{};', 'inline constexpr unsigned char RrFlyCup[1]={255};',
                'inline constexpr bool RrFlyAvailable=false;']


def ghost_diff(base, lines, paths):
    """The Time Trial ghost difference (retail CtrlRaceGhostDiffTime, USA
    0x808420e4; Retro Rewind loads it from PULtTime.brctr, variant
    TimeDiffGhost_0 for one ghost): layout game_image/digital_font_number,
    group flash_c_change (good_score, bad_score, invisible). Its text:
    message 9651 (faster: the minus glyph U+246D) or 9652 (U+246E plus) and
    TimerToTextInfo (USA 0x8083bc98) MM:SS,mmm as messages 9600-9611
    (U+2460-246B), kart_kanji_font glyphs; Online-TT-style VS adds "To <pos> "."""
    layout = parse_layout(UI / 'Race/game_image/blyt/digital_font_number.brlyt')
    control = base / 'game_image/ctrl/PULtTime.brctr'
    clips = controller_clips(control, layout, UI / 'Race/game_image/anim')
    emitted = []
    emit_layout('RrDiff', layout, clips, lambda name: -1, emitted)
    lines.extend(emitted)
    variants = controller_variants(control)
    place = variants['TimeDiffGhost_0']
    lines.append(f'inline constexpr RrHudPlace RrDiffPlace{{{place["x"]:.6f}f,{place["y"]:.6f}f,{place["sx"]:.6f}f,{place["sy"]:.6f}f}};')
    # Multi-ghost Time Trials (MultiGhostDiff.cpp): one control per raced ghost,
    # variants TimeDiffGhost_0-2 of the same PULtTime.brctr.
    places = [variants.get('TimeDiffGhost_%d' % i, place) for i in range(3)]
    lines.append('#define MKW_RR_DIFF_PLACES 1')
    lines.append('inline constexpr RrHudPlace RrDiffPlaces[3]={' + ','.join(
        f'{{{p["x"]:.6f}f,{p["y"]:.6f}f,{p["sx"]:.6f}f,{p["sy"]:.6f}f}}' for p in places) + '};')
    chars = ''.join(chr(c) for c in list(range(0x2460, 0x246C)) + [0x246D, 0x246E])
    # Online-TT-style VS (OTTGhostDiff, slower): BMG 0x2854 "To <position> " before the plus,
    # in the same font (RaceAssets Common.bmg, font attribute 1).
    chars += 'To 0123456789'
    info, glyphs = font_glyphs(UI / 'Font/kart_kanji_font.brfnt', chars)
    atlas, rects = pack_atlas({c: g['image'] for c, g in glyphs.items()})
    paths.append(texture_file(atlas, 'rr_hud_diff_font', OUT, 'la4'))
    lines.append('inline constexpr FlowGlyph RrDiffGlyphs[]={')
    for c in sorted(glyphs):
        x, y, w, _ = rects[c]
        g = glyphs[c]
        lines.append("{u'\\u%04x',%d,%d,%d,%d,%d}," % (ord(c), x, y, g['width'], g['left'], g['advance']))
    lines.append('};')
    lines.append(f'inline constexpr FlowFont RrDiffFont{{{len(paths) - 1},{atlas.width},{atlas.height},{info["cellH"]},{info["width"]},'
                 f'{info["height"]},{info["linefeed"]},RrDiffGlyphs,{len(glyphs)}}};')


def main():
    base = rr_menu_assets.race_assets()
    lines = ['#pragma once', '// Generated by tools/cook_rr_hud.py from Retro Rewind\'s RaceAssets.szs.',
             '#include <mkw/race_flow_layout.hpp>', 'namespace mkw {',
             'struct RrHudPlace {float x,y,sx,sy;};']
    if base is None:
        lines += ['inline constexpr bool RrHudAvailable=false;', 'inline constexpr const char* RrHudTextures[1]={""};',
                  'inline constexpr FlowLayoutDef RrSpeedoLayout{},RrInputLayout{},RrChukLayout{},RrInfoLayout{};',
                  'inline constexpr RrHudPlace RrSpeedoPlace{},RrInputPlace{},RrChukPlace{},RrInfoPlace{};',
                  'inline constexpr int RrSpeedoDigits[12]{};', 'inline constexpr FlowFont RrInfoFont{};',
                  'inline constexpr const char* RrCourseAuthors[1]={""};', 'inline constexpr const char* RrCourseMusic[1]={""};',
                  'inline constexpr const char* RrCourseExpert[1]={""};', 'inline constexpr FlowLayoutDef RrDiffLayout{};',
                  'inline constexpr RrHudPlace RrDiffPlace{};', 'inline constexpr FlowFont RrDiffFont{};', 'struct RrNameColour {unsigned char at,colour;};',
                  'inline constexpr RrHudPlace RrXtMessagePlace{};', 'inline constexpr const char* RrXtIrregularText="";',
                  'inline constexpr const char* RrXtTeamNames[6]={"","","","","",""};',
                  'inline constexpr unsigned RrCourseNameColours[1]={0};', 'inline constexpr RrNameColour RrNameColourRuns[1]={{255,0}};', *FLY_FALLBACK, '}', '']
        HEADER.write_text('\n'.join(lines))
        print('No Retro Rewind RaceAssets: no HUD controls')
        return
    (OUT / 'textures').mkdir(parents=True, exist_ok=True)
    textures, paths = {}, []

    def slot(name):
        if name not in textures:
            source = base / 'game_image/timg' / name
            if not source.is_file():
                # A texture the RaceAssets layout shares with the retail Race archive (ht_squareWhite_00).
                source = UI / 'Race/game_image/timg' / name
            textures[name] = len(paths)
            paths.append(texture_file(decode_tpl(source), 'rr_hud_' + Path(name).stem, OUT, 'rgba8'))
        return textures[name]

    for prefix, control, variant in CONTROLS:
        source = base / 'game_image/blyt' / (control + '.brlyt')
        layout = parse_layout(first_texture_only(source) if control == 'PULInputViewerChuk' else source)
        emitted = []
        emit_layout(prefix, layout, [], slot, emitted)
        lines += fixed_empty_arrays(emitted)
        place = controller_variants(base / 'game_image/ctrl' / (control + '.brctr'))[variant]
        lines.append(f'inline constexpr RrHudPlace {prefix}Place{{{place["x"]:.6f}f,{place["y"]:.6f}f,{place["sx"]:.6f}f,{place["sy"]:.6f}f}};')
    lines.append('inline constexpr int RrSpeedoDigits[12]={' + ','.join(str(slot(name)) for name in DIGITS) + '};')
    track_info(base, lines, paths)
    ghost_diff(base, lines, paths)
    lines.append('inline constexpr const char* RrHudTextures[]={' + ','.join(json.dumps(p) for p in paths) + '};')
    lines += ['inline constexpr bool RrHudAvailable=true;', '}', '']
    HEADER.write_text('\n'.join(lines))
    (OUT / 'rr-hud.json').write_text(json.dumps({'textures': paths + FLY_PATHS}, indent=1) + '\n')
    print(f'Retro Rewind HUD controls: {len(paths)} textures')


if __name__ == '__main__':
    main()
