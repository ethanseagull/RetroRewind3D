#!/usr/bin/env python3
"""Write the tables of how many mip levels each course texture may sample on
the 3DS: include/mkw/course_mip_caps.hpp for the 42 retail courses (in the
tree, numbers only) and, with --rr, include/mkw/rr_course_mip_caps.hpp for the
imported Retro Rewind tracks (a build-time header: it depends on the player's
pack).

The PICA200 sometimes picks a coarser mip level for whole patches of a
surface (console only; Azahar picks correctly). Where the levels differ
visibly the patches show, worst on roads: their edge lines bleed inward in
coarse levels. So:
  - road textures (TEX0 name contains "road" or "michi", the cook's road
    rule; not an indirect map) sample level 0 only, unless their original level 1 was retouched rather than
    just reduced from level 0 (Rainbow Road's distance art; Coconut Mall's
    and Funky Stadium's roads, which sparkle at level 0): those keep the
    levels they have;
  - high-contrast mortar textures (MORTAR) sample levels 0 and 1 only: their
    patches flickered on DS Peach Gardens' and Mario Circuit's castle walls.
    Their cap counts in the levels as loaded and holds whatever shape the
    cook gave them (ANY_SHAPE; ga_wall01 is cooked from 128x1024 to
    128x512); DIAG mortar-cap0.txt samples level 0 only, for the console A/B;
  - every other course texture samples at most the levels its TEX0 has; the
    world-mipmap cook builds chains down to 8 px.
Retro Rewind tracks name their textures freely, so there a road is also any
texture whose upward faces mostly lie on road collision (KCL road types,
race_map_bake.ROAD_TYPES, as generate_road_policy.py tests faces) and that
covers a real part of the course's road (KCL_ROAD). Same retouched rule.
Entries are numbers only (course id, texture index, level cap, TEX0 size).

usage: course_mip_caps.py SOURCE_ROOT
         retail table into this tree's include/mkw/course_mip_caps.hpp
       course_mip_caps.py --rr [--source SOURCE_ROOT] [--out HEADER] [--report JSON]
         Retro Rewind table; SOURCE_ROOT and the header default to this tree
         (the builder's source copy)
  SOURCE_ROOT  a build's source tree with assets/courses/<key>/course_model.brres,
               build/course-exports/course_NN/model.json and (--rr) course.kcl and
               the cooked sd-card/3ds/mkw-3ds/models/course_NN_MMM.gmdl parts
"""
import argparse, json, math, struct, sys
from pathlib import Path
import numpy as np
from PIL import Image
sys.path.insert(0, str(Path(__file__).resolve().parent))
import course_catalog
from course_catalog import courses
from cook_water_mipmaps import textures, levels

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'include/mkw/course_mip_caps.hpp'
RR_OUT = ROOT / 'include/mkw/rr_course_mip_caps.hpp'
RETOUCHED = 12  # mean |level 1 - box(level 0)| per channel above this: retouched, not a plain reduction
ROAD_WORDS = ('road', 'michi')  # cook_model.py's road rule
MORTAR = {('course_00', 't_renga_C06k'), ('course_00', 't_renga_W13k'),
          ('course_22', 'ga_wall01'), ('course_22', 'ng_renga'), ('course_22', 'ng_wall02')}
MORTAR_CAP = 1
ANY_SHAPE = 0x80  # maxLevel flag: the cap counts in the levels as loaded, any shape
# KCL road rule (Retro Rewind only): at least half of the texture's upward
# area on road collision, and at least 5% of the course's on-road area.
# Calibrated on the retail courses: it finds the named roads that carry the
# course (e.g. Mario Circuit's mainROAD_all_mip 0.67/0.89, Rainbow Road's
# r_road01 0.96/0.96) and the surfaces the name rule misses (Wario's Gold
# Mine's TR_senro01, DK Summit's senior_course36, Koopa Cape's s64_jimen).
KCL_ROAD = (0.5, 0.05)
GMDL_DIRS = ('sd-card/3ds/mkw-3ds', 'build/course-materials', 'build/course-water-feedback', 'build/rainbow-final')
GMDL_STRIDE = {3: 44, 4: 56, 5: 92}


def log2(n):
    return n.bit_length() - 1


def gmdl(path):
    """Submeshes (first index, index count, texture slot), texture names, positions, indices."""
    d = path.read_bytes()
    magic, version, nv, ni, ns, nt = struct.unpack_from('<4s5I', d)
    if magic != b'GMDL':
        raise ValueError(f'Not a GMDL: {path}')
    stride = GMDL_STRIDE[version]
    subs = [struct.unpack_from('<2Ii', d, 24 + i * stride) for i in range(ns)]
    at = 24 + ns * stride
    names = [d[at + 64 * i:at + 64 * (i + 1)].split(b'\0')[0].decode() for i in range(nt)]
    at += 64 * nt
    positions = np.frombuffer(d, np.dtype([('p', '<3f4'), ('rest', 'V32')]), count=nv, offset=at)['p'].astype(np.float64)
    indices = np.frombuffer(d, '<u2', count=ni, offset=at + 44 * nv).astype(np.int64)
    return subs, names, positions, indices


