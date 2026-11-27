#!/usr/bin/env python3
"""Cook course-object models for the object renderer (race courses by default).

Each MDL0 of each placed-object archive becomes one GMDL with its vertex order
preserved and, when it animates or has several joints, a DOBJ bank (CHR0
palettes, PAT0/SRT0/CLR0 material tracks and the joint table). Textures are
encoded once per source archive. Output per course:
  models/course_NN_visuals.list   lines: resource model gmdl bank|-
Original archives are only read; nothing in them is modified.

Each GMDL's identical corners are then welded for the post-transform vertex
cache (tools/object_weld.py, same picture), with its bank remapped to match. While
KEEP_UNWELDED is set, the unwelded GMDL and bank also ship as <name>_pv.gmdl
and <name>_pv.dobj for the DIAG A/B (no-object-weld.txt).
"""
import argparse, concurrent.futures, hashlib, json, os, struct, subprocess, sys
from pathlib import Path
from course_catalog import ROOT, courses
from cook_model import cook, COURSE_TEXELS
from cook_shape_morph import append_parasol_morph, append_wanwan_morph
from course_mii_textures import load_course_mii_textures
from object_weld import weld
from cook_course_mii_heads import inputs as mii_head_inputs, cook as cook_mii_heads

OUT = ROOT / 'sd-card/3ds/mkw-3ds'
EXCLUDED = {'course_model.brres', 'vrcorn_model.brres', 'map_model.brres'}
# Ship the unwelded meshes and banks beside the welded ones (DIAG A/B
# no-object-weld.txt / object-weld-alternate.txt). Off for a release.
KEEP_UNWELDED = False
# Archives whose models share joint names: keep each model's own clips.
CLIP_EXCLUDE = {
    ('hanachan', 'hanachan'): '^(wait|walk)$',
    ('hanachan', 'hanachan_angry'): '^(wait|walk)$',
    ('hanachan', 'hanachan_body1'): '^head_', ('hanachan', 'hanachan_body2'): '^head_',
    ('hanachan', 'hanachan_body3'): '^head_', ('hanachan', 'hanachan_body4'): '^head_',
}


def mdl0_names(path):
    data = path.read_bytes()
    if data[:4] != b'bres':
        raise ValueError('Not a BRRES: ' + str(path))

    def dictionary(offset):
        count = struct.unpack_from('>I', data, offset + 4)[0]
        entries = []
        for i in range(1, count + 1):
            entry = offset + 8 + 16 * i
            name, target = struct.unpack_from('>II', data, entry + 8)
            entries.append((data[offset + name:data.index(b'\0', offset + name)].decode('latin1'), offset + target))
        return entries
    root = struct.unpack_from('>H', data, 12)[0]
    for name, group in dictionary(root + 8):
        if name == '3DModels(NW4R)':
            return [n for n, _ in dictionary(group)]
    return []


# The sun class draws its model as a camera-facing sprite (src/course_object_kinds.cpp
# drawSun): the retail suns' root nodes are billboards (MDL0 bone billboard mode 3).
# Custom tracks also place "sun" with an ordinary world model (GCN Mushroom City: the
# whole city; seas, flags, statues on 33 Retro Rewind tracks): no node is a billboard,
# and the Wii draws it in place. Those list as "<model>@world" and draw as generic objects.
SPRITE_CLASSES = ('sun', 'SpaceSun', 'EarthRing')


def mdl0_billboarded(path, model):
    """Whether any bone of MDL0 `model` has a billboard mode (NW4R ResNodeData +0x18)."""
    data = path.read_bytes()

    def dictionary(offset):
        count = struct.unpack_from('>I', data, offset + 4)[0]
        out = {}
        for i in range(1, count + 1):
            entry = offset + 8 + 16 * i
            name, target = struct.unpack_from('>II', data, entry + 8)
            out[data[offset + name:data.index(b'\0', offset + name)].decode('latin1')] = offset + target
        return out
    root = struct.unpack_from('>H', data, 12)[0]
    mdl0 = dictionary(dictionary(root + 8)['3DModels(NW4R)'])[model]
    version = struct.unpack_from('>I', data, mdl0 + 8)[0]
    sections = struct.unpack_from('>%di' % (11 if version < 10 else 14), data, mdl0 + 0x10)
    bones = dictionary(mdl0 + sections[1])
    return any(struct.unpack_from('>I', data, at + 0x18)[0] != 0 for at in bones.values())


