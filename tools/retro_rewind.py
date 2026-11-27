#!/usr/bin/env python3
"""Retro Rewind import: the player's own Retro Rewind download (the
RetroRewind6 folder, or the pack zip that holds it) into the build tree.

Nothing from the pack is stored in this repository. The build reads:
  Binaries/Config{RT,CT}.pul   Pulsar configs (cups, tracks, slots, names)
  Binaries/ConfigBT.pul        its battle cups: 40 arenas, each in a retail battle slot
  Tracks/, CT/Tracks/, BT/Tracks/  the track and arena archives (all are /Race/Course on the Wii)
  strm/                        per-track music (BRSTM)

config/retro-rewind-tracks.json picks which tracks are cooked; the catalog
lists them after the 42 retail courses, then the arenas (tools/course_catalog.py).

Pulsar config v3 (PulsarEngine/Config.hpp at 5211cdce):
  header  'PULS', s32 version, s32 offsets[3] (INFO, CUPS, BMG), mod folder
  INFO    SectionHeader + Info (Info.hpp)
  CUPS    SectionHeader, u16 ctsCupCount, u8 regsMode, pad, u16 trophyCount[4],
          u32 totalVariantCount, Track[stored cups * 4] {u8 slot, u8 musicSlot,
          u16 variantCount, u32 crc32} (cups rounded up to even),
          Variant[totalVariantCount] {u8 slot, u8 musicSlot}
  BMG     MESGbmg1 (track names at 0x20000 + index in English), then the
          FILE text: "<hex key>=<file>|...", key = variant << 12 | index
          (CupsConfig::LoadFileNames)

usage: retro_rewind.py import RR_SOURCE SOURCE_ROOT
       retro_rewind.py list RR_SOURCE        (every track, as JSON)
"""
import hashlib, io, json, re, shutil, struct, sys, zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SELECTION = ROOT / 'config/retro-rewind-tracks.json'
SETS = ('RT', 'CT')
# Battle (SlotExpansion/BattleExpansion.cpp, CupsConfig with btCups): its
# arenas follow the race cups; offline battle picks them on the cup page.
ARENA_SET = 'BT'
# The menu archives that replace the disc's Scene/UI ones (Race, Race_U and
# Font follow with the race UI: tools/cook_race_items.py rewrites them).
UI_ARCHIVES = ('MenuSingle', 'MenuMulti', 'Title', 'Channel', 'Globe', 'Award')
ASSET_ARCHIVES = ('UIAssets', 'CommonAssets', 'RaceAssets', 'ReplacedAssets')
# Its race UI archives, for the race HUD cook (data/retro-rewind/ui-extra),
# and its Title_U (the title's default picture and logo strip, "Mario Kart
# Retro Rewind"; tools/cook_rr_race_ui.py lays it over the disc's), and its
# English.szs, the boot strap screen (Boot/Strap/us/English.szs on the Wii).
EXTRA_UI_ARCHIVES = ('Race', 'Race_U', 'Font', 'Title_U', 'English')
BMG_TRACKS = 0x20000
BMG_VARIANT_TRACKS = 0x400000 + BMG_TRACKS
BMG_AUTHORS = 0x30000
BMG_VARIANT_AUTHORS = 0x500000 + BMG_TRACKS  # VARIANT_AUTHORS_BASE + the variant name's offset
BMG_MUSIC_CREDITS = 0x170000
BMG_VARIANT_MUSIC_CREDITS = 0x620000