def on_road_area(source, course):
    """texture index -> [upward area on road collision, upward area], over the cooked parts."""
    from race_map_bake import kcl_triangles, ROAD_TYPES
    a, b, c, kind, normal = kcl_triangles(source / 'assets/courses' / course['key'] / 'course.kcl')
    keep = np.isin(kind, list(ROAD_TYPES)) & (normal[:, 1] > .2)
    road = np.stack((a[keep], b[keep], c[keep]), axis=1)
    step, bins = 1500.0, {}
    if len(road):
        low = np.floor(road[:, :, [0, 2]].min(axis=1) / step).astype(int)
        high = np.floor(road[:, :, [0, 2]].max(axis=1) / step).astype(int)
        for i in range(len(road)):
            for x in range(low[i, 0], high[i, 0] + 1):
                for z in range(low[i, 1], high[i, 1] + 1):
                    bins.setdefault((x, z), []).append(i)
    parts = {}
    for folder in GMDL_DIRS:  # the packaging overlay order (model_sources.LocalModels)
        for p in sorted((source / folder / 'models').glob(f"{course['prefix']}_[0-9][0-9][0-9].gmdl")):
            parts[p.name] = p
    out = {}
    for name in sorted(parts):
        subs, names, positions, indices = gmdl(parts[name])
        for first, count, slot in subs:
            if slot < 0:
                continue
            texture = int(names[slot].rsplit('_', 1)[1])
            tri = positions[indices[first:first + count - count % 3].reshape(-1, 3)]
            n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
            length = np.linalg.norm(n, axis=1)
            area = .5 * length
            up = (length > 1e-7) & (np.abs(n[:, 1]) >= .3 * length)
            centre = tri.mean(axis=1)
            on = np.zeros(len(tri), bool)
            key = np.floor(centre[:, [0, 2]] / step).astype(int)
            groups = {}
            for j in np.nonzero(up)[0]:
                groups.setdefault((key[j, 0], key[j, 1]), []).append(j)
            for cell, faces in groups.items():
                ids = bins.get(cell)
                if not ids:
                    continue
                ts, faces = road[ids], np.array(faces)
                p0 = ts[:, 0]; v = ts[:, 1] - p0; u = ts[:, 2] - p0
                det = v[:, 0] * u[:, 2] - u[:, 0] * v[:, 2]
                px = centre[faces, 0][:, None] - p0[None, :, 0]
                pz = centre[faces, 2][:, None] - p0[None, :, 2]
                with np.errstate(divide='ignore', invalid='ignore'):
                    sv = (px * u[None, :, 2] - u[None, :, 0] * pz) / det
                    su = (v[None, :, 0] * pz - px * v[None, :, 2]) / det
                    inside = (sv >= -1e-5) & (su >= -1e-5) & (sv + su <= 1.00001)
                    height = p0[None, :, 1] + sv * v[None, :, 1] + su * u[None, :, 1]
                    on[faces] = np.any(inside & (np.abs(height - centre[faces, 1][:, None]) <= 32), axis=1)
            total = out.setdefault(texture, [0.0, 0.0])
            total[0] += float(area[on].sum()); total[1] += float(area[up].sum())
    return out


def course_rows(source, c, kcl=False):
    """(course id, texture index, level cap, size) rows and what the rules chose."""
    brres = source / 'assets/courses' / c['key'] / 'course_model.brres'
    model = source / 'build/course-exports' / c['prefix'] / 'model.json'
    found = {'rows': [], 'roads': [], 'kcl_roads': [], 'kept': [], 'mortar': [], 'undecoded': []}
    if not brres.is_file() or not model.is_file():
        return found
    tex0 = textures(brres.read_bytes(), brres)
    road_area = on_road_area(source, c) if kcl else {}
    course_road = sum(a for a, _ in road_area.values()) or 1.0
    for index, t in enumerate(json.loads(model.read_text())['textures']):
        if t['name'] not in tex0:
            continue
        w, h, fmt, images, data = tex0[t['name']]
        if w & (w - 1) or h & (h - 1) or w < 8 or h < 8:
            continue
        cap = images - 1
        lower = t['name'].lower()
        tag = f"{c['prefix']}_{index:03d}"
        if (c['prefix'], t['name']) in MORTAR:
            found['rows'].append((c['id'], index, min(cap, MORTAR_CAP) | ANY_SHAPE, (log2(w) - 3) | (log2(h) - 3) << 4))
            found['mortar'].append(tag)
            continue
        named = any(word in lower for word in ROAD_WORDS)
        on, up = road_area.get(index, (0.0, 0.0))
        by_kcl = kcl and up > 0 and on / up >= KCL_ROAD[0] and on / course_road >= KCL_ROAD[1]
        if (named or by_kcl) and 'indirect' not in lower:
            retouched = False
            if images > 1:
                try:
                    first, second = levels(w, h, fmt, images, data, 2)
                except ValueError:  # palette formats: decoder has none here; treat as a plain reduction
                    found['undecoded'].append(tag)
                else:
                    box = np.asarray(first.resize(second.size, Image.BOX), float)[..., :3]
                    retouched = np.abs(box - np.asarray(second, float)[..., :3]).mean() > RETOUCHED
            if retouched:
                found['kept'].append(tag)
            else:
                cap = 0
                found['roads' if named else 'kcl_roads'].append(tag)
        found['rows'].append((c['id'], index, min(cap, 15), (log2(w) - 3) | (log2(h) - 3) << 4))
    return found


