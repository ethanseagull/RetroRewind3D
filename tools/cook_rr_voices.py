#!/usr/bin/env python3
"""Retro Rewind's skin voices and sound effects, indexed for the game.

Retro Rewind (Race/CustomCharacterVoice.cpp, Sound/CustomCharacterSoundEffects.cpp)
reads loose files from /sound: GRP_VO_<CODE>-<slot><type>.<brwsd|brbnk>[.<source>]
(a skin's voice group item, authored for the source character's voice layout
when suffixed), <c>-<slot>.silent (a silent skin) and <fileId>.<c>-<slot>.<ext>
(a BRSAR file replaced for a local skinned racer). With --pack (the work
folder's retro-rewind.json, which names the player's Retro Rewind folder) this
first copies the pack's Character/Sound into data/retro-rewind/skin-sound
(tools/retro_rewind.py's reader, as its other skin files); the game reads them
from stream.pak as audio/rr-voice/<lower-case name> (stored, so a wave is one read).

This writes build/rr-voices/index.bin, which the game reads once
(src/rr_skin_voice.cpp): the BRSAR's voice group labels (Retro Rewind finds
groups by label), each BRSAR file's kind (the group item's magic), and per
skin file its layout as Retro Rewind's ReadVoiceFileLayout finds it (the
RWSD/RBNK size, then the RWAR at the next 32-byte boundary or the first RWAR
after it) with the RWAR's wave table. Little endian:

  'RRVI' u32 version=1
  u32 groups; per group: u16 id, u8 length, label
  u32 files; u8 kind per BRSAR file (0 other, 1 RWSD, 2 RBNK, 3 RSEQ, 4 RSTM)
  u32 entries; per entry, sorted by name: u8 length, name, u32 mainSize,
      u32 rwarOffset, u32 rwarSize, u32 waves, waves * (u32 offset, u32 size)
      (offset: the RWAV from the RWAR start; mainSize 0: a .silent marker or a
      file that is not the format it is named, which Retro Rewind sees but skips)

Writes nothing (and removes the index) when no skin sound was imported.

    python3 tools/cook_rr_voices.py [--pack <work>/retro-rewind.json]
"""
import argparse
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from nw4r_audio import Rsar  # noqa: E402

# Not under data/retro-rewind/character: tools/retro_rewind.py removes what it did not copy there.
SOURCE = ROOT / 'data/retro-rewind/skin-sound'
BRSAR = ROOT / 'data/extracted/sound/revo_kart.brsar'
OUT = ROOT / 'build/rr-voices'
KINDS = {b'RWSD': 1, b'RBNK': 2, b'RSEQ': 3, b'RSTM': 4}


def be32(d, o):
    return struct.unpack_from('>I', d, o)[0]


def align(v):
    return (v + 0x1f) & ~0x1f


def layout(data, magic):
    """ReadVoiceFileLayout + FindVoiceWaveData (CustomCharacterVoice.cpp):
    (main size, RWAR offset, RWAR size), or None when the file is not one."""
    if len(data) < 0x20 or data[:4] != magic:
        return None
    size = be32(data, 8)
    if size < 0x20 or size > len(data):
        return None
    start = align(size)

    def rwar_at(o):
        if o + 0x20 <= len(data) and data[o:o + 4] == b'RWAR':
            n = be32(data, o + 8)
            if n >= 0x20 and o + n <= len(data):
                return n
        return 0

    if start < len(data):
        n = rwar_at(start)
        if n:
            return size, start, n
        o = align(start + 0x20)
        while o + 0x20 <= len(data):
            n = rwar_at(o)
            if n:
                return size, o, n
            o += 0x20
    return size, 0, 0


def waves(data, at):
    table = at + be32(data, at + 0x10)
    body = be32(data, at + 0x18)
    out = []
    for i in range(be32(data, table + 8)):
        e = table + 12 + i * 12
        out.append((body + be32(data, e + 4), be32(data, e + 8)))
    return out