class Pack:
    """The RetroRewind6 folder, or a zip holding it."""
    def __init__(self, path):
        self.path = Path(path)
        self.zip = None
        if self.path.is_file() and zipfile.is_zipfile(self.path):
            self.zip = zipfile.ZipFile(self.path)
            names = self.zip.namelist()
            top = next((n.split('RetroRewind6/')[0] + 'RetroRewind6/' for n in names if 'RetroRewind6/Binaries/' in n), None)
            if top is None:
                raise SystemExit(f'{path}: no RetroRewind6/Binaries in this zip')
            self.base = top
            self.lower = {n.lower(): n for n in names}
        else:
            if (self.path / 'RetroRewind6').is_dir():
                self.path = self.path / 'RetroRewind6'
            if not (self.path / 'Binaries/ConfigRT.pul').is_file():
                raise SystemExit(f'{path}: not a RetroRewind6 folder (no Binaries/ConfigRT.pul)')
            self.lower = None

    def find(self, relative):
        """The pack's name for relative (the Wii's file system ignores case), or None."""
        if self.zip:
            return self.lower.get((self.base + relative).lower())
        folder, name = (self.path / relative).parent, Path(relative).name.lower()
        if not folder.is_dir():
            return None
        return next((str(p) for p in folder.iterdir() if p.name.lower() == name), None)

    def read(self, found):
        return self.zip.read(found) if self.zip else Path(found).read_bytes()

    def listdir(self, relative):
        """The files directly in a pack folder: {lower-case name: found}."""
        if self.zip:
            prefix = (self.base + relative.rstrip('/') + '/').lower()
            return {n[len(prefix):]: real for n, real in self.lower.items()
                    if n.startswith(prefix) and n[len(prefix):] and '/' not in n[len(prefix):]}
        folder = self.path / relative
        if not folder.is_dir():
            return {}
        return {p.name.lower(): str(p) for p in folder.iterdir() if p.is_file()}

    def version(self):
        found = self.find('version.txt')
        return self.read(found).decode('latin1').strip() if found else ''


def bmg(data):
    """MESGbmg1 INF1/DAT1/MID1: {message id: text}. Escapes (0x1A) are dropped."""
    if data[:8] != b'MESGbmg1':
        return {}
    sections = struct.unpack_from('>I', data, 12)[0]
    at, inf, dat, mid = 0x20, None, None, None
    for _ in range(sections):
        tag, size = data[at:at + 4], struct.unpack_from('>I', data, at + 4)[0]
        if tag == b'INF1':
            inf = at
        elif tag == b'DAT1':
            dat = at
        elif tag == b'MID1':
            mid = at
        at += size
    count, entry = struct.unpack_from('>HH', data, inf + 8)
    out = {}
    for i in range(count):
        offset = struct.unpack_from('>I', data, inf + 16 + i * entry)[0]
        at, chars = dat + 8 + offset, []
        while True:
            c = struct.unpack_from('>H', data, at)[0]
            if c == 0:
                break
            if c == 0x1A:
                at += data[at + 2]
                continue
            chars.append(chr(c))
            at += 2
        out[struct.unpack_from('>I', data, mid + 16 + 4 * i)[0]] = ''.join(chars)
    return out


def parse_config(data):
    magic, version, info_at, cups_at, bmg_at = struct.unpack_from('>4si3i', data, 0)
    if magic != b'PULS' or version != 3:
        raise ValueError('expected a Pulsar config, version 3')
    if data[cups_at:cups_at + 4] != b'CUPS' or struct.unpack_from('>I', data, cups_at + 4)[0] != 3:
        raise ValueError('expected CUPS version 3')
    info = data[info_at + 12:info_at + 12 + 0x44]
    flags = {'has200cc': info[0x15], 'hasUMTs': info[0x16], 'hasFeather': info[0x17], 'hasMegaTC': info[0x18],
             'cupIconCount': struct.unpack_from('>H', info, 0x19)[0]}
    cups, regs_mode = struct.unpack_from('>HB', data, cups_at + 12)
    # CUPS trophyCount[4]: the TT trophies of this set per TT mode (Settings.cpp GetTotalTrophyCount).
    flags['trophyCount'] = list(struct.unpack_from('>4H', data, cups_at + 0x10))
    total_variants = struct.unpack_from('>I', data, cups_at + 0x18)[0]
    stored = (cups + 1) // 2 * 2 * 4
    tracks = [struct.unpack_from('>BBHI', data, cups_at + 0x1c + 8 * i) for i in range(stored)]
    variant_at = cups_at + 0x1c + 8 * stored
    variants = [struct.unpack_from('>BB', data, variant_at + 2 * i) for i in range(total_variants)]
    names = bmg(data[bmg_at:])
    text = data[bmg_at:].decode('latin1')
    files = {int(m.group(1), 16): m.group(2) for m in re.finditer(r'^([0-9A-Fa-f]+)=([^|\r\n]*)\|', text, re.M)}
    rows, at = [], 0
    for index, (slot, music, count, crc) in enumerate(tracks[:cups * 4]):
        row = {'index': index, 'cup': index // 4, 'variant': 0, 'slot': slot, 'music': music, 'crc32': f'{crc:08x}',
               'file': files.get(index), 'name': names.get(BMG_TRACKS + index, ''), 'variants': count}
        rows.append(row)
        for v in range(1, count + 1):
            vslot, vmusic = variants[at]
            at += 1
            # Variant names (ExpansionUIMisc.cpp GetTrackVariantBMGId, English).
            vname = names.get(BMG_VARIANT_TRACKS + (index << 4) + v) or row['name']
            rows.append({**row, 'variant': v, 'slot': vslot, 'music': vmusic, 'file': files.get(v << 12 | index), 'variants': count,
                         'name': vname})
    return {'flags': flags, 'cups': cups, 'regsMode': regs_mode, 'tracks': rows}