# NW4R draws any MDL0 bone with a billboard mode facing the camera, whatever the object
# class (g3d CalcView): retail's generic object (ctor 8081efec, used by KmoonZ, sun,
# castletree1 and every flow name the factory 80821e14 does not know, e.g. Crescent64)
# has no billboard code of its own. A model whose only bone is billboarded
# with an identity bind lists as "<model>@bb<mode>" (modes 1 BILLBOARD, 3 ROT, 5 Y) and
# draws as a whole-model billboard (src/course_object_kinds.cpp billboardMatrix): moons,
# crescents and sprite trees (62 Retro Rewind tracks; retail Mario Circuit and Moo Moo
# Meadows' castletree2, Rainbow Road's moon, N64 Skyscraper's crescent, chimney smoke).
# Names with their own billboard code keep their line (SPRITE_CLASSES, WLfirebarGC's fireBPlane).
BILLBOARD_MODES = (1, 3, 5)
OWN_BILLBOARD = ('fireBPlane',)


def mdl0_root_billboard(path, model):
    """The billboard mode of MDL0 `model` when it has one bone, billboarded, with an
    identity bind (NW4R ResNodeData +0x14 flag 1, +0x18 mode), else 0."""
    data = path.read_bytes()

    def dictionary(offset):
        count = struct.unpack_from('>I', data, offset + 4)[0]
        out = {}
        for i in range(1, count + 1):
            entry = offset + 8 + 16 * i
            name, target = struct.unpack_from('>II', data, entry + 8)
            out[data[offset + name:data.index(b'\0', offset + name)].decode('latin1')] = offset + target
        return out
    root = struct.unpack_from('>H', data, 12)[0]
    mdl0 = dictionary(dictionary(root + 8)['3DModels(NW4R)'])[model]
    version = struct.unpack_from('>I', data, mdl0 + 8)[0]
    sections = struct.unpack_from('>%di' % (11 if version < 10 else 14), data, mdl0 + 0x10)
    bones = list(dictionary(mdl0 + sections[1]).values())
    if len(bones) != 1:
        return 0
    flags, mode = struct.unpack_from('>II', data, bones[0] + 0x14)
    return mode if flags & 1 and mode in BILLBOARD_MODES else 0


