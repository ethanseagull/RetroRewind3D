#!/usr/bin/env python3
"""Retro Rewind character skins, cooked like the retail garage.

Retro Rewind (Driver/CustomCharacters.cpp, Race/CustomCharacters.cpp) gives a
character skin slots 1-100: a slot exists when Scene/Model/Driver/<c>-<slot>.brres
does, and a race loads Race/Kart/<vehicle>-<c>-<slot>.szs in place of the
retail archive when it exists. tools/retro_rewind.py copies the player's skin
files into data/retro-rewind/character; this tool cooks every race archive
the way the garage stage cooks the retail ones (tools/cook_garage.py
cook_choice: the same parts, animation banks and materials), plus what the
later racer stages add per retail choice: the driver effect bank
(cook_driver_effects.py), the shadow volume (cook_vehicle_shadows.py), the
driver LOD (cook_racer_lod.py) and the vehicle LODs (cook_vehicle_lod.py,
the retail split-screen model with the skin's textures). The race pack then
welds and cache-orders them (tools/pack_racer_weld.py) like the retail racers.

Most skins only recolour: their textures, and often whole parts, equal the
retail ones byte for byte. Textures are stored once by content (a skin
model names the first texture with its bytes, retail ones first); a cooked
file equal to the retail choice's is not stored again but listed as an alias
of it (skins.json "aliases"; tools/pakpack.c gives the alias the same data).

Outputs: build/skins (models, textures, skins.json), build/skins-lod (an LOD
overlay for tools/pack_racer_lod.py) and include/mkw/skin_garage.hpp.
Each choice is cached in build/skins-work by its archive's hash and this
cook's code, so a rerun cooks only what changed.

    python3 tools/cook_rr_skins.py [--jobs N] [--only mr-1]
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
import multiprocessing
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from cook_roster import ROSTER  # noqa: E402
from cook_garage import VEHICLES  # noqa: E402
from gx_material import GMDL_SUBMESH_BYTES  # noqa: E402

SPAWN = multiprocessing.get_context('spawn')
SOURCE = ROOT / 'data/retro-rewind/character'
OUT = ROOT / 'build/skins'
OUT_LOD = ROOT / 'build/skins-lod'
WORK = ROOT / 'build/skins-work'
HEADER = ROOT / 'include/mkw/skin_garage.hpp'
MAX_SLOT = 100  # Driver::MAX_CUSTOM_CHARACTER_SLOTS
# DriverAnimation::load (src/animation.cpp) takes a driver bank of at most
# MaxMatrices (512); Rosalina slot 6's has 189 (race) and 378 (menu). A skin
# over it would keep the retail racer and character-page model.
MAX_BANK_MATRICES = 512  # DriverAnimation::MaxMatrices (include/mkw/animation.hpp)
# DriverAnimation::load takes a bank of at most 12 MiB (as the game expands it);
# Rosalina slot 6's bike driver banks are 16-17 MiB (189 matrices, ~1100 frames),
# her character-page bank 12.3 MiB (378 matrices): those are written as DSKM v9
# (affine_bank), 10-11 and 7 MiB.
MAX_BANK_BYTES = 12 * 1024 * 1024


def bank_problem(data):
    """Why DriverAnimation::load (src/animation.cpp) would refuse this DSKM, or None:
    its size, counts, and every clip's frame count (1-2000, duration = count)."""
    if len(data) > MAX_BANK_BYTES:
        return f'bank of {len(data) / 1048576:.1f} MiB (the game takes {MAX_BANK_BYTES >> 20})'
    if data[:4] != b'DSKM':
        return 'bank header'
    version, vertices, matrices, clips, shapes, faces = struct.unpack_from('<6I', data, 4)
    if not 2 <= version <= 9 or not matrices or matrices > MAX_BANK_MATRICES or not clips or clips > 64 or shapes > 64 or faces > 64:
        return f'bank counts v{version} matrices={matrices} clips={clips} shapes={shapes} faces={faces}'
    key_bytes = 48 if version >= 9 else 84
    cursor = (32 if version >= 5 else 28) + vertices * 28 + shapes * 8

    def entry(kind, frame_bytes, extra=0):
        nonlocal cursor
        if cursor + 44 > len(data):
            raise ValueError(f'{kind} past the end')
        name = data[cursor:cursor + 32].split(b'\0')[0].decode(errors='replace')
        duration, _, count = struct.unpack_from('<3I', data, cursor + 32)
        cursor += 44 + extra + count * frame_bytes
        if not 1 <= count <= 2000 or duration != count:
            raise ValueError(f'{kind} {name} of {count} frames')
    try:
        for _ in range(clips):
            entry('clip', matrices * key_bytes + shapes * 4)
        for _ in range(faces):
            entry('face clip', shapes * 4)
        if version >= 3:
            nodes, hair = struct.unpack_from('<2I', data, cursor + 4)
            cursor += 12 + nodes * 8
            for _ in range(hair):
                entry('hair clip', nodes * 84, nodes * 84)
        if version >= 4:
            uv, = struct.unpack_from('<I', data, cursor + 4)
            cursor += 8
            for _ in range(uv):
                entry('uv clip', shapes * 24)
    except (ValueError, struct.error) as error:
        return str(error)
    return None if cursor <= len(data) else 'bank past the end'


def bank_matrices(path):
    return struct.unpack_from('<I', path.read_bytes()[:16], 12)[0]


def derived_normal_error(bones):
    """The worst difference, relative to the matrix's size, between the stored
    normal matrices of keyframes (count x matrices x 21 floats) and what
    DriverAnimation's deriveNormal computes from their 3x4 matrices, in the
    game's float arithmetic (cofactors / determinant; the 3x3 itself when the
    determinant is 0 or not finite)."""
    import numpy as np
    m = bones.astype(np.float32)
    a, b, c, d, e, f, g, h, i = (m[..., k] for k in (0, 1, 2, 4, 5, 6, 8, 9, 10))
    with np.errstate(all='ignore'):
        det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
        scale = (np.float32(1) / np.where(det != 0, det, np.float32(1))).astype(np.float32)
        ok = (det != 0) & np.isfinite(scale)
        scale = np.where(ok, scale, np.float32(0)).astype(np.float32)
        inverse = [x * scale for x in (e * i - f * h, c * h - b * i, b * f - c * e, f * g - d * i, a * i - c * g, c * d - a * f,
                                       d * h - e * g, b * g - a * h, a * e - b * d)]
    derived = np.stack([inverse[col * 3 + row] for row in range(3) for col in range(3)], axis=-1)
    plain = np.stack([m[..., row * 4 + col] for row in range(3) for col in range(3)], axis=-1)
    derived = np.where(ok[..., None], derived, plain)
    stored = m[..., 12:21]
    if not (np.isfinite(derived).all() and np.isfinite(stored).all()):
        return float('inf')
    size = np.maximum(np.float32(1), np.abs(stored).max(axis=-1))
    return float((np.abs(derived - stored).max(axis=-1) / size).max()) if stored.size else 0.0


def affine_bank(data):
    """The bank as DSKM v9 (src/animation.cpp DriverAnimation::load): every clip
    keyframe keeps only each bone's 3x4 matrix (48 of its 84 bytes); the game
    derives the normal matrix (deriveNormal: the inverse transpose of the 3x3,
    the 3x3 itself when singular, as tools/export_driver.ts writes it). Only for
    a bank the game would refuse for its size; checked against the stored
    normals here. Everything after the clips stays as it is."""
    import numpy as np
    version, vertices, matrices, clips, shapes = struct.unpack_from('<5I', data, 4)
    if version >= 9:
        return data
    head = (32 if version >= 5 else 28) + vertices * 28 + shapes * 8
    out, cursor, frame, worst = [b'DSKM', struct.pack('<I', 9), data[8:head]], head, matrices * 84 + shapes * 4, 0.0
    for _ in range(clips):
        count = struct.unpack_from('<I', data, cursor + 40)[0]
        out.append(data[cursor:cursor + 44])
        cursor += 44
        block = np.frombuffer(data, np.uint8, count * frame, cursor).reshape(count, frame)
        bones = block[:, :matrices * 84].reshape(count, matrices, 84)
        out.append(np.concatenate([bones[:, :, :48].reshape(count, -1), block[:, matrices * 84:]], axis=1).tobytes())
        worst = max(worst, derived_normal_error(bones.copy().view('<f4').reshape(count, matrices, 21)))
        cursor += count * frame
    out.append(data[cursor:])
    if worst > 1e-3:
        raise ValueError(f'derived normal matrices differ by {worst:.3g}')
    return b''.join(out)
PROFILE_SOURCES = ['tools/cook_garage.py', 'tools/cook_model.py', 'tools/gx_material.py',
                   'tools/gx_samplers.py', 'tools/award_face_textures.py', 'tools/t3x_check.py', 'tools/cook_vehicle_lod.py',
                   'build/export_brres.mjs', 'build/export_driver.mjs']


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def sha_bytes(data):
    return hashlib.sha256(data).hexdigest()