def alphabetical(pack, kind='CT'):
    """The config's alphabetical track order (CupsConfig GetSourceAlphabeticalArray,
    after the Variant table): position -> track index, for SETTING_LAYOUT's
    alphabetical layout of the Custom cups."""
    data = pack.read(pack.find(f'Binaries/Config{kind}.pul'))
    cups_at = struct.unpack_from('>4si3i', data, 0)[3]
    cups = struct.unpack_from('>H', data, cups_at + 12)[0]
    variants = struct.unpack_from('>I', data, cups_at + 0x18)[0]
    at = cups_at + 0x1c + 8 * ((cups + 1) // 2 * 2 * 4) + 2 * variants
    order = list(struct.unpack_from(f'>{cups * 4}H', data, at))
    return order if sorted(order) == list(range(cups * 4)) else []


def variant_zero_names(pack):
    """{'RT:12': name}: the variant page's name for a main track with variants
    (VariantSelect.cpp, GetTrackVariantBMGId with variant 0), in English."""
    out = {}
    for kind in SETS:
        data = pack.read(pack.find(f'Binaries/Config{kind}.pul'))
        bmg_at = struct.unpack_from('>4si3i', data, 0)[4]
        names = bmg(data[bmg_at:])
        for row in parse_config(data)['tracks']:
            if row['variant'] == 0 and row['variants']:
                out[f'{kind}:{row["index"]}'] = names.get(BMG_VARIANT_TRACKS + (row['index'] << 4)) or row['name']
    return out


def track_credits(pack):
    """{'RT:12:0': {'author': ..., 'music': ...}}: each track's author
    (ExpansionUIMisc.cpp GetTrackAuthorBMGId) and music credit
    (GetTrackMusicCreditBMGId), English, escapes dropped; '' when the config
    has none. The race intro and the track info panel show them."""
    out = {}
    for kind in SETS + (ARENA_SET,):
        data = pack.read(pack.find(f'Binaries/Config{kind}.pul'))
        bmg_at = struct.unpack_from('>4si3i', data, 0)[4]
        names = bmg(data[bmg_at:])
        colour_runs = bmg_colours(data[bmg_at:])
        for row in parse_config(data)['tracks']:
            index, variant = row['index'], row['variant']
            author = names.get(BMG_AUTHORS + index, '')
            music = names.get(BMG_MUSIC_CREDITS + index, '')
            if variant:
                author = names.get(BMG_VARIANT_AUTHORS + (index << 4) + variant) or author
                music = names.get(BMG_VARIANT_MUSIC_CREDITS + (index << 4) + variant) or music
            # The name's colour escapes (the console prefix), as the menus show it:
            # variant names their own, else the track's.
            colours = colour_runs.get(BMG_VARIANT_TRACKS + (index << 4) + variant) if variant else None
            if colours is None:
                colours = colour_runs.get(BMG_TRACKS + index, [])
            out[f'{kind}:{index}:{variant}'] = {'author': author, 'music': music, 'nameColours': colours}
    return out


def track_archive(pack, file):
    for folder in ('Tracks', 'CT/Tracks', 'BT/Tracks'):
        found = pack.find(f'{folder}/{file}.szs')
        if found:
            return found
    return None


def music_names(pack, row, rows):
    """The track's BRSTM base names, in BRSTMExpansion.cpp CheckBRSTMRoot order:
    its file name, its main track's file name, its BMG name. (The last
    fallback, the Pulsar real id, names no file in this pack.)"""
    main = next(r for r in rows if r['index'] == row['index'] and r['variant'] == 0)
    names = [n for n in (row['file'], main['file'] if row['variant'] else None, row['name']) if n]
    return list(dict.fromkeys(names))


# Tracks that play their own music in place of Retro Rewind's (the user's
# choice): track file -> assets/music/<name>_N/_F.brstm (normal, final lap).
# DS Waluigi Pinball plays Mario Kart DS's; Beta Waluigi Pinball keeps RR's.
DS_MUSIC = {'78': 'ds_waluigi_pinball'}


def strm_files(pack, row, rows):
    """{base name: [(kind, found pack file)]} for the BRSTMs this track's
    lookup can reach; kind 'N' plays normally, 'F' on the final lap. The
    Wii's file system ignores case, so _n/_N and _final/_F/_f are one file
    each (CheckBRSTM tries "_n" then "_N", "_final" then "_F")."""
    out = {}
    for base in music_names(pack, row, rows):
        for kind, suffixes in (('N', ('_n', '_N')), ('F', ('_final', '_F'))):
            found = next((f for f in (pack.find(f'strm/{base}{s}.brstm') for s in suffixes) if f), None)
            if found:
                out.setdefault(base, []).append((kind, found))
    return out


def extra_strm_files(pack, row, rows, normal_base):
    """[(kind, found pack file)] for the track's other sound files, each the first
    base name (music_names order) that has it, stored under its _N file's base so
    the game finds them beside it: checkpoint music stages N2..N9
    (MusicProgression.cpp HasCheckpointBRSTM: "_n<k>", then "_N<k>"; a stage needs the
    one before it), the 1st place fanfare (BRSTMExpansion.cpp
    ResolveTrackFanfareGP1Path: "_o_FanfareGP1_32"), and the final-lap jingle
    (BRSARPatches.cpp PatchLoadedRaceGroupItemWithTrackBank: "<file>_GRP_RACE.brwsd",
    the track's file name or its main track's, not the BMG name)."""
    names = music_names(pack, row, rows)
    main = next(r for r in rows if r['index'] == row['index'] and r['variant'] == 0)
    files = list(dict.fromkeys(n for n in (row['file'], main['file'] if row['variant'] else None) if n))
    def first(bases, suffixes):
        for base in bases:
            for s in suffixes:
                found = pack.find(f'strm/{base}{s}')
                if found:
                    return found
        return None
    out = []
    for k in range(2, 10):
        found = first(names, (f'_n{k}.brstm', f'_N{k}.brstm'))
        if not found:
            break
        out.append((f'N{k}', found, f'{normal_base}_N{k}.brstm'))
    for kind, bases, suffix, stored in (('FanfareGP1', names, '_o_FanfareGP1_32.brstm', '_o_FanfareGP1_32.brstm'),
                                        ('GRP_RACE', files, '_GRP_RACE.brwsd', '_GRP_RACE.brwsd')):
        found = first(bases, (suffix,))
        if found:
            out.append((kind, found, normal_base + stored))
    return out


# Files the game never reads from a course archive at runtime: the course,
# sky and minimap models are cooked into their own files (tools/build.py
# courses, cook_race_map.py). Kinoko reads course.kcl, course.kmp and the
# objects' files; src/ reads course.kmp.
RUNTIME_DROPPED = {'course_model.brres', 'vrcorn_model.brres', 'map_model.brres'}


def yaz0_expand(data):
    """Yaz0 -> raw bytes (the archives in the pack are Yaz0, some may be raw U8)."""
    if data[:4] != b'Yaz0':
        return data
    size, out, at = struct.unpack_from('>I', data, 4)[0], bytearray(), 16
    while len(out) < size:
        flags = data[at]; at += 1
        for bit in range(7, -1, -1):
            if len(out) >= size:
                break
            if flags >> bit & 1:
                out.append(data[at]); at += 1
            else:
                b1, b2 = data[at], data[at + 1]; at += 2
                back = ((b1 & 15) << 8 | b2) + 1
                count = (b1 >> 4) + 2
                if count == 2:
                    count = data[at] + 0x12; at += 1
                for _ in range(count):
                    out.append(out[-back])
    return bytes(out)


def runtime_archive(data):
    """A track archive as the race pack stores it: the same U8 tree with the
    files in RUNTIME_DROPPED emptied, as plain U8 (the pack's LZ4 compresses
    it). Kinoko keeps the whole archive in its arena for the race and uses a
    plain U8 file in place (DvdArchive::load), where a Yaz0 one needs the file
    and its expanded copy at once; these models are most of a large track's
    archive (Luigi's Island: 8.9 of 11.0 MB)."""
    u8 = yaz0_expand(data)
    if u8[:4] != b'U\xaa8-':
        raise ValueError('not a U8 archive')
    root, header_size, data_at = struct.unpack_from('>III', u8, 4)
    count = struct.unpack_from('>I', u8, root + 8)[0]
    strings = root + count * 12
    head = bytearray(u8[:data_at])
    body, at = bytearray(), data_at
    for i in range(count):
        node = root + i * 12
        info, offset, size = struct.unpack_from('>III', u8, node)
        if info >> 24:
            continue
        start = strings + (info & 0xffffff)
        name = u8[start:u8.index(0, start)].decode('latin1')
        keep = name not in RUNTIME_DROPPED
        payload = u8[offset:offset + size] if keep else b''
        struct.pack_into('>II', head, node + 4, at + len(body), len(payload))
        body += payload
        body += b'\0' * (-len(body) % 32)
    return bytes(head) + bytes(body)


def catalog(pack):
    sets = {}
    for kind in SETS:
        found = pack.find(f'Binaries/Config{kind}.pul')
        if not found:
            raise SystemExit(f'Missing Binaries/Config{kind}.pul')
        sets[kind] = parse_config(pack.read(found))
    return sets


def arena_rows(selection, pack):
    """Retro Rewind's battle arenas (ConfigBT.pul, four to a battle cup), all
    of them with the 'all' selection; none for pilot cups."""
    if selection['tracks'] != 'all':
        return [], []
    rows = parse_config(pack.read(pack.find(f'Binaries/Config{ARENA_SET}.pul')))['tracks']
    picks = [{'set': ARENA_SET, 'index': r['index'], 'variant': 0, 'cup': r['cup'], 'cup_name': f'Battle Cup {r["cup"] + 1}',
              'cup_slot': r['index'] % 4, 'parent': None} for r in rows if r['variant'] == 0]
    for r in rows:
        if not 0x20 <= r['slot'] <= 0x29:
            raise SystemExit(f'Retro Rewind arena {r["file"]} is not in a battle slot ({r["slot"]:#x})')
    return picks, rows


def selection_rows(selection, sets):
    """The tracks to import, main tracks first (four to a cup), then variants.
    'all': every Retro (RT) and Custom (CT) race track in Retro Rewind's own
    cups (RT 0-43, then CT as 44-78), then each main track's variants. A list
    of {set, index}: those tracks in pilot cups of four."""
    mains, variants = [], []
    if selection['tracks'] == 'all':
        cup_base = 0
        for kind in SETS:
            label = {'RT': 'Retro', 'CT': 'Custom'}[kind]
            for row in sets[kind]['tracks']:
                if row['variant'] == 0:
                    mains.append({'set': kind, 'index': row['index'], 'variant': 0, 'cup': cup_base + row['cup'],
                                  'cup_name': f'{label} Cup {row["cup"] + 1}', 'cup_slot': row['index'] % 4})
            cup_base += sets[kind]['cups']
    else:
        for n, pick in enumerate(selection['tracks']):
            mains.append({**pick, 'variant': pick.get('variant', 0), 'cup': n // 4, 'cup_name': f'Pilot Cup {n // 4 + 1}',
                          'cup_slot': n % 4})
    for main_at, main in enumerate(mains):
        main['parent'] = None
        if main['variant'] or selection['tracks'] != 'all':
            continue
        for row in sets[main['set']]['tracks']:
            if row['index'] == main['index'] and row['variant']:
                variants.append({**main, 'variant': row['variant'], 'parent': main_at})
    return mains + variants


# Character skins (Driver/CustomCharacters.cpp): the race archives
# (Race/Kart/<vehicle>-<character>-<slot>.szs), the menu driver models
# (Scene/Model/Driver/<character>-<slot>.brres; a slot exists when this file
# does), the menu vehicles (Scene/Model/Kart/<character>-<slot>-allkart.szs),
# the select-screen and minimap icons (Race/Portrait, Race/Map).
SKIN_FOLDERS = {'': '.szs', 'Driver': '.brres', 'AllKart': '.szs', 'Portrait': '.tpl', 'Map': '.tpl'}


def import_skins(pack, target):
    wanted = set()
    for folder, suffix in SKIN_FOLDERS.items():
        destination = target / (folder.lower() or 'race')
        destination.mkdir(parents=True, exist_ok=True)
        for name, found in sorted(pack.listdir('Character/' + folder if folder else 'Character').items()):
            if not name.endswith(suffix):
                continue
            path = destination / name
            blob = pack.read(found)
            if not path.is_file() or path.stat().st_size != len(blob) or path.read_bytes() != blob:
                path.write_bytes(blob)
            wanted.add(path)
    for path in target.rglob('*'):
        if path.is_file() and path not in wanted:
            path.unlink()
    return len(wanted)


def import_expert_ghosts(pack, target):
    """Retro Rewind's expert ghosts (Ghosts/ExpertsRT, ExpertsCT; CupsConfig::
    GetExpertPath: <track index in its set>[_v<variant>]_<150|200|150F|200F>.rkg)
    into data/retro-rewind/ghosts, for the Time Trial ghost page. Data only."""
    wanted = set()
    for folder in ('ExpertsRT', 'ExpertsCT'):
        destination = target / folder
        destination.mkdir(parents=True, exist_ok=True)
        for name, found in sorted(pack.listdir('Ghosts/' + folder).items()):
            if not re.fullmatch(r'\d+(_v\d+)?_(150|200|150f|200f)\.rkg', name):
                continue
            stem, mode = name[:-4].rsplit('_', 1)
            path = destination / f'{stem}_{mode.upper()}.rkg'
            blob = pack.read(found)
            if not path.is_file() or path.read_bytes() != blob:
                path.write_bytes(blob)
            wanted.add(path)
    for path in target.rglob('*.rkg'):
        if path not in wanted:
            path.unlink()
    return len(wanted)


def bmg_colours(data):
    """{message id: [(character index, colour)]}: where each colour escape
    (1A 08 00 00 01 00 XX: a text colour, retail GlyphDrawer USA 0x805c2cc4)
    starts, counted in the characters bmg() keeps."""
    if data[:8] != b'MESGbmg1':
        return {}
    sections = struct.unpack_from('>I', data, 12)[0]
    at, inf, dat, mid = 0x20, None, None, None
    for _ in range(sections):
        tag, size = data[at:at + 4], struct.unpack_from('>I', data, at + 4)[0]
        if tag == b'INF1':
            inf = at
        elif tag == b'DAT1':
            dat = at
        elif tag == b'MID1':
            mid = at
        at += size
    count, entry = struct.unpack_from('>HH', data, inf + 8)
    out = {}
    for i in range(count):
        offset = struct.unpack_from('>I', data, inf + 16 + i * entry)[0]
        at, n, runs = dat + 8 + offset, 0, []
        while True:
            c = struct.unpack_from('>H', data, at)[0]
            if c == 0:
                break
            if c == 0x1A:
                size = data[at + 2]
                if size == 8 and data[at + 3] == 0 and struct.unpack_from('>H', data, at + 4)[0] == 1:
                    runs.append((n, struct.unpack_from('>H', data, at + 6)[0]))
                at += size
                continue
            n += 1
            at += 2
        if runs:
            out[struct.unpack_from('>I', data, mid + 16 + 4 * i)[0]] = runs
    return out


def build_string(pack):
    """The engine's GIT_COMMIT (`git describe` of its source, Makefile VERSION_FILE),
    a UTF-16 hex string in Binaries/Code.pul: the license page title
    (MiscUI.cpp DisplayDate). '' when not found."""
    found = pack.find('Binaries/Code.pul')
    if not found:
        return ''
    data = pack.read(found)
    seen = {}
    for m in re.finditer(rb'((?:\x00[0-9a-f]){7,40}(?:\x00-\x00d\x00i\x00r\x00t\x00y)?)\x00\x00', data):
        text = m.group(1).decode('utf-16-be')
        if re.search('[a-f]', text) and re.search('[0-9]', text):
            seen[text] = seen.get(text, 0) + 1
    return max(seen, key=seen.get) if seen else ''


def import_pack(source, root):
    pack = Pack(source)
    selection = json.loads((root / 'config/retro-rewind-tracks.json').read_text())
    sets = catalog(pack)
    out = root / 'data/retro-rewind'
    courses_dir = root / 'data/extracted/Race/Course/rr'
    strm_dir = out / 'strm'
    for folder in (courses_dir, strm_dir):
        folder.mkdir(parents=True, exist_ok=True)
    chosen, arenas, wanted_szs, wanted_strm = [], [], set(), set()
    arena_picks, arena_set = arena_rows(selection, pack)
    for pick in selection_rows(selection, sets) + arena_picks:
        rows = arena_set if pick['set'] == ARENA_SET else sets[pick['set']]['tracks']
        row = next((r for r in rows if r['index'] == pick['index'] and r['variant'] == pick.get('variant', 0)), None)
        if row is None or not row['file']:
            raise SystemExit(f'Retro Rewind track {pick} is not in this pack')
        found = track_archive(pack, row['file'])
        if not found:
            raise SystemExit(f'Retro Rewind track archive missing: {row["file"]}.szs')
        data = pack.read(found)
        name = row['file'] + '.szs'
        target = courses_dir / name
        if not target.is_file() or target.read_bytes() != data:
            target.write_bytes(data)
        wanted_szs.add(name)
        music = []
        own = DS_MUSIC.get(row['file']) if row['variant'] == 0 else None
        for base, files in ({own: [(k, None) for k in 'NF']} if own else strm_files(pack, row, rows)).items():
            for kind, path in files:
                blob = (root / 'assets/music' / f'{base}_{kind}.brstm').read_bytes() if path is None else pack.read(path)
                stored = f'{base}_{kind}.brstm'
                target = strm_dir / stored
                if not target.is_file() or target.read_bytes() != blob:
                    target.write_bytes(blob)
                wanted_strm.add(stored)
                music.append({'base': base, 'kind': kind, 'file': stored, 'bytes': len(blob)})
        # The track's other sound files beside its own _N music (none with own DS music).
        normal = next((m['base'] for m in music if m['kind'] == 'N'), None)
        if normal and not own:
            for kind, path, stored in extra_strm_files(pack, row, rows, normal):
                blob = pack.read(path)
                target = strm_dir / stored
                if not target.is_file() or target.read_bytes() != blob:
                    target.write_bytes(blob)
                wanted_strm.add(stored)
                music.append({'base': normal, 'kind': kind, 'file': stored, 'bytes': len(blob)})
        (arenas if pick['set'] == ARENA_SET else chosen).append({**row, 'set': pick['set'], 'archive': f'Race/Course/rr/{name}', 'szs_bytes': len(data),
                       'szs_sha256': hashlib.sha256(data).hexdigest(), 'music_names': music_names(pack, row, rows),
                       'music_files': music, 'cup': pick['cup'], 'cup_name': pick['cup_name'], 'cup_slot': pick['cup_slot'],
                       'parent': pick['parent']})
    for folder, wanted in ((courses_dir, wanted_szs), (strm_dir, wanted_strm)):
        for p in folder.iterdir():
            if p.name not in wanted:
                p.unlink()
    # Retro Rewind's menu archives replace the disc's (tools/build.py extract),
    # as the game loads them in place of Scene/UI's; its asset archives (cup
    # icons, its own pages) are cooked from data/retro-rewind/assets.
    ui = {}
    for folder, names, target in (('UI', UI_ARCHIVES, out / 'ui'), ('Assets', ASSET_ARCHIVES, out / 'assets')):
        target.mkdir(parents=True, exist_ok=True)
        for name in names:
            found = pack.find(f'{folder}/{name}.szs')
            if not found:
                continue
            blob = pack.read(found)
            path = target / f'{name}.szs'
            if not path.is_file() or path.read_bytes() != blob:
                path.write_bytes(blob)
            ui[f'{folder}/{name}.szs'] = hashlib.sha256(blob).hexdigest()
    # The menus' own text and archives, kept out of catalog.json (the course
    # cook's input, tools/build.py extract): variant 0 names for the variant
    # page, and the race UI archives Retro Rewind replaces (Race, Race_U, Font;
    # tools/cook_race_items.py reads them from ui-extra).
    extra = out / 'ui-extra'
    extra.mkdir(parents=True, exist_ok=True)
    extra_ui = {}
    for name in EXTRA_UI_ARCHIVES:
        found = pack.find(f'UI/{name}.szs')
        if not found:
            continue
        blob = pack.read(found)
        path = extra / f'{name}.szs'
        if not path.is_file() or path.read_bytes() != blob:
            path.write_bytes(blob)
        extra_ui[f'UI/{name}.szs'] = hashlib.sha256(blob).hexdigest()
    # Its menu movies: the engine classes (thp/button/class.thp) and transmission.
    for name in ('class.thp', 'transmissionType.thp'):
        found = pack.find(f'UI/{name}')
        if not found:
            continue
        blob = pack.read(found)
        path = extra / name
        if not path.is_file() or path.read_bytes() != blob:
            path.write_bytes(blob)
        extra_ui[f'UI/{name}'] = hashlib.sha256(blob).hexdigest()
    import_skins(pack, out / 'character')
    import_expert_ghosts(pack, out / 'ghosts')
    menus = {'version': 1, 'variant0': variant_zero_names(pack), 'ui-extra': extra_ui, 'alphabetical': {'CT': alphabetical(pack)},
             'credits': track_credits(pack), 'build': build_string(pack)}
    text = json.dumps(menus, indent=1, ensure_ascii=False) + chr(10)
    path = out / 'menus.json'
    if not path.is_file() or path.read_text(encoding='utf-8') != text:
        path.write_text(text, encoding='utf-8')
    result = {'version': 1, 'pack': pack.version(), 'ui': ui,
              'flags': {kind: sets[kind]['flags'] for kind in SETS},
              'cups': {**{kind: sets[kind]['cups'] for kind in SETS}, **({ARENA_SET: (len(arenas) + 3) // 4} if arenas else {})},
              'tracks': chosen, 'arenas': arenas}
    text = json.dumps(result, indent=1, ensure_ascii=False) + '\n'
    path = out / 'catalog.json'
    if not path.is_file() or path.read_text(encoding='utf-8') != text:
        path.write_text(text, encoding='utf-8')
    print(f'Retro Rewind {result["pack"]}: {len(chosen)} tracks, {len(arenas)} arenas, {len(wanted_strm)} music files')
    return result


if __name__ == '__main__':
    if len(sys.argv) >= 4 and sys.argv[1] == 'import':
        import_pack(sys.argv[2], Path(sys.argv[3]))
    elif len(sys.argv) >= 3 and sys.argv[1] == 'list':
        print(json.dumps(catalog(Pack(sys.argv[2])), indent=1, ensure_ascii=False))
    else:
        raise SystemExit(__doc__)