def safe(name):
    return ''.join(ch if ch.isalnum() else '_' for ch in name.lower())


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def cook_course(course, force, mii_manifest=None):
    if mii_manifest is None: mii_manifest = ROOT / 'assets/mii/course-portraits/course-textures.json'
    folder = ROOT / 'assets/courses' / course['key']
    manifest = OUT / f"models/course_{course['id']:02d}_visuals.list"
    stamp = ROOT / 'build/object-exports' / course['key'] / 'stamp.json'
    tools = [ROOT / 'build/export_brres.mjs', ROOT / 'tools/cook_model.py', ROOT / 'tools/gx_material.py', ROOT / 'tools/coplanar_layers.py', ROOT / 'tools/world_uv.py', ROOT / 'tools/cook_shape_morph.py', ROOT / 'tools/object_weld.py', Path(__file__)]
    archives = sorted(p for p in folder.glob('*.brres') if not p.name.startswith('._') and p.name not in EXCLUDED)
    # Custom tracks may ship a BRRES with its magic zeroed (the Wii doesn't
    # check it): cook a copy with the magic restored. Shy Guy Lumber Co.'s
    # DemoCol also spells its root section "ROOT".
    if 'retro_rewind' in course:
        fixed = []
        for p in archives:
            data = p.read_bytes()
            if data[:6] == b'\0\0\0\0\xfe\xff':
                data = bytearray(b'bres' + data[4:])
                root = struct.unpack_from('>H', data, 12)[0]
                if data[root:root + 4] == b'ROOT':
                    data[root:root + 4] = b'root'
                copy = ROOT / 'build/object-exports' / course['key'] / 'magic' / p.name
                copy.parent.mkdir(parents=True, exist_ok=True)
                copy.write_bytes(bytes(data))
                p = copy
            fixed.append(p)
        archives = fixed
    mii_textures, mii_inputs = load_course_mii_textures(mii_manifest, course['key'])
    missing = set(mii_textures) - {p.stem for p in archives}
    if missing: raise ValueError(f'Unknown Mii resources in {course["key"]}: {sorted(missing)}')
    tools.append(ROOT / 'tools/course_mii_textures.py')
    tools.append(ROOT / 'tools/cook_course_mii_heads.py')
    _, head_inputs = mii_head_inputs(course)
    mii_inputs += head_inputs
    signature = hashlib.sha256(''.join(digest(p) for p in archives + tools + mii_inputs).encode()).hexdigest()
    if not force and manifest.is_file() and stamp.is_file() and json.loads(stamp.read_text()).get('signature') == signature:
        return json.loads(stamp.read_text())['report']
    lines, report, encoded = [], [], set()
    # A static model whose welded mesh is byte-identical to one already cooked
    # for this course (Wii U Sunshine Airport: skyship and skyship_low) points
    # at that mesh; the game loads each mesh once (ObjectAssets::load).
    static_meshes = {}
    for archive in archives:
        resource = archive.stem
        texture_prefix = f"obj{course['id']:02d}_{safe(resource)}"
        try:
            models = mdl0_names(archive)
        except ValueError as error:
            if 'retro_rewind' not in course: raise
            report.append({'resource': resource, 'skipped': str(error)}); continue
        for model in models:
          try:
              stem = f"obj{course['id']:02d}_{safe(resource)}__{safe(model)}"
              work = ROOT / 'build/object-exports' / course['key'] / safe(resource) / safe(model)
              work.mkdir(parents=True, exist_ok=True)
              bank = work / 'bank.dobj'
              bank.unlink(missing_ok=True)
              env = {**os.environ, 'MKW_FREEZE_NONLINEAR_UV': '1', 'MKW_OBJECT_MATERIALS': '1', 'MKW_OBJECT_BANK': str(bank), 'MKW_RETAIL_LIGHTING': '1',
                     'MKW_TEXTURE_SOURCES': os.pathsep.join(str(folder / n) for n in ('course_model.brres', 'vrcorn_model.brres') if (folder / n).is_file())}
              # A custom track's archive (also a magic-fixed copy, outside
              # assets/courses/rr_*): export_brres.ts's Retro Rewind object rules.
              if 'retro_rewind' in course: env['MKW_RETRO_REWIND'] = '1'
              morph = resource == 'r_parasol' and model == 'r_parasol'
              if morph: env['MKW_CAPTURE_MORPH'] = '1'
              for (res, pattern), regex in CLIP_EXCLUDE.items():
                  if res == resource and pattern == model:
                      env['MKW_OBJECT_CLIP_EXCLUDE'] = regex
              with (work / 'export.log').open('w') as log:
                  subprocess.run(['node', str(ROOT / 'build/export_brres.mjs'), str(archive), str(work), model],
                                 env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
              parts = cook(work, OUT, stem, 256, preserve_vertices=True, texture_prefix=texture_prefix, encoded_textures=encoded, texture_overrides=mii_textures.get(resource, {}),
                           texel_budget=COURSE_TEXELS)
              # A custom track's model with nothing drawable (N64 Kalimari
              # Desert's K_car_light): no mesh, no list line; it draws nothing.
              if not parts and 'retro_rewind' in course:
                  report.append({'resource': resource, 'model': model, 'skipped': 'no drawable mesh'})
                  continue
              info = json.loads((work / 'bank.json').read_text())
              # A custom track's static model with more corners than one
              # 16-bit mesh holds (Tour Vancouver Velocity's sun, Good Egg
              # Drive's DemoCol): cook it with identical corners shared, as
              # the weld would, in one part (without the weld's cache order).
              shared_corners = False
              if len(parts) > 1 and 'retro_rewind' in course and not (info['chr'] or info['pat'] or info['srt'] or info['clr'] or info['palette'] > 1):
                  for part in parts:
                      (OUT / 'models' / (part['name'] + '.gmdl')).unlink(missing_ok=True)
                  parts = cook(work, OUT, stem, 256, preserve_vertices=False, texture_prefix=texture_prefix, encoded_textures=encoded, texture_overrides=mii_textures.get(resource, {}),
                               texel_budget=COURSE_TEXELS)
                  shared_corners = True
              if len(parts) != 1:
                  raise ValueError(f'{course["name"]}: {resource}/{model} needs {len(parts)} mesh parts')
              if morph:
                  info['morph'] = append_parasol_morph(archive, bank)
                  info['chr'] = info['morph']
                  (work / 'bank.json').write_text(json.dumps(info, indent=2)+'\n')
              if resource == 'wanwan' and model == 'wanwan':
                  info['morph'] = append_wanwan_morph(archive, bank)
                  (work / 'bank.json').write_text(json.dumps(info, indent=2)+'\n')
              animated = info['chr'] or info['pat'] or info['srt'] or info['clr'] or info['palette'] > 1
              # Weld (the work folder's bank too: cook_map_objects.py
              # poses the shipped GMDL with it).
              mesh = OUT / 'models' / (parts[0]['name'] + '.gmdl')
              unwelded, unwelded_bank = mesh.read_bytes(), bank.read_bytes() if bank.is_file() else None
              if shared_corners:
                  welded, welded_bank = unwelded, None
                  weld_stats = {'shared_corners': True, 'vertices_after': parts[0]['vertices']}
              else:
                  welded, welded_bank, weld_stats = weld(stem, unwelded, unwelded_bank)
              mesh.write_bytes(welded)
              if welded_bank is not None:
                  bank.write_bytes(welded_bank)
              keep = OUT / 'models' / (parts[0]['name'] + '_pv.gmdl')
              if KEEP_UNWELDED and welded != unwelded:
                  keep.write_bytes(unwelded)
              else:
                  keep.unlink(missing_ok=True)
              parts[0].update(vertices=weld_stats['vertices_after'], bytes=len(welded), sha256=hashlib.sha256(welded).hexdigest())
              receipt_path = OUT / 'models' / (stem + '-receipt.json')
              receipt = json.loads(receipt_path.read_text())
              receipt['parts'] = parts
              receipt['weld'] = weld_stats
              receipt_path.write_text(json.dumps(receipt, indent=2) + '\n')
              bank_name = '-'
              keep_bank = OUT / 'models' / (stem + '_pv.dobj')
              if animated:
                  bank_name = stem
                  target = OUT / 'models' / (stem + '.dobj')
                  target.write_bytes(bank.read_bytes())
                  if KEEP_UNWELDED and unwelded_bank != welded_bank:
                      keep_bank.write_bytes(unwelded_bank)
                  else:
                      keep_bank.unlink(missing_ok=True)
              else:
                  (OUT / 'models' / (stem + '.dobj')).unlink(missing_ok=True)
                  keep_bank.unlink(missing_ok=True)
              mesh_name = parts[0]['name']
              if not animated:
                  key = hashlib.sha256(welded).hexdigest()
                  if key in static_meshes:
                      mesh_name = static_meshes[key]
                      mesh.unlink(missing_ok=True)
                      keep.unlink(missing_ok=True)
                  else:
                      static_meshes[key] = mesh_name
              listed = model
              if model in SPRITE_CLASSES and resource == model and not mdl0_billboarded(archive, model):
                  listed = model + '@world'
              elif model not in SPRITE_CLASSES and model not in OWN_BILLBOARD:
                  mode = mdl0_root_billboard(archive, model)
                  if mode:
                      listed = f'{model}@bb{mode}'
              lines.append(f"{resource} {listed} {mesh_name} {bank_name}\n")
              report.append({'resource': resource, 'model': model, 'gmdl': mesh_name, 'bank': bank_name,
                             'bank_bytes': bank.stat().st_size if animated else 0, 'gmdl_bytes': parts[0]['bytes'],
                             'triangles': parts[0]['triangles'], 'weld': weld_stats,
                             **{k: info[k] for k in ('palette', 'nodes', 'weighted', 'chr', 'pat', 'srt', 'clr')}})
          except (ValueError, TypeError, subprocess.CalledProcessError) as error:
            # A custom track's object this cook can't translate yet: it
            # draws nothing (Kinoko still runs it); listed for part 2.
            if 'retro_rewind' not in course: raise
            report.append({'resource': resource, 'model': model, 'skipped': f'{type(error).__name__}: {str(error)[:200]}'})
    heads = cook_mii_heads(course, OUT)
    lines += heads
    for line in heads:
        resource, model, mesh, bank_name = line.split()
        report.append({'resource': resource, 'model': model, 'gmdl': mesh, 'bank': bank_name,
                       'bank_bytes': 0, 'gmdl_bytes': (OUT / 'models' / (mesh + '.gmdl')).stat().st_size,
                       'triangles': 2, 'palette': 0, 'nodes': 0, 'weighted': False,
                       'chr': [], 'pat': [], 'srt': [], 'clr': []})
    manifest.write_text(''.join(lines))
    stamp.parent.mkdir(parents=True, exist_ok=True)
    stamp.write_text(json.dumps({'signature': signature, 'report': report}) + '\n')
    return report


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--jobs', type=int, default=4)
    p.add_argument('--force', action='store_true')
    p.add_argument('--mii-heads', type=Path, help='Offline Mii billboard texture manifest; no runtime head assembly')
    p.add_argument('--ids', nargs='+', required=True, help="course ids, or 'all' (the whole catalog, Retro Rewind tracks too)")
    a = p.parse_args()
    catalog = courses()
    a.ids = [c['id'] for c in catalog] if a.ids == ['all'] else [int(i) for i in a.ids]
    if a.ids is not None:
        unknown = set(a.ids) - {c['id'] for c in catalog}
        if unknown:
            p.error(f'Unknown course IDs: {sorted(unknown)}')
    # An explicit arena ID must not silently succeed without exporting it.
    # Keep the ordinary default race-only batch; arenas use the same pipeline.
    selected = [c for c in catalog if
                (c['kind'] == 'race' if a.ids is None else c['id'] in a.ids)]
    if not (ROOT/'build/export_brres.mjs').is_file():raise FileNotFoundError('Prepare the individual BRRES exporter manually; see docs/MANUAL-BUILD.md')

    def run(course):
        report = cook_course(course, a.force, a.mii_heads)
        banks = sum(r.get('bank_bytes', 0) for r in report)
        print(f"{course['id']:02d} {course['name']}: {len(report)} models, banks {banks/1024:.0f} KiB", flush=True)
        return course['id'], report
    with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:
        results = dict(pool.map(run, selected))
    summary = ROOT / 'build/course-visuals-receipt.json'
    previous = json.loads(summary.read_text()) if summary.is_file() else {}
    previous.update({f'{k:02d}': v for k, v in results.items()})
    summary.write_text(json.dumps(previous, indent=1) + '\n')


if __name__ == '__main__':
    main()