def profile():
    # The code one choice's cook runs: the tools it calls and this file's own
    # cook functions (not the rest of it, so the pack-side steps can change
    # without cooking every skin again).
    import inspect
    h = hashlib.sha256()
    for name in PROFILE_SOURCES:
        h.update(name.encode() + b'\0' + (ROOT / name).read_bytes().replace(b'\r\n', b'\n'))
    for function in (cook_one, cook_skin, mixed_exporter):
        h.update(inspect.getsource(function).encode())
    h.update(repr(LENIENT).encode())
    return h.hexdigest()


def gmdl_textures(data):
    """(offset of the name table, texture names) of a GMDL."""
    magic, version, nv, ni, ns, nt = struct.unpack_from('<4s5I', data)
    if magic != b'GMDL':
        raise ValueError('not a GMDL')
    start = 24 + ns * GMDL_SUBMESH_BYTES[version]
    return start, [data[start + 64 * i:start + 64 * (i + 1)].split(b'\0')[0].decode() for i in range(nt)]


def slots():
    """{(stem, slot)}: Retro Rewind's characterTables (a menu model makes the slot)."""
    found = set()
    for path in (SOURCE / 'driver').glob('*.brres'):
        m = re.fullmatch(r'([a-z]+)-(\d+)\.brres', path.name)
        if m and 1 <= int(m.group(2)) <= MAX_SLOT:
            found.add((m.group(1), int(m.group(2))))
    return found


# Checks of export_driver.mjs that no retail driver trips and some skins do,
# with what the fallback exporter does instead.
LENIENT = [
    # Envelopes blending head (look) and body bones: such an envelope simply
    # doesn't turn with the head.
    ('throw new Error("Look subtree mixed envelope requires per-weight tracking")', 'continue'),
    # A facial PAT0 key naming a texture the skin's file lacks: that frame
    # keeps the material's own texture (-1, as for attached shapes).
    ('if (tex < 0) throw new Error("Missing facial texture");', ''),
]


# A clip of no frames (a CHR0, PAT0 or SRT0 whose frame count is 0) holds only
# constant values, which the Wii shows at frame 0; DriverAnimation::load takes
# 1-2000 frames (Mario slot 5's Standard Kart M and Luigi slot 3's Wild Wing:
# body "shake"; Funky Kong slot 5 on three bikes: driver "sjump_st"). Such a
# skin is cooked again with those clips one frame long, sampled at frame 0.
# Every other skin and all retail racers keep the exporter unchanged.
ZERO_FRAME = ('var controller = new AnimationController();',
              'for (const clip of [...archive.chr0, ...archive.pat0, ...archive.srt0]) if (clip.duration === 0) clip.duration = 1;' + chr(10) +
              'var controller = new AnimationController();')


def zero_frame_exporters():
    """{exporter file name: its ZERO_FRAME copy}, for export_driver.mjs and its LENIENT copy."""
    out = {}
    for name, source in (('export_driver.mjs', ROOT / 'build/export_driver.mjs'), ('export_driver_mixed.mjs', mixed_exporter())):
        text = source.read_text(encoding='utf-8')
        if text.count(ZERO_FRAME[0]) != 1:
            raise ValueError('export_driver.mjs changed: ' + ZERO_FRAME[0])
        text = text.replace(*ZERO_FRAME)
        target = WORK / name.replace('.mjs', '_zero.mjs')
        if not target.is_file() or target.read_text(encoding='utf-8') != text:
            target.write_text(text, encoding='utf-8')
        out[name] = target
    return out


def zero_profile(job):
    import inspect
    h = hashlib.sha256(job['profile'].encode())
    for function in (zero_frame_exporters, cook_zero_frame):
        h.update(inspect.getsource(function).encode())
    h.update(repr(ZERO_FRAME).encode())
    return 'zeroframe ' + h.hexdigest()


def zero_frame_banks(prefix):
    """The cooked banks of a choice with a clip of no frames."""
    return [p.name for p in sorted((WORK / 'raw' / prefix / 'models').glob('*.dskm'))
            if 'of 0 frames' in (bank_problem(p.read_bytes()) or '')]


def cook_zero_frame(job, lenient):
    """cook_skin (or cook_lenient) with the ZERO_FRAME exporters; job['profile'] is zero_profile's."""
    real_run = subprocess.run
    exporters = zero_frame_exporters()

    def run(argv, *rest, **kw):
        if isinstance(argv, list) and len(argv) > 1 and Path(str(argv[1])).name in exporters:
            argv = [argv[0], str(exporters[Path(str(argv[1])).name]), *argv[2:]]
        return real_run(argv, *rest, **kw)
    subprocess.run = run
    try:
        row = cook_lenient(job) if lenient else cook_skin(job)
    except Exception as error:  # noqa: BLE001
        print(f"FAILED skin {job['prefix']} (zero-frame clips): {error}", flush=True)
        return {'prefix': job['prefix'], 'failed': str(error)[-300:]}
    finally:
        subprocess.run = real_run
    row['zeroFrameClips'] = True
    return row


def mixed_exporter():
    """export_driver.mjs with the LENIENT changes, used only for a skin the
    retail exporter refuses; every other skin and all retail drivers use the
    exporter unchanged."""
    text = (ROOT / 'build/export_driver.mjs').read_text(encoding='utf-8')
    for check, replacement in LENIENT:
        if text.count(check) != 1:
            raise ValueError('export_driver.mjs changed: ' + check)
        text = text.replace(check, replacement)
    target = WORK / 'export_driver_mixed.mjs'
    if not target.is_file() or target.read_text(encoding='utf-8') != text:
        WORK.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding='utf-8')
    return target


# export_driver.mjs reads one extra clip file (MKW_ANIMATION_SOURCE); the
# menu skins may need two (the retail menu clips and the seated ones): the
# same exporter reading a "|"-separated list. One path behaves as before.
MULTI_SOURCE = ('if (process.env.MKW_ANIMATION_SOURCE) {' + chr(10) + '  const extraData = fs.readFileSync(process.env.MKW_ANIMATION_SOURCE);',
                'for (const extraPath of (process.env.MKW_ANIMATION_SOURCE ?? "").split("|").filter(Boolean)) {' + chr(10) +
                '  const extraData = fs.readFileSync(extraPath);')


def multi_exporter(lenient, zero=False):
    """export_driver.mjs (or its LENIENT copy) with MULTI_SOURCE, for the menu skins
    (zero: also ZERO_FRAME, for a menu file with a clip of no frames)."""
    source = mixed_exporter() if lenient else ROOT / 'build/export_driver.mjs'
    text = source.read_text(encoding='utf-8')
    if text.count(MULTI_SOURCE[0]) != 1:
        raise ValueError('export_driver.mjs changed: animation source')
    text = text.replace(*MULTI_SOURCE)
    if zero:
        if text.count(ZERO_FRAME[0]) != 1:
            raise ValueError('export_driver.mjs changed: ' + ZERO_FRAME[0])
        text = text.replace(*ZERO_FRAME)
    target = WORK / ('export_driver_menu' + ('_mixed' if lenient else '') + ('_zero' if zero else '') + '.mjs')
    if not target.is_file() or target.read_text(encoding='utf-8') != text:
        WORK.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding='utf-8')
    return target


def link(head, target):
    # A DSKL file (src/animation.cpp DriverAnimation::load): the bank's own
    # head (magic, counts, source vertices, shape ranges), then the pack entry
    # holding the rest; the game reads the two back to back.
    name = target.encode()
    return b'DSKL' + struct.pack('<II', len(head), len(name)) + name + head


def link_bank(name, data, blobs):
    # A unique driver bank as DSKL links: its .dskm and its compact opponent
    # .dsku (tools/pack_unlit_banks.py, which the skin pack does not run), each
    # pointing at a clip blob stored once for every bank with the same clips.
    from pack_unlit_banks import parse, compact, expand, same_except_normals
    version, vertices, _, _, shapes = struct.unpack_from('<5I', data, 4)
    if version >= 9:
        # A DSKM v9 (affine_bank) already holds keyframe matrices alone: the
        # opponent's .dsku names the same clips (no normals to drop).
        head = 32 + vertices * 28 + shapes * 8
        tail = data[head:]
        full = f'skinclip_{hashlib.sha256(tail).hexdigest()[:24]}.dskc'
        if blobs.setdefault(full, tail) != tail:
            raise ValueError('Clip blob hash collision: ' + full)
        return {name: link(data[:head], 'models/' + full), name[:-5] + '.dsku': link(data[:head], 'models/' + full)}
    clip_rows = parse(data)[3]
    head = clip_rows[0][0]
    tail = data[head:]
    key = hashlib.sha256(tail).hexdigest()[:24]
    dsku = compact(data)
    if dsku[4:head] != data[4:head]:
        raise ValueError('Compact bank head differs: ' + name)
    full, short = f'skinclip_{key}.dskc', f'skinclip_{key}.dscu'
    if full not in blobs:
        if not same_except_normals(data, expand(dsku)):
            raise ValueError('Compact bank does not round-trip: ' + name)
        blobs[full], blobs[short] = tail, dsku[head:]
    elif blobs[full] != tail or blobs[short] != dsku[head:]:
        raise ValueError('Clip blob hash collision: ' + key)
    return {name: link(data[:head], 'models/' + full), name[:-5] + '.dsku': link(dsku[:head], 'models/' + short)}