def import_sounds(config):
    """The pack's Character/Sound (every file) into SOURCE; files the pack no longer has go."""
    folder = json.loads(Path(config).read_text()).get('source') if Path(config).is_file() else None
    if not folder:
        return
    from retro_rewind import Pack
    pack = Pack(folder)
    SOURCE.mkdir(parents=True, exist_ok=True)
    wanted = set()
    for name, found in sorted(pack.listdir('Character/Sound').items()):
        path = SOURCE / name
        blob = pack.read(found)
        if not path.is_file() or path.stat().st_size != len(blob) or path.read_bytes() != blob:
            path.write_bytes(blob)
        wanted.add(path)
    for path in SOURCE.glob('*'):
        if path.is_file() and path not in wanted:
            path.unlink()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--pack', help="the work folder's retro-rewind.json")
    args = parser.parse_args()
    if args.pack:
        import_sounds(args.pack)
    OUT.mkdir(parents=True, exist_ok=True)
    index = OUT / 'index.bin'
    files = sorted(p for p in SOURCE.glob('*') if p.is_file()) if SOURCE.is_dir() else []
    if not files:
        index.unlink(missing_ok=True)
        (OUT / 'files.json').write_text('{}\n')
        print('no Retro Rewind skin sounds')
        return
    r = Rsar(BRSAR.read_bytes())
    blob = bytearray(b'RRVI' + struct.pack('<I', 1))
    groups = [g for g in r.groups if g['name'] and g['name'].startswith('GRP_VO_')]
    blob += struct.pack('<I', len(groups))
    for g in groups:
        label = g['name'].encode()
        blob += struct.pack('<HB', g['id'], len(label)) + label
    kinds = bytearray(len(r.files))
    for g in r.groups:
        for it in g['items']:
            if it['size'] >= 4 and it['fileId'] < len(kinds) and not kinds[it['fileId']]:
                kinds[it['fileId']] = KINDS.get(r.data[g['offset'] + it['offset']:g['offset'] + it['offset'] + 4], 0)
    blob += struct.pack('<I', len(kinds)) + bytes(kinds)
    entries, listing, skipped = [], {}, []
    for path in files:
        name = path.name.lower()
        data = path.read_bytes()
        if name.endswith('.silent'):
            entries.append((name, 0, 0, 0, []))
            continue
        ext = name.split('.')[1] if name.startswith('grp_vo_') else name.split('.')[-1]
        magic = {'brwsd': b'RWSD', 'brbnk': b'RBNK', 'brseq': b'RSEQ', 'brstm': b'RSTM'}.get(ext)
        found = layout(data, magic) if magic else None
        if not found:
            # Present but not the format (pack 6.13.5's GRP_VO_WL-5_GOL_BAD.brwsd is
            # a Windows executable): Retro Rewind sees the file (VoiceFileExists)
            # but cannot patch with it (ReadVoiceFileLayout fails). Indexed, never packed.
            skipped.append(path.name)
            entries.append((name, 0, 0, 0, []))
            continue
        size, at, n = found
        entries.append((name, size, at, n, waves(data, at) if n else []))
        listing['audio/rr-voice/' + name] = str(path)
    entries.sort()
    blob += struct.pack('<I', len(entries))
    for name, size, at, n, table in entries:
        raw = name.encode()
        blob += struct.pack('<B', len(raw)) + raw + struct.pack('<4I', size, at, n, len(table))
        blob += b''.join(struct.pack('<2I', o, s) for o, s in table)
    index.write_bytes(bytes(blob))
    listing['audio/rr-voice/index.bin'] = str(index)
    (OUT / 'files.json').write_text(json.dumps(listing, indent=1, sort_keys=True) + '\n')
    total = sum(Path(p).stat().st_size for p in listing.values())
    print(f'{len(entries)} skin sound files ({sum(1 for e in entries if e[0].endswith(".silent"))} silent markers), '
          f'{len(groups)} voice groups, {total / 1e6:.1f} MB; skipped {len(skipped)}: {skipped[:8]}')


if __name__ == '__main__':
    main()