def retail(source, out=OUT):
    rows, roads, kept, mortar = [], 0, [], []
    for c in sorted(courses(retail_only=True), key=lambda c: c['id']):
        found = course_rows(source, c)
        rows += found['rows']; roads += len(found['roads']); kept += found['kept']; mortar += found['mortar']
    body = ',\n'.join('    {%d,%d,%d,0x%02x}' % r for r in rows)
    out.write_text(
        '#pragma once\n'
        '// Generated by tools/course_mip_caps.py from the course TEX0 headers; do not edit.\n'
        '// course_NN_MMM textures: the most mip levels the 3DS may sample (Texture::load).\n'
        '#include <cstdint>\n\n'
        'namespace mkw::courseMipCaps {\n'
        '// size: log2(TEX0 width)-3 | (log2(TEX0 height)-3)<<4. Sorted by course, index.\n'
        '// maxLevel 0x80: the low bits count in the levels as loaded, whatever the shape.\n'
        'struct Entry { std::uint8_t course, index, maxLevel, size; };\n'
        'inline constexpr Entry entries[] = {\n' + body + '\n};\n}\n', newline='\n')
    print(f'{len(rows)} textures, {roads} roads at level 0, retouched road levels kept: {", ".join(kept) or "none"}, '
          f'mortar at {MORTAR_CAP}: {", ".join(mortar) or "none"} -> {out}')


def retro_rewind(source, out, report):
    # The catalog of the tree being cooked (the builder's source copy holds the import).
    course_catalog.RR_CATALOG = source / 'data/retro-rewind/catalog.json'
    tracks = [c for c in courses() if c['id'] >= course_catalog.RETAIL]
    rows, per = [], {}
    for c in sorted(tracks, key=lambda c: c['id']):
        found = course_rows(source, c, kcl=True)
        rows += found['rows']
        per[c['prefix']] = {'name': c['name'], 'file': c['retro_rewind']['file'], 'textures': len(found['rows']),
                            'level0': sum(1 for r in found['rows'] if r[2] == 0),
                            **{k: v for k, v in found.items() if k != 'rows'}}
    assert all(r[0] < 0xffff and r[1] < 0xffff for r in rows)
    body = ''.join('    {%d,%d,%d,0x%02x},\n' % r for r in rows)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(
        '#pragma once\n'
        '// Generated by tools/course_mip_caps.py --rr from the imported Retro Rewind tracks; do not edit.\n'
        '// course_NNN_MMM textures (catalog ids from 42): the most mip levels the 3DS may sample.\n'
        '#include <cstdint>\n\n'
        'namespace mkw::rrCourseMipCaps {\n'
        '// As mkw::courseMipCaps. Sorted by course, index; the last entry is an end marker.\n'
        'struct Entry { std::uint16_t course, index; std::uint8_t maxLevel, size; };\n'
        'inline constexpr Entry entries[] = {\n' + body + '    {0xffff,0xffff,0xff,0}\n};\n}\n', newline='\n')
    if report:
        Path(report).write_text(json.dumps(per, indent=1) + '\n')
    count = lambda k: sum(len(p[k]) for p in per.values())
    print(f'{len(tracks)} tracks ({sum(1 for p in per.values() if p["textures"])} with textures), {len(rows)} textures, '
          f'{sum(p["level0"] for p in per.values())} at level 0; roads by name {count("roads")}, by KCL {count("kcl_roads")}, '
          f'retouched kept {count("kept")}, palette roads not decoded {count("undecoded")} -> {out}')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('source', nargs='?')
    parser.add_argument('--rr', action='store_true')
    parser.add_argument('--source', dest='source_opt')
    parser.add_argument('--out')
    parser.add_argument('--report')
    a = parser.parse_args()
    source = Path(a.source_opt or a.source or ROOT)
    if a.rr:
        retro_rewind(source, Path(a.out) if a.out else RR_OUT, a.report)
    else:
        if not (a.source or a.source_opt):
            parser.error('SOURCE_ROOT is required for the retail table')
        retail(source, Path(a.out) if a.out else OUT)


if __name__ == '__main__':
    main()