def cook_one(job):
    """One skin's race archive for one vehicle (a pool process); a skin that
    can't be cooked is reported and left to the retail vehicle."""
    try:
        return cook_skin(job)
    except Exception as error:  # noqa: BLE001
        print(f"FAILED skin {job['prefix']}: {error}", flush=True)
        return {'prefix': job['prefix'], 'failed': str(error)[-300:]}


# Skins only RR's files trip (none in retail): the stock cook is tried first
# (cook_one); a skin it refuses is cooked again with these repairs, applied
# only to it (cook_lenient). Their source is part of that skin's cache key.
def repair_brres(path):
    """MDL0 colour arrays whose header names no GX colour format (Daisy slot
    6: component count 0x03010300, type 2, in two arrays no shape draws;
    the Wii never reads them): RGBA8 there, so the parser accepts the file."""
    data = bytearray(path.read_bytes())
    fixed = 0
    at = data.find(b'MDL0')
    while at >= 0:
        sections = struct.unpack_from('>14i', data, at + 16)
        if sections[4] > 0:
            table = at + sections[4]
            count = struct.unpack_from('>I', data, table + 4)[0]
            for k in range(1, count + 1):
                header = table + struct.unpack_from('>i', data, table + 8 + 16 * k + 12)[0]
                components, kind = struct.unpack_from('>II', data, header + 20)
                if components > 1 or kind > 5:
                    struct.pack_into('>II', data, header + 20, 1, 5)
                    fixed += 1
        at = data.find(b'MDL0', at + 4)
    if fixed:
        path.write_bytes(bytes(data))
    return fixed


# export_brres.mjs with race albedo preferring a stage that does not sample
# a runtime light map (lm_0/lm_1): Rosalina slot 4's King Boo body samples
# lm_0 in its first TEX0 stage and its texture in a later one. For every
# material the stock exporter accepts, the same stage.
LIGHTMAP_ALBEDO = ('const surface = stages.find((s) => s.texMap < material.samplers.length && material.gxMaterial.texGens?.[s.texCoordId]?.source === 4 /* TEX0 */) ?? stages.find((s) => s.texMap === 0);',
                   'const tex0 = (s) => s.texMap < material.samplers.length && material.gxMaterial.texGens?.[s.texCoordId]?.source === 4 /* TEX0 */;' + chr(10) +
                   '    const surface = stages.find((s) => tex0(s) && !/^lm_' + chr(92) + 'd/.test(material.samplers[s.texMap].name)) ?? stages.find(tex0) ?? stages.find((s) => s.texMap === 0);')


def lightmap_exporter():
    text = (ROOT / 'build/export_brres.mjs').read_text(encoding='utf-8')
    if text.count(LIGHTMAP_ALBEDO[0]) != 1:
        raise ValueError('export_brres.mjs changed: race albedo')
    text = text.replace(*LIGHTMAP_ALBEDO)
    target = WORK / 'export_brres_albedo.mjs'
    if not target.is_file() or target.read_text(encoding='utf-8') != text:
        WORK.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding='utf-8')
    return target


def empty_part(source, out, prefix, retail):
    """A garage part whose skin model draws nothing (Baby Mario slot 5's Mini
    Beast: tyres and arm in the body model, the tyre models empty): one
    degenerate triangle of the retail part's first vertex, drawn as nothing,
    so the vehicle keeps its parts and wheel roles."""
    from cook_model import cook
    data = json.loads((retail / 'model.json').read_text())
    shape = next(s for m in data['models'] for s in m['shapes'])
    shape['vertices'] = [shape['vertices'][0]] * 3
    data['models'] = [{**data['models'][0], 'shapes': [shape]}]
    stand_in = Path(str(source) + '-empty')
    if stand_in.exists():
        shutil.rmtree(stand_in)
    shutil.copytree(retail, stand_in)
    (stand_in / 'model.json').write_text(json.dumps(data))
    return cook(stand_in, out, prefix, preserve_vertices=True)


def lenient_profile(job):
    import inspect
    h = hashlib.sha256(job['profile'].encode())
    for function in (repair_brres, lightmap_exporter, empty_part, cook_lenient):
        h.update(inspect.getsource(function).encode())
    h.update(repr(LIGHTMAP_ALBEDO).encode())
    return 'lenient ' + h.hexdigest()


def cook_lenient(job):
    """cook_skin with the repairs above for this skin only."""
    import unpack_szs
    import cook_garage
    real_unpack, real_cook, real_run = unpack_szs.unpack, cook_garage.cook, subprocess.run
    albedo = str(lightmap_exporter())
    retail_parts = ROOT / 'assets/garage-parts'
    repaired = []

    def unpack(source, output):
        real_unpack(source, output)
        for brres in sorted(Path(output).glob('*.brres')):
            if repair_brres(brres):
                repaired.append(brres.name)

    def cook(source, out, prefix, **kw):
        parts = real_cook(source, out, prefix, **kw)
        if not parts and not any(m['shapes'] for m in json.loads((Path(source) / 'model.json').read_text())['models']):
            stem = prefix[len(job['prefix']):]
            return empty_part(source, out, prefix, retail_parts / (job['retailPrefix'] + stem)) if stem else parts
        return parts

    def run(argv, *rest, **kw):
        if isinstance(argv, list) and len(argv) > 1 and str(argv[1]).endswith('export_brres.mjs'):
            argv = [argv[0], albedo, *argv[2:]]
        return real_run(argv, *rest, **kw)
    unpack_szs.unpack, cook_garage.cook, subprocess.run = unpack, cook, run
    try:
        row = cook_skin({**job, 'profile': lenient_profile(job)})
    finally:
        unpack_szs.unpack, cook_garage.cook, subprocess.run = real_unpack, real_cook, real_run
    row['lenient'] = {'repairedBrres': repaired}
    return row


def cook_job(job):
    """A pool job: the stock cook, else (a skin it refuses) the lenient one;
    a skin cooked leniently before goes straight there (its cache key). A
    choice whose banks have a clip of no frames is cooked again with
    cook_zero_frame (and next time goes straight there)."""
    cache = WORK / 'cache' / (job['prefix'] + '.json')
    zero = {**job, 'profile': zero_profile(job)}
    try:
        key = json.loads(cache.read_text()).get('key', '') if cache.is_file() else ''
    except ValueError:
        key = ''
    if key.endswith(zero['profile']) or key.endswith(lenient_profile(zero)):
        return cook_zero_frame(zero, not key.endswith(zero['profile']))
    row = cook_job_stock(job, cache)
    if not row.get('failed') and zero_frame_banks(job['prefix']):
        row = cook_zero_frame(zero, bool(row.get('lenient')))
    return row


def cook_job_stock(job, cache):
    try:
        lenient_cached = cache.is_file() and json.loads(cache.read_text()).get('key', '').endswith(lenient_profile(job))
    except ValueError:
        lenient_cached = False
    if not lenient_cached:
        row = cook_one(job)
        if not row.get('failed'):
            return row
    try:
        return cook_lenient(job)
    except Exception as error:  # noqa: BLE001
        print(f"FAILED skin {job['prefix']} (lenient): {error}", flush=True)
        return {'prefix': job['prefix'], 'failed': str(error)[-300:]}


