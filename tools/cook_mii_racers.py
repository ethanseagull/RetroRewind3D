#!/usr/bin/env python3
"""Cook Mii A/B race bodies and machines from the owner's original disc
(and Retro Rewind's Mii Outfit C from its pack, when the build has one).

Does not contain or generate a person's Mii identity. The race picker supplies
that separately on the console. Existing 24-character garage stays untouched.
"""
import argparse
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
import multiprocessing
SPAWN = multiprocessing.get_context('spawn')  # the same on every OS; fork with threads alive can hang
from functools import partial
import json
from pathlib import Path
import struct
from cook_garage import VEHICLES, EXTRA_NAMES, inspect_driver, inspect_kart, cook_choice
from cook_roster import ROOT, data_partition, sha256
from extract_disc import Disc
from unpack_szs import unpack


# Retro Rewind's outfit C materials light their bodies with lm_0 and a static
# gold_env reflection map in lm_1's place (same sphere-map texgen); the exporter
# knows the retail lm_0/lm_1 pattern only (else: flat albedo). The cooked copy
# names that map lm_1, so the bodies take the retail racer lighting, the runtime
# light texture standing in for the gold reflection. Same length in the string
# pool (u32 length + name); only our exporter reads these copies.
GOLD_ENV = (b'\x00\x00\x00\x08gold_env', b'\x00\x00\x00\x04lm_1\x00\x00\x00\x00')


def outfit_c_lighting(path):
    data = Path(path).read_bytes()
    if GOLD_ENV[0] in data and b'lm_1' not in data:
        Path(path).write_bytes(data.replace(*GOLD_ENV))


def outfit_c_archives():
    """Retro Rewind's Mii Outfit C (Extra/MiiOutfitC.cpp, reimplemented from its
    behaviour): the retail game has the character ids (24 + weight*6 + 4 + sex)
    and the content names (Race/Kart/<vehicle>-<s|m|l>c_mii_<m|f>.szs), not the
    files; the pack's Character/MiiOutfitC holds them (its *_4 files are the
    four-player models, not used here). {lower-case file name: bytes reader};
    empty without a Retro Rewind pack (the work folder's retro-rewind.json)."""
    config = ROOT.parent/'retro-rewind.json'
    folder = json.loads(config.read_text()).get('source') if config.is_file() else None
    if not folder:
        return {}
    from retro_rewind import Pack
    pack = Pack(folder)
    return {name: (lambda found=found: pack.read(found)) for name, found in pack.listdir('Character/MiiOutfitC').items()
            if name.endswith('.szs') and not name.endswith('_4.szs')}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disc', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--jobs', type=int, default=3)
    parser.add_argument('--extract-only', action='store_true')
    parser.add_argument('--sample', action='store_true', help='Only medium male outfit A / standard kart')
    args = parser.parse_args()
    inventory = json.loads((ROOT/'data/extracted/disc-files.json').read_text())
    files = {row['name']: row for row in inventory['files']}
    source = ROOT/'assets/mii-racers'
    source.mkdir(parents=True, exist_ok=True)
    display = (ROOT/'assets/common/kartDriverDispParam.bin').read_bytes()
    if struct.unpack_from('>II', display) != (36, 48):
        raise ValueError('Unexpected original display parameter dimensions')
    disc = Disc(args.disc)
    rows = []
    outfit_c = {} if args.sample else outfit_c_archives()
    # Every outfit C file of the 36 vehicles x 2, or none (a partial set would
    # leave vehicles without a model).
    outfits = 3 if outfit_c and all(f'{stem}-{size}c_mii_{sex}.szs' in outfit_c for size in 'sml'
                                    for _, _, stem in VEHICLES[size] for sex in 'mf') else 2
    try:
        partition = data_partition(disc)
        for weight, size in enumerate('sml'):
            for outfit in range(outfits):
                for sex in range(2):
                    code = f"{size}{'abc'[outfit]}_mii_{'mf'[sex]}"
                    character = 24+weight*6+outfit*2+sex
                    for slot, (vehicle, name, stem) in enumerate(VEHICLES[size]):
                        if args.sample and (code != 'ma_mii_m' or slot != 0):
                            continue
                        original = f'Race/Kart/{stem}-{code}.szs'
                        compressed = source/Path(original).name
                        if outfit < 2:
                            entry = files[original]
                            compressed.write_bytes(partition.read(entry['offset'], entry['size']))
                        else:
                            blob = outfit_c[f'{stem}-{code}.szs']()
                            if not compressed.is_file() or compressed.read_bytes() != blob:
                                compressed.write_bytes(blob)
                        rows.append((weight*outfits*2+outfit*2+sex, slot, code, name, stem, character, vehicle, original, compressed))
    finally:
        disc.f.close()

    # Unpacking and the two node inspections run side by side; the rows keep their order.
    def inspect(row):
        index, slot, code, name, stem, character, vehicle, original, compressed = row
        prefix = f'mii_{code}_{stem}_'
        archive = source/prefix.rstrip('_')
        unpack(compressed, archive)
        if code[1] == 'c':
            outfit_c_lighting(archive/'driver_model.brres')
        driver = inspect_driver(archive)
        kart = inspect_kart(archive)
        # Retro Rewind (GetKartDriverDispEntryHook): kartDriverDispParam has no
        # outfit C columns; C reads the outfit B ones (character - 2).
        display_character = character-2 if (character-24) % 6 >= 4 else character
        seat_y, seat_z = struct.unpack_from('>2f', display, 8+(vehicle*48+display_character)*56)
        return dict(driverIndex=index, slot=slot,
            driver=code, driverSlug=code, name=name, prefix=prefix,
            character=character, vehicle=vehicle, bike=vehicle>=18,
            seatY=seat_y, seatZ=seat_z, archive=original,
            archive_sha256=sha256(compressed), driver_sha256=sha256(archive/'driver_model.brres'),
            kart_sha256=sha256(archive/'kart_model.brres'), clips=driver['chr0'],
            parts=[m['model'] for m in kart['nodes']])
    with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        choices = list(pool.map(inspect, rows))
    audit = dict(version=1, identity=inventory['identity'], sector_h0_verified=True,
                 choices=choices, extraNames=EXTRA_NAMES, sample=args.sample, outfits=outfits)
    (source/('sample-audit.json' if args.sample else 'audit.json')).write_text(json.dumps(audit, indent=2)+'\n')
    if args.extract_only:
        return
    # Separate processes: cook_choice is mostly Python.
    with ProcessPoolExecutor(max_workers=max(1, args.jobs), mp_context=SPAWN) as workers:
        cooked = list(workers.map(partial(cook_choice, output=args.output,
            source_root=source, export_root=ROOT/'assets/mii-racer-parts'), choices))
    target=args.output/'models'/('mii-garage-sample.json' if args.sample else 'mii-garage.json')
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps(dict(audit, choices=cooked), indent=2)+'\n')

if __name__ == '__main__':
    main()