def cook_skin(job):
    os.chdir(ROOT)
    # Skins keep their GX cull FRONT/ALL (tools/export_brres.ts sourceCull: Baby
    # Mario slot 5's back sprite); no retail racer uses either.
    os.environ['MKW_SOURCE_CULL'] = '1'
    real_run = subprocess.run
    mixed = []

    def run(argv, *rest, **kw):
        # A driver bank the exporter refuses: again with mixed head envelopes kept still.
        try:
            return real_run(argv, *rest, **kw)
        except subprocess.CalledProcessError:
            if isinstance(argv, list) and len(argv) > 1 and str(argv[1]).endswith('export_driver.mjs'):
                mixed.append(Path(argv[1]).name)
                return real_run([argv[0], str(WORK / 'export_driver_mixed.mjs'), *argv[2:]], *rest, **kw)
            raise
    subprocess.run = run
    from cook_garage import inspect_driver, inspect_kart, cook_choice
    from cook_model import cook
    from unpack_szs import unpack
    prefix, archive = job['prefix'], Path(job['archive'])
    key = sha(archive) + ' ' + job['profile']
    cache = WORK / 'cache' / (prefix + '.json')
    raw, lodraw = WORK / 'raw' / prefix, WORK / 'lodraw' / prefix
    if cache.is_file() and raw.is_dir():
        cached = json.loads(cache.read_text())
        if cached.get('key') == key:
            return cached['row']
    for folder in (raw, lodraw):
        if folder.exists():
            shutil.rmtree(folder)
        (folder / 'models').mkdir(parents=True)
        (folder / 'textures').mkdir(parents=True)
    folder = WORK / 'vehicles' / prefix.rstrip('_')
    if folder.exists():
        shutil.rmtree(folder)
    unpack(archive, folder)
    row = dict(driverIndex=job['driverIndex'], slot=job['vslot'], skin=job['slot'], driver=job['title'], driverSlug=job['slug'],
               name=job['vname'], prefix=prefix, character=job['character'], vehicle=job['vehicle'], bike=job['vehicle'] >= 18,
               seatY=job['seatY'], seatZ=job['seatZ'], archive=archive.relative_to(ROOT).as_posix(), archive_sha256=sha(archive),
               driver_sha256=sha(folder / 'driver_model.brres'), kart_sha256=sha(folder / 'kart_model.brres'),
               clips=inspect_driver(folder)['chr0'], parts=[m['model'] for m in inspect_kart(folder)['nodes']])
    row = cook_choice(row, raw, source_root=WORK / 'vehicles', export_root=WORK / 'parts' / prefix)
    node = str(ROOT / 'build/export_brres.mjs')
    # The driver bank with its effect roots (tools/cook_driver_effects.py),
    # which the race pack holds in place of the garage's.
    bank = raw / 'models' / (prefix + 'driver.dskm')
    subprocess.run(['node', str(ROOT / 'build/export_driver.mjs'), str(folder / 'driver_model.brres'), str(bank), 'model'],
                   check=True, capture_output=True, text=True)
    if bank.read_bytes()[:4] != b'DSKM':
        raise ValueError('Missing driver effect bank: ' + prefix)
    # The shadow volume (tools/cook_vehicle_shadows.py).
    destination = WORK / 'parts' / prefix / 'shadow'
    subprocess.run(['node', node, str(folder / 'kart_model.brres'), str(destination), 'shadow'],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    data = json.loads((destination / 'model.json').read_text())
    if not data['models'] or any(m['name'] != 'shadow' for m in data['models']):
        raise ValueError('Missing shadow model: ' + prefix)
    data['textures'] = []
    (destination / 'model.json').write_text(json.dumps(data) + '\n')
    parts = cook(destination, raw, prefix + 'shadow')
    if len(parts) != 1:
        raise ValueError('Shadow must fit one native model: ' + prefix)
    shutil.copyfile(raw / 'models' / (parts[0]['name'] + '.gmdl'), raw / 'models' / (prefix + 'shadow.gmdl'))
    row['models'].append(prefix + 'shadow')
    # The driver LOD (tools/cook_racer_lod.py), unless the retail one is the same.
    row['lods'] = []
    row['driverLodRetail'] = row['driver_sha256'] == job['retailDriverSha256']
    if not row['driverLodRetail']:
        digest = row['driver_sha256']
        destination = WORK / 'parts' / prefix / 'driver_lod'
        subprocess.run(['node', node, str(folder / 'driver_model.brres'), str(destination), 'model_lod'],
                       check=True, stdout=subprocess.DEVNULL, env={**os.environ, 'MKW_RACE_MATERIALS': '1'})
        data = json.loads((destination / 'model.json').read_text())
        if len(data['models']) == 1:
            shapes = data['models'][0]['shapes']
            used = sorted({s[k] for s in shapes for k in ['texture', 'secondary'] if s[k] >= 0})
            for s in shapes:
                for k in ['texture', 'secondary']:
                    if s[k] >= 0:
                        s[k] = used.index(s[k])
            data['textures'] = [data['textures'][i] for i in used]
            (destination / 'model.json').write_text(json.dumps(data))
            parts = cook(destination, lodraw, 'lod_' + digest[:16])
            if len(parts) != 1:
                raise ValueError('Driver LOD must fit one model: ' + prefix)
            shutil.copyfile(lodraw / 'models' / (parts[0]['name'] + '.gmdl'), lodraw / 'models' / (prefix + 'driver_lod.gmdl'))
            row['lods'].append(prefix + 'driver_lod')
    # The vehicle LODs (tools/cook_vehicle_lod.py): the retail split-screen
    # model with this skin's textures, unless the skin keeps the retail kart.
    row['vehicleLodRetail'] = row['kart_sha256'] == job['retailKartSha256']
    if not row['vehicleLodRetail']:
        from cook_vehicle_lod import cook_digest
        brres = Path(job['retailLodSource'])
        override = folder / 'kart_model.brres'
        digest = hashlib.sha256(brres.read_bytes() + override.read_bytes()).hexdigest()
        built = cook_digest(WORK / 'vlod', lodraw, digest, brres, override, row['bike'])
        for role, value in built.items():
            if role == 'separate_wheels':
                continue
            name = prefix + role.replace('_rear', '') + '_lod' + ('_rear' if role.endswith('_rear') else '')
            shutil.copyfile(value[0], lodraw / 'models' / (name + '.gmdl'))
            row['lods'].append(name)
    row['mixedLookEnvelopes'] = bool(mixed)
    WORK.joinpath('cache').mkdir(parents=True, exist_ok=True)
    cache.write_text(json.dumps({'key': key, 'row': row}, indent=1) + '\n')
    print(f"Cooked skin {job['stem']}-{job['slot']} {row['name']}", flush=True)
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--only', help='one skin, e.g. mr-1 (a probe; writes no header)')
    args = parser.parse_args()
    os.chdir(ROOT)
    garage = json.loads((ROOT / 'build/roster/models/garage.json').read_text())['choices']
    retail = {(r['character'], r['vehicle']): r for r in garage}
    display = (ROOT / 'assets/common/kartDriverDispParam.bin').read_bytes()
    lod_receipt = {r['prefix']: r for r in json.loads((ROOT / 'build/vehicle-lod-cook/receipt.json').read_text())}
    present = slots()
    stamp = profile()
    jobs = []
    for driver in ROSTER:
        slug, title, character, stem, size = driver
        for slot in sorted(s for c, s in present if c == stem):
            if args.only and args.only != f'{stem}-{slot}':
                continue
            for vslot, (vehicle, vname, vstem) in enumerate(VEHICLES[size]):
                archive = SOURCE / 'race' / f'{vstem}-{stem}-{slot}.szs'
                if not archive.is_file():
                    continue
                r = retail[(character, vehicle)]
                seat_y, seat_z = struct.unpack_from('>2f', display, 8 + (vehicle * 48 + character) * 56)
                lod_archive = Path(lod_receipt[r['prefix']]['archive']).stem
                jobs.append(dict(prefix=f'{slug}_s{slot}_{vstem}_', archive=str(archive), profile=stamp, driverIndex=ROSTER.index(driver),
                                 vslot=vslot, slot=slot, title=title, slug=slug, stem=stem, vname=vname, character=character,
                                 vehicle=vehicle, vstem=vstem, seatY=seat_y, seatZ=seat_z, retailPrefix=r['prefix'],
                                 retailDriverSha256=r['driver_sha256'], retailKartSha256=r['kart_sha256'],
                                 retailLodSource=str(ROOT / 'build/vehicle-lod-cook/archives' / lod_archive / 'kart_model.brres')))
    mixed_exporter()
    if jobs:
        with ProcessPoolExecutor(max_workers=max(1, args.jobs), mp_context=SPAWN) as pool:
            rows = list(pool.map(cook_job, jobs))
    else:
        rows = []
    failed = [r for r in rows if r.get('failed')]
    affine = {}
    for i, (job, row) in enumerate(zip(jobs, rows)):
        bank = WORK / 'raw' / job['prefix'] / 'models' / (job['prefix'] + 'driver.dskm')
        if not row.get('failed') and bank_matrices(bank) > MAX_BANK_MATRICES:
            rows[i] = {'prefix': job['prefix'], 'failed': f'driver bank of {bank_matrices(bank)} matrices (the game takes {MAX_BANK_MATRICES})'}
        # Every bank as the game checks it: a skin it would refuse races the retail racer.
        # A bank over the size limit is written as DSKM v9 (affine_bank) first.
        if not rows[i].get('failed'):
            for name in [job['prefix'] + 'driver'] + list(row['animationBanks']):
                data = (WORK / 'raw' / job['prefix'] / 'models' / (name + '.dskm')).read_bytes()
                problem = bank_problem(data)
                if problem and len(data) > MAX_BANK_BYTES:
                    try:
                        data = affine[(job['prefix'], name)] = affine_bank(data)
                        problem = bank_problem(data)
                    except ValueError as error:
                        problem = f'{problem}; as v9: {error}'
                if problem:
                    rows[i] = {'prefix': job['prefix'], 'failed': f'{name}.dskm: {problem}'}
                    break
    failed = [r for r in rows if r.get('failed')]
    keep = [(j, r) for j, r in zip(jobs, rows) if not r.get('failed')]
    jobs, rows = [j for j, _ in keep], [r for _, r in keep]
    if args.only:
        print(json.dumps({'cooked': len(rows), 'failed': len(failed)}))
        return
    for folder in (OUT, OUT_LOD):
        if folder.exists():
            shutil.rmtree(folder)
        (folder / 'models').mkdir(parents=True)
        (folder / 'textures').mkdir(parents=True)
    # Textures by content: the retail racers' first, then each new one under
    # the first skin name that has it.
    canonical = {}
    for r in garage:
        for name in r['models']:
            for texture in gmdl_textures((ROOT / 'build/roster/models' / (name + '.gmdl')).read_bytes())[1]:
                canonical.setdefault(sha(ROOT / 'build/roster/textures' / (texture + '.t3x')), texture)
    retail_names = set(canonical.values())
    aliases, stored, blobs = {}, {'models': 0, 'textures': 0, 'lod': 0, 'clips': 0}, {}

    retail_hashes = {}

    def retail_sha(path):
        if path not in retail_hashes:
            retail_hashes[path] = sha(path)
        return retail_hashes[path]

    def retail_file(job, name):
        """The file the race pack holds under the retail choice's name for this part."""
        part = name[len(job['prefix']):]
        target = job['retailPrefix'] + part
        if part == 'shadow.gmdl':
            return target, ROOT / 'build/vehicle-shadows/models' / target
        if part == 'driver.dskm':
            return target, ROOT / 'build/driver-effects/models' / target
        return target, ROOT / 'build/roster/models' / target

    for job, row in zip(jobs, rows):
        prefix, raw = job['prefix'], WORK / 'raw' / job['prefix']
        final = {}
        for name in row['models']:
            data = bytearray((raw / 'models' / (name + '.gmdl')).read_bytes())
            start, names = gmdl_textures(data)
            for i, texture in enumerate(names):
                source = raw / 'textures' / (texture + '.t3x')
                digest = sha(source)
                if digest not in canonical:
                    canonical[digest] = texture
                    shutil.copyfile(source, OUT / 'textures' / (texture + '.t3x'))
                    stored['textures'] += source.stat().st_size
                data[start + 64 * i:start + 64 * (i + 1)] = canonical[digest].encode().ljust(64, b'\0')
            final[name + '.gmdl'] = bytes(data)
        for name in [*row['animationBanks'], prefix + 'driver']:
            final[name + '.dskm'] = affine.get((prefix, name)) or (raw / 'models' / (name + '.dskm')).read_bytes()
        if any(p == prefix for p, _ in affine):
            row['affineBanks'] = sorted(name for p, name in affine if p == prefix)
        same = {}
        for name, data in final.items():
            target, path = retail_file(job, name)
            same[name] = target if path.is_file() and len(data) == path.stat().st_size and retail_sha(path) == sha_bytes(data) else None
        for name, data in final.items():
            bank = name[:-5] + '.dskm' if name.endswith('.gmdl') else None
            alias = same[name] and (not bank or bank not in final or same[bank])
            if alias:
                aliases['models/' + name] = 'models/' + same[name]
                if name.endswith('driver.dskm'):
                    aliases['models/' + name[:-5] + '.dsku'] = 'models/' + same[name][:-5] + '.dsku'
            elif name.endswith('driver.dskm'):
                # A driver bank's clips (bone matrices per frame, 95% of it) are
                # shared by many skins: stored once, linked (DSKL).
                for linked, blob in link_bank(name, data, blobs).items():
                    (OUT / 'models' / linked).write_bytes(blob)
                    stored['models'] += len(blob)
            else:
                (OUT / 'models' / name).write_bytes(data)
                stored['models'] += len(data)
        # LODs: the retail choice's when the source is the same.
        lodraw = WORK / 'lodraw' / prefix
        retail_lods = []
        if row['driverLodRetail']:
            retail_lods.append('driver_lod')
        if row['vehicleLodRetail']:
            retail_lods += [p for p in ('body_lod', 'body_lod_rear', 'handle_lod', 'handle_lod_rear')
                            if (ROOT / 'build/racer-lod/models' / (job['retailPrefix'] + p + '.gmdl')).is_file()]
        for part in retail_lods:
            aliases[f'models/{prefix}{part}.gmdl'] = f"models/{job['retailPrefix']}{part}.gmdl"
        for name in row['lods']:
            data = (lodraw / 'models' / (name + '.gmdl')).read_bytes()
            (OUT_LOD / 'models' / (name + '.gmdl')).write_bytes(data)
            stored['lod'] += len(data)
            for texture in gmdl_textures(data)[1]:
                target = OUT_LOD / 'textures' / (texture + '.t3x')
                if not target.is_file():
                    shutil.copyfile(lodraw / 'textures' / (texture + '.t3x'), target)
                    stored['lod'] += target.stat().st_size
    for name, blob in blobs.items():
        (OUT / 'models' / name).write_bytes(blob)
        stored['clips'] += len(blob)
    # Every alias names a retail entry the race pack holds.
    for name, target in aliases.items():
        if not target.startswith('models/'):
            raise ValueError('Invalid skin alias: ' + name)
    by_stem = {d[3]: d[2] for d in ROSTER}
    slot_list = {}
    for stem, slot in present:
        if stem in by_stem:
            slot_list.setdefault(by_stem[stem], set()).add(slot)
    menu = cook_menu(present, args.jobs)
    map_icons = cook_map_icons(present, by_stem)
    texts = skin_texts(present, by_stem)
    balloons = cook_balloon_names(texts)
    receipt = {'version': 1, 'profile': stamp, 'menu': menu, 'choices': rows, 'aliases': dict(sorted(aliases.items())),
               'names': {f'{c}:{s}': {'name': n, 'author': a} for (c, s), (n, a) in sorted(texts.items())},
               'slots': {str(c): sorted(s) for c, s in sorted(slot_list.items())}, 'storedBytes': stored,
               'retailTextures': len(retail_names), 'failed': failed, 'mapIcons': map_icons,
               'mixedLookEnvelopes': [r['prefix'] for r in rows if r.get('mixedLookEnvelopes')]}
    (OUT / 'skins.json').write_text(json.dumps(receipt, indent=1) + '\n')
    write_header(rows, slot_list, menu['models'], texts, balloons, custom_clip_table(rows))
    print(f'{len(rows)} skin choices in {len(slot_list)} characters: models {stored["models"] / 1e6:.1f} MB, '
          f'textures {stored["textures"] / 1e6:.1f} MB, LODs {stored["lod"] / 1e6:.1f} MB stored; {len(aliases)} aliases; '
          f'{len(failed)} failed, {len(receipt["mixedLookEnvelopes"])} with mixed head envelopes', flush=True)


MENU_DRIVERS = ['mr', 'lg', 'pc', 'ys', 'bmr', 'bpc', 'ko', 'nk', 'wr', 'wl', 'dk', 'kp', 'bds', 'blg', 'ca', 'ds', 'dd', 'ka', 'bk',
                'fk', 'kt', 'rs', 'kk', 'jr']  # tools/cook_menu_models.py DRIVERS, by stem


def allkart_files(stem, slot):
    """{name: bytes} of the skin's Scene/Model/Kart/<c>-<slot>-allkart.szs, or {}."""
    from retro_rewind import yaz0_expand
    path = SOURCE / 'allkart' / f'{stem}-{slot}-allkart.szs'
    if not path.is_file():
        return {}
    data = yaz0_expand(path.read_bytes())
    if data[:4] != b'U\xaa8-':
        return {}
    root = struct.unpack_from('>I', data, 4)[0]
    count = struct.unpack_from('>I', data, root + 8)[0]
    strings, files = root + count * 12, {}
    for i in range(1, count):
        info, offset, size = struct.unpack_from('>III', data, root + i * 12)
        if not info >> 24:
            start = strings + (info & 0xffffff)
            files[data[start:data.index(0, start)].decode('latin1')] = data[offset:offset + size]
    return files


def menu_seated_clips(stem, slot):
    """The skin's own driver_anim.brres (from its allkart) staged as a file, or
    None when the skin has no allkart or it equals the retail one."""
    clips = allkart_files(stem, slot).get('driver_anim.brres')
    retail = ROOT / 'assets/menu-models/Kart' / stem / 'driver_anim.brres'
    if not clips or (retail.is_file() and retail.read_bytes() == clips):
        return None
    staged = WORK / 'menu-src' / 'Kart' / f'{stem}-{slot}' / 'driver_anim.brres'
    staged.parent.mkdir(parents=True, exist_ok=True)
    if not staged.is_file() or staged.read_bytes() != clips:
        staged.write_bytes(clips)
    return staged


def cook_menu_one(job):
    """One skin's character-page model (Scene/Model/Driver/<c>-<slot>.brres), as
    tools/cook_menu_models.py cooks the retail ones: sel_wait idle, the seated
    clips from the skin's own Scene/Model/Kart/<c>-<slot>-allkart.szs
    driver_anim.brres (Driver/CustomCharacters.cpp LoadKartArchive loads that
    archive in place of the retail allkart when it exists), else the retail
    Kart/<c>/driver_anim.brres."""
    os.chdir(ROOT)
    os.environ['MKW_SOURCE_CULL'] = '1'  # as cook_skin
    from cook_model import cook
    try:
        source, prefix, stem = Path(job['source']), job['prefix'], job['stem']
        raw = WORK / 'menu-raw' / prefix
        if raw.exists():
            shutil.rmtree(raw)
        export = WORK / 'menu-export' / prefix
        # A skin whose file has no menu clips (Mario slot 3 in 6.13.5: no
        # sel_wait) is cooked in its bind pose, and stays in it on the
        # character page and when chosen (bind_pose_clips below).
        own_clips = b'sel_wait' in source.read_bytes()
        # The exporter gives a menu model the retail menu-driver materials (GX
        # lighting channel with the lm_0/lm_1 light textures, retail_lighting.ts)
        # only for a source under a Driver/ or Kart/ folder, as the retail
        # assets/menu-models/Driver/<c>.brres are; from data/.../character/driver/
        # every lit skin material fell back to its flat albedo times the vertex
        # colour, so white bodies (ghosts, King Boos) came out grey on the
        # character and vehicle pages. Export a copy under Driver/.
        staged = WORK / 'menu-src' / 'Driver' / source.name
        staged.parent.mkdir(parents=True, exist_ok=True)
        if not staged.is_file() or staged.read_bytes() != source.read_bytes():
            shutil.copyfile(source, staged)
        source = staged
        subprocess.run(['node', str(ROOT / 'build/export_brres.mjs'), str(source), str(export), 'model',
                        *(['sel_wait', '0'] if own_clips else [])],
                       check=True, capture_output=True, text=True, env={**os.environ, 'MKW_MENU_MATERIALS': '1'})
        parts = cook(export, raw, prefix, max_texture=256, preserve_vertices=True)
        if len(parts) != 1:
            raise ValueError('Menu animation needs one bounded model: ' + prefix)
        env = os.environ.copy()
        # The retail menu driver files of Peach, Daisy and Rosalina are <c>_menu.brres.
        retail_driver = ROOT / 'assets/menu-models/Driver' / f'{stem}.brres'
        if not retail_driver.is_file():
            retail_driver = ROOT / 'assets/menu-models/Driver' / f'{stem}_menu.brres'
        def bind_pose_clips(retail, staged):
            # Retail MenuModelBRRESHandle::LoadDriverModel (PAL 8081e78c) binds
            # sel_wait and sel_gut from the menu file itself and links an empty
            # AnmHolder (ModelDirector::LinkEmptyAnm 8055e274) for a clip the
            # file lacks; MenuDriverModel::Init (8082f8f8) skips empty holders.
            # So RR shows such a skin still, in its bind pose, on the character
            # page and when chosen (Dolphin frames of RR 6.13.5 Mario slot 3,
            # Driver/CustomCharacters.cpp LoadDriverBRRES). The retail
            # character's CHR0 clips with no bone tracks give that pose under
            # the clip names the menu plays: sel_wait one frame long, sel_gut at
            # its length (the confirmation hold, which RR keeps). A clip, not
            # none, brings the model back from the vehicle page's seated pose.
            data = bytearray(retail.read_bytes())
            u32 = lambda o: struct.unpack_from('>I', data, o)[0]

            def entries(group):
                for i in range(u32(group + 4)):
                    e = group + 24 + i * 16
                    name = group + u32(e + 8)
                    yield data[name:data.index(0, name)].decode('latin1'), group + u32(e + 12)
            for name, group in list(entries(struct.unpack_from('>H', data, 12)[0] + 8)):
                if name != 'AnmChr(NW4R)':
                    continue
                for clip, chr0 in list(entries(group)):
                    info = chr0 + (0x18 if u32(chr0 + 8) >= 5 else 0x14)
                    struct.pack_into('>I', data, chr0 + u32(chr0 + 0x10) + 4, 0)  # node dictionary: no entries
                    struct.pack_into('>H', data, info + 0xa, 0)  # node count
                    if clip == 'sel_wait':
                        struct.pack_into('>H', data, info + 8, 1)  # frames
            staged.parent.mkdir(parents=True, exist_ok=True)
            if not staged.is_file() or staged.read_bytes() != data:
                staged.write_bytes(bytes(data))
            return staged
        extras = [] if own_clips else [bind_pose_clips(retail_driver, WORK / 'menu-src' / 'BindPose' / retail_driver.name)]
        # The seated clips (kart-wait, bike-wait...) are authored for the skin's own
        # skeleton; the retail character's, bound by bone name to a skin with other
        # bones (Goku on King Boo, Lubba and Petey Piranha on Dry Bowser), posed it
        # wrongly from the vehicle page on.
        seated = menu_seated_clips(stem, job['slot'])
        extras.append(seated or ROOT / 'assets/menu-models/Kart' / stem / 'driver_anim.brres')
        extras = [str(e) for e in extras if e.is_file()]
        if extras:
            env['MKW_ANIMATION_SOURCE'] = '|'.join(extras)
        bank = raw / 'models' / (prefix + '.dskm')
        command = ['node', str(multi_exporter(False)), str(source), str(bank), 'model']
        result = subprocess.run(command, capture_output=True, text=True, env=env)
        lenient = bool(result.returncode)
        if lenient:
            command[1] = str(multi_exporter(True))
            result = subprocess.run(command, check=True, capture_output=True, text=True, env=env)
        # As the race banks (cook_zero_frame, affine_bank): a file with a clip of
        # no frames (Pauline slot 3's sel_wait uv clip) is exported again with
        # that clip one frame long, sampled at frame 0; a bank over the game's
        # size (Rosalina slot 6's, 378 matrices) is written as DSKM v9.
        zero = 'of 0 frames' in (bank_problem(bank.read_bytes()) or '')
        if zero:
            command[1] = str(multi_exporter(lenient, zero=True))
            result = subprocess.run(command, check=True, capture_output=True, text=True, env=env)
        if json.loads(result.stdout)['vertices'] != parts[0]['vertices']:
            raise ValueError('Menu animation/model vertex order mismatch: ' + prefix)
        data = bank.read_bytes()
        affine = len(data) > MAX_BANK_BYTES
        if affine:
            data = affine_bank(data)
            bank.write_bytes(data)
        problem = bank_problem(data)
        if problem:
            raise ValueError(f'menu bank {problem}')
        return {'prefix': prefix, 'model': parts[0]['name'], **({'ownSeatedClips': True} if seated else {}),
                **({'zeroFrameClips': True} if zero else {}), **({'affineBank': True} if affine else {})}
    except Exception as error:  # noqa: BLE001
        print(f"FAILED menu skin {job['prefix']}: {error}", flush=True)
        return {'prefix': job['prefix'], 'failed': str(error)[-300:]}


# tools/cook_menu_models.py WEIGHTS and MACHINES: the menu driver's weight class
# (s/m/l file prefix) and the vehicle page's 12 choices.
MENU_WEIGHTS = [1, 1, 1, 1, 0, 0, 0, 0, 2, 2, 2, 2, 0, 0, 1, 1, 1, 0, 2, 2, 2, 2, 0, 1]
MENU_MACHINES = ['df_kart', 'a_kart', 'b_kart', 'df_bike', 'a_bike', 'b_bike',
                 'c_kart', 'd_kart', 'e_kart', 'c_bike', 'd_bike', 'e_bike']


def cook_menu_machine(job):
    """One skin vehicle of the vehicle page, as tools/cook_menu_models.py
    machine_record cooks the retail ones (ui_machine_<i>_<choice>), from the
    skin's allkart: ui_machine_<i>_<choice>_s<slot>."""
    os.chdir(ROOT)
    os.environ['MKW_SOURCE_CULL'] = '1'  # as cook_skin
    from cook_model import cook
    try:
        prefix = job['prefix']
        # Under a Kart/ folder: the exporter's menu lighting (as the retail sources).
        staged = WORK / 'menu-src' / 'Kart' / f"{job['stem']}-{job['slot']}" / job['name']
        staged.parent.mkdir(parents=True, exist_ok=True)
        data = allkart_files(job['stem'], job['slot'])[job['name']]
        if not staged.is_file() or staged.read_bytes() != data:
            staged.write_bytes(data)
        raw = WORK / 'menu-raw' / prefix
        if raw.exists():
            shutil.rmtree(raw)
        export = WORK / 'menu-export' / prefix
        subprocess.run(['node', str(ROOT / 'build/export_brres.mjs'), str(staged), str(export), 'menu'],
                       check=True, capture_output=True, text=True, env={**os.environ, 'MKW_MENU_MATERIALS': '1'})
        parts = cook(export, raw, prefix, max_texture=256)
        if len(parts) != 1:
            raise ValueError('Expected one bounded menu machine: ' + prefix)
        return {'prefix': prefix, 'model': parts[0]['name'], 'machine': True}
    except Exception as error:  # noqa: BLE001
        print(f"FAILED menu skin machine {job['prefix']}: {error}", flush=True)
        return {'prefix': job['prefix'], 'failed': str(error)[-300:], 'machine': True}


def cook_menu(present, jobs_count):
    """Every skin's character-page model into the menu assets
    (sd-card/3ds/mkw-3ds/models/ui_driver_<i>_s<slot>_000.gmdl and .dskm;
    tools/pack_menu_assets.py packs every ui_driver_* model). Textures equal to
    a retail menu driver's take its name."""
    assets = ROOT / 'sd-card/3ds/mkw-3ds'
    # Only this cook's files: the skin portraits (menu-ui) are textures/ui_driver_<i>_s<slot>.t3x.
    for old in [*assets.glob('models/ui_driver_*_s*'), *assets.glob('models/ui_machine_*_s*'),
                *assets.glob('textures/ui_driver_*_s*_[0-9][0-9][0-9].*'), *assets.glob('textures/ui_machine_*_s*_[0-9][0-9][0-9].*')]:
        old.unlink()
    canonical = {}
    for model in sorted([*assets.glob('models/ui_driver_*_000.gmdl'), *assets.glob('models/ui_machine_*_000.gmdl')]):
        for texture in gmdl_textures(model.read_bytes())[1]:
            path = assets / 'textures' / (texture + '.t3x')
            if path.is_file():
                canonical.setdefault(sha(path), texture)
    jobs = []
    for stem, slot in sorted(present):
        if stem in MENU_DRIVERS:
            i = MENU_DRIVERS.index(stem)
            jobs.append({'source': str(SOURCE / 'driver' / f'{stem}-{slot}.brres'), 'prefix': f'ui_driver_{i}_s{slot}', 'stem': stem, 'slot': slot})
    # The vehicle page's machines: the skin's allkart vehicles that differ from
    # the retail character's (Driver/CustomCharacters.cpp LoadKartArchive).
    machine_jobs = []
    for job in jobs:
        files = allkart_files(job['stem'], job['slot'])
        i = MENU_DRIVERS.index(job['stem'])
        for choice, vehicle in enumerate(MENU_MACHINES):
            name = f'{"sml"[MENU_WEIGHTS[i]]}{vehicle}.brres'
            data, retail = files.get(name), ROOT / 'assets/menu-models/Kart' / job['stem'] / name
            if data and not (retail.is_file() and retail.read_bytes() == data):
                machine_jobs.append({'stem': job['stem'], 'slot': job['slot'], 'name': name,
                                     'prefix': f'ui_machine_{i}_{choice}_s{job["slot"]}'})
    with ProcessPoolExecutor(max_workers=max(1, jobs_count), mp_context=SPAWN) as pool:
        rows = list(pool.map(cook_menu_one, jobs))
        machine_rows = list(pool.map(cook_menu_machine, machine_jobs))
    rows += machine_rows
    stored = 0
    for i, row in enumerate(rows):
        if not row.get('failed') and not row.get('machine'):
            matrices = bank_matrices(WORK / 'menu-raw' / row['prefix'] / 'models' / (row['prefix'] + '.dskm'))
            if matrices > MAX_BANK_MATRICES:
                rows[i] = row = {'prefix': row['prefix'], 'failed': f'menu bank of {matrices} matrices (the game takes {MAX_BANK_MATRICES})'}
        if row.get('failed'):
            continue
        raw = WORK / 'menu-raw' / row['prefix']
        data = bytearray((raw / 'models' / (row['model'] + '.gmdl')).read_bytes())
        start, names = gmdl_textures(data)
        for i, texture in enumerate(names):
            source = raw / 'textures' / (texture + '.t3x')
            digest = sha(source)
            if digest not in canonical:
                canonical[digest] = texture
                shutil.copyfile(source, assets / 'textures' / (texture + '.t3x'))
                stored += source.stat().st_size
            data[start + 64 * i:start + 64 * (i + 1)] = canonical[digest].encode().ljust(64, b'\0')
        (assets / 'models' / (row['prefix'] + '_000.gmdl')).write_bytes(bytes(data))
        stored += len(data)
        if row.get('machine'):
            continue
        shutil.copyfile(raw / 'models' / (row['prefix'] + '.dskm'), assets / 'models' / (row['prefix'] + '.dskm'))
        stored += (raw / 'models' / (row['prefix'] + '.dskm')).stat().st_size
    failed = [r for r in rows if r.get('failed')]
    machines = sum(1 for r in machine_rows if not r.get('failed'))
    print(f'{len(rows) - len(failed) - machines} skin menu models and {machines} skin menu machines '
          f'({stored / 1e6:.1f} MB), {len(failed)} failed', flush=True)
    return {'models': [r['prefix'] for r in rows if not r.get('failed')], 'failed': failed, 'storedBytes': stored}


def cook_map_icons(present, by_stem):
    """Each skin's map icon (Race/Map/<c>-<slot>.tpl; Race/CustomCharacters.cpp
    LoadCustomCharacterIcon with minimap) at the retail race map atlas's face
    sizes (tools/cook_race_map.py: 28 px on the map, the standings row's), raw
    RGBA8 rows top first, map face then row face:
    textures/skinmap_<character id>_<slot>.bin (src/race_bottom_screen.cpp)."""
    from cook_race_items import decode_tpl
    from cook_race_map import resize, ROW_ICON
    names = []
    for stem, slot in sorted(present):
        source = SOURCE / 'map' / f'{stem}-{slot}.tpl'
        if stem not in by_stem or not source.is_file():
            continue
        face = decode_tpl(source).convert('RGBA')
        data = resize(face, (28, 28)).tobytes() + resize(face, (ROW_ICON, ROW_ICON)).tobytes()
        name = f'skinmap_{by_stem[stem]}_{slot}.bin'
        (OUT / 'textures' / name).write_bytes(data)
        names.append(name)
    print(f'{len(names)} skin map icons', flush=True)
    return names


# Retro Rewind's skin names and authors (UI/CustomCharacters.cpp
# GetCharacterNameBMGId / GetCharacterAuthorBMGId): messages
# (character << 16) | 0x6a00 | slot and | 0x7a00 | slot, which UI/UI.cpp
# GetMsgIdxById finds in message/CharaRR.bmg of the pack's ReplacedAssets.szs
# (English; Country.bmg and CharaName.bmg before it hold none). A skin with
# an empty or missing name keeps the retail name.
SKIN_NAME_BMG, SKIN_AUTHOR_BMG = 0x6a00, 0x7a00


def u8_file(data, wanted):
    """One file of a U8 archive (raw bytes), or None."""
    if data[:4] != b'U\xaa8-':
        return None
    root = struct.unpack_from('>I', data, 4)[0]
    count = struct.unpack_from('>I', data, root + 8)[0]
    strings, stack = root + count * 12, [('', count)]
    for i in range(1, count):
        while i >= stack[-1][1]:
            stack.pop()
        info, offset, size = struct.unpack_from('>III', data, root + i * 12)
        start = strings + (info & 0xffffff)
        path = (stack[-1][0] + '/' + data[start:data.index(0, start)].decode('latin1')).lstrip('/')
        if info >> 24:
            stack.append((path, size))
        elif path.lower() == wanted.lower():
            return data[offset:offset + size]
    return None


# Race/LoadCustomAnimations.cpp animationNames, in its CustomAnimation order: bit i of a
# SkinCustomClips mask (include/mkw/skin_anims.hpp). LoadCustomAnimations binds each name's
# CHR0, SRT0 and PAT0 from the race archive's driver_model.brres; the race banks already
# carry the CHR0s (clips) and PAT0s (faces): export_driver exports every one.
CUSTOM_CLIPS = ['shockHit', 'starUse', 'megaUse', 'waitBeforeStart', 'shockDodgeStar']
CUSTOM_CLIP_GROUPS = ('AnmChr(NW4R)', 'AnmTexSrt(NW4R)', 'AnmTexPat(NW4R)')


def brres_names(data, group):
    """The resource names in one root group of a BRRES (e.g. 'AnmChr(NW4R)')."""
    if data[:4] != b'bres':
        return set()

    def entries(offset):
        for k in range(1, struct.unpack_from('>I', data, offset + 4)[0] + 1):
            name, target = struct.unpack_from('>II', data, offset + 8 + k * 16 + 8)
            yield data[offset + name:data.index(0, offset + name)].decode('latin1'), offset + target
    for name, offset in entries(struct.unpack_from('>H', data, 0xc)[0] + 8):
        if name == group:
            return {n for n, _ in entries(offset)}
    return set()


def custom_clip_mask(archive):
    """A race archive's custom clips (GetResAnmChr / GetResAnmTexSrt / GetResAnmTexPat of each
    name in its driver_model.brres), as a SkinCustomClips mask."""
    from retro_rewind import yaz0_expand
    data = Path(archive).read_bytes()
    if data[:4] == b'Yaz0':
        data = yaz0_expand(data)
    driver = u8_file(data, './driver_model.brres') or u8_file(data, 'driver_model.brres')
    if driver is None:
        return 0
    names = set().union(*(brres_names(driver, group) for group in CUSTOM_CLIP_GROUPS))
    return sum(1 << i for i, name in enumerate(CUSTOM_CLIPS) if name in names)


def custom_clip_table(rows):
    """[(key, mask)] for the choices with a custom clip, key = (character * 128 + slot) * 64 +
    vehicle, ascending; cached by archive hash (build/skins-work/custom-clips.json)."""
    cache_path = WORK / 'custom-clips.json'
    cache = json.loads(cache_path.read_text()) if cache_path.is_file() else {}
    if cache.get('names') != CUSTOM_CLIPS:
        cache = {'names': CUSTOM_CLIPS, 'masks': {}}
    table = []
    for row in rows:
        digest = row['archive_sha256']
        if digest not in cache['masks']:
            cache['masks'][digest] = custom_clip_mask(ROOT / row['archive'])
        if cache['masks'][digest]:
            table.append(((row['character'] * 128 + row['skin']) * 64 + row['vehicle'], cache['masks'][digest]))
    WORK.mkdir(parents=True, exist_ok=True)
    cache_path.write_text(json.dumps(cache, indent=0, sort_keys=True) + '\n')
    return sorted(table)


def skin_texts(present, by_stem):
    """{(character id, slot): (name, author)} for the skins present."""
    from retro_rewind import bmg, yaz0_expand
    path = ROOT / 'data/retro-rewind/assets/ReplacedAssets.szs'
    if not path.is_file():
        return {}
    data = u8_file(yaz0_expand(path.read_bytes()), 'message/CharaRR.bmg')
    messages = bmg(data) if data else {}
    # Each message starts with a tab (the text box's tab stop); the 3DS text
    # draws from the box's own alignment, so control characters are dropped.
    clean = lambda text: ''.join(c for c in text if c >= ' ').strip()
    out = {}
    for stem, slot in sorted(present):
        if stem not in by_stem:
            continue
        character = by_stem[stem]
        name = clean(messages.get(character << 16 | SKIN_NAME_BMG | slot, ''))
        author = clean(messages.get(character << 16 | SKIN_AUTHOR_BMG | slot, ''))
        if name or author:
            out[(character, slot)] = (name, author)
    return out


def cook_balloon_names(texts):
    """Each skin name as the race name balloon draws a character's name
    (tools/cook_race_balloon.py: kart_kanji_font, one LA4 texture):
    textures/skinname_<character>_<slot>.t3x in skins.pak. Returns
    {(character, slot): (width, height, u, v)}."""
    import tex3ds_cache
    from PIL import Image
    from cook_race_hud import font_strings
    from devkitpro import tool
    names = {key: name for key, (name, _) in texts.items() if name}
    if not names:
        return {}
    images = font_strings(ROOT / 'assets/race-ui/Font/kart_kanji_font.brfnt', sorted(set(names.values())))
    work = WORK / 'names'
    work.mkdir(parents=True, exist_ok=True)
    out = {}
    for (character, slot), name in sorted(names.items()):
        image = images[name]
        w, h = image.size
        padded = Image.new('RGBA', tuple(max(8, 1 << (v - 1).bit_length()) for v in image.size))
        padded.paste(image, (0, 0))
        png = work / f'skinname_{character}_{slot}.png'
        padded.save(png)
        target = OUT / 'textures' / f'skinname_{character}_{slot}.t3x'
        tex3ds_cache.run([str(tool('tex3ds')), '-f', 'la4', '-z', 'none', '-o', str(target), str(png)],
                         check=True, stdout=subprocess.DEVNULL)
        out[(character, slot)] = (w, h, w / padded.size[0], h / padded.size[1])
    print(f'{len(out)} skin balloon names', flush=True)
    return out


def write_header(rows, slot_list, menu_models, texts=None, balloons=None, custom_clips=None):
    boolean = lambda v: 'true' if v else 'false'
    lines = ['#pragma once', '#include <array>', '#include <mkw/garage.hpp>', 'namespace mkw {',
             '// Generated by tools/cook_rr_skins.py from the player\'s Retro Rewind character skins:',
             '// each skin slot\'s race vehicles (Race/Kart/<vehicle>-<character>-<slot>.szs) as garage choices.',
             'struct SkinChoice {unsigned slot;GarageChoice choice;};',
             f'inline constexpr unsigned SkinMaxSlot={MAX_SLOT};',
             f'inline constexpr std::array<SkinChoice,{len(rows)}> SkinChoices{{{{']
    for row in rows:
        lines.append('    {%d,{%s,%s,%d,%d,%.9ff,%.9ff,%s,%d,%s,%d}},' % (
            row['skin'], json.dumps(row['name']), json.dumps(row['prefix']), row['character'], row['vehicle'],
            row['seatY'], row['seatZ'], boolean(row['bike']), row['extrasMask'], boolean(row['bodyAnimation']),
            row['extraAnimationMask']))
    lines.append('}};')
    lines.append('// Per character id: the skin slots that exist (CreateCharacterTable), ascending.')
    lines.append('struct SkinSlotList {unsigned char count;unsigned char slots[16];};')
    entries = []
    for character in range(24):
        found = sorted(slot_list.get(character, ()))[:16]
        entries.append('{%d,{%s}}' % (len(found), ','.join(map(str, found))))
    lines.append('inline constexpr std::array<SkinSlotList,24> SkinSlots{{' + ','.join(entries) + '}};')
    menu = sorted(int(m.group(1)) * 128 + int(m.group(2)) for m in (re.fullmatch(r'ui_driver_(\d+)_s(\d+)', name) for name in menu_models) if m)
    lines.append('// The skins with a character-page model (ui_driver_<driver>_s<slot>), as driver * 128 + slot, ascending.')
    lines.append(f'inline constexpr std::array<unsigned short,{len(menu)}> SkinMenuModels{{{{' + ','.join(map(str, menu)) + '}};')
    machines = sorted((int(m.group(1)) * 128 + int(m.group(3))) * 16 + int(m.group(2))
                      for m in (re.fullmatch(r'ui_machine_(\d+)_(\d+)_s(\d+)', name) for name in menu_models) if m)
    lines.append("// The skins' own vehicle-page machines (ui_machine_<driver>_<choice>_s<slot>; a skin vehicle")
    lines.append('// equal to the retail one has none), as (driver * 128 + slot) * 16 + choice, ascending.')
    lines.append(f'inline constexpr std::array<unsigned short,{len(machines)}> SkinMenuMachines{{{{' + ','.join(map(str, machines)) + '}};')
    # Race/Portrait/<c>-<slot>-css.tpl, as menu sprites driver_<i>_s<slot>
    # (tools/cook_menu_ui.py; texture textures/ui_driver_<i>_s<slot>.t3x).
    portraits = sorted(MENU_DRIVERS.index(m.group(1)) * 128 + int(m.group(2))
                       for m in (re.fullmatch(r'([a-z]+)-(\d+)-css\.tpl', f.name) for f in (SOURCE / 'portrait').glob('*-css.tpl'))
                       if m and m.group(1) in MENU_DRIVERS)
    by_character = {d[2]: d[3] for d in ROSTER}
    lines.append('// Retail character id (Kinoko Character) -> menu driver index (the i of portraits and menu models).')
    lines.append('inline constexpr std::array<unsigned char,24> SkinMenuDriverOfCharacter{{' +
                 ','.join(str(MENU_DRIVERS.index(by_character[c])) for c in range(24)) + '}};')
    lines.append('// The skins with a portrait (LoadCustomCharacterIcon), as driver * 128 + slot, ascending.')
    lines.append(f'inline constexpr std::array<unsigned short,{len(portraits)}> SkinPortraits{{{{' + ','.join(map(str, portraits)) + '}};')
    # CharaRR.bmg (skin_texts): UTF-8, "" for none.
    texts = texts or {}
    balloons = balloons or {}
    lines.append('// Retro Rewind skin names and authors (CharaRR.bmg), key = retail character id * 128 + slot, ascending.')
    lines.append('struct SkinText {unsigned short key;const char* name;const char* author;};')
    lines.append(f'inline constexpr std::array<SkinText,{len(texts)}> SkinTexts{{{{' +
                 ','.join('{%d,%s,%s}' % (c * 128 + s, json.dumps(n), json.dumps(a)) for (c, s), (n, a) in sorted(texts.items())) + '}};')
    lines.append('// A skin name as the race name balloon draws it: textures/skinname_<character>_<slot>.t3x (skins.pak),')
    lines.append('// width and height in texels and the used UV extent (as BalloonNames).')
    lines.append('struct SkinBalloonName {unsigned short key;float width,height,u,v;};')
    lines.append(f'inline constexpr std::array<SkinBalloonName,{len(balloons)}> SkinBalloonNames{{{{' +
                 ','.join('{%d,%d.f,%d.f,%.6ff,%.6ff}' % (c * 128 + s, w, h, u, v) for (c, s), (w, h, u, v) in sorted(balloons.items())) + '}};')
    custom_clips = custom_clips or []
    lines.append('// Race choices whose race archive has Retro Rewind custom driver clips (Race/LoadCustomAnimations.cpp;')
    lines.append('// mask bit i: ' + ', '.join(f'{i} {n}' for i, n in enumerate(CUSTOM_CLIPS)) + '),')
    lines.append('// key = (retail character id * 128 + slot) * 64 + vehicle id, ascending (mkw/skin_anims.hpp).')
    lines.append('struct SkinCustomClip {unsigned key;unsigned char mask;};')
    lines.append(f'inline constexpr std::array<SkinCustomClip,{len(custom_clips)}> SkinCustomClips{{{{' +
                 ','.join('{%d,%d}' % (k, m) for k, m in custom_clips) + '}};')
    lines += ['}', '']
    text = '\n'.join(lines)
    if not HEADER.is_file() or HEADER.read_text() != text:
        HEADER.write_text(text)


if __name__ == '__main__':
    sys.exit(main())
