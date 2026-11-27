#!/usr/bin/env python3
"""Extract the original banner inputs (Funky Kong on the Flame Runner, Race/Common.szs
assembly data, MenuSingle lighting and the Disc Channel banner) from an owner's RMCE01 disc.

With --rr-skin and --rr-title (both from the player's Retro Rewind download) the
banner is the Retro Rewind scene instead (release/banner/banner_scene.py): the
skin's race archive replaces Funky's, and Retro Rewind's logo, lifted from its
title art (tools/rr_logo.py), replaces the port's.

This explicit banner-only stage does not compile the game or consume CGFX.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
SOURCES = {
    'funky-flame': 'Race/Kart/la_bike-fk.szs',
    'common': 'Race/Common.szs',
    'menu-lighting': 'Scene/UI/MenuSingle.szs',
}
# Kept as is: its meta/sound.bin is the Disc Channel banner sound.
RAW = {'opening': 'opening.bnr'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--disc', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--rr-skin', type=Path, help="Retro Rewind's Character/mb_kart-ds-5.szs")
    parser.add_argument('--rr-title', type=Path, help="Retro Rewind's UI/Title_U.szs (its logo)")
    args = parser.parse_args()
    output = args.output.resolve()
    if output == ROOT or ROOT in output.parents:
        parser.error('Use an output directory outside the publication repository.')
    if not args.disc.is_file():
        parser.error('The supplied disc image does not exist.')
    if bool(args.rr_skin) != bool(args.rr_title):
        parser.error('--rr-skin and --rr-title go together.')
    # Import the retained, read-only disc parser only after validating arguments.
    sys.path.insert(0, str(ROOT / 'tools'))
    from extract_disc import Disc
    image = Disc(args.disc)
    try:
        if image.read(0, 6) != b'RMCE01':
            parser.error('The banner recipe requires a USA RMCE01 disc.')
    finally:
        image.f.close()
    output.mkdir(parents=True, exist_ok=True)
    receipt = {'disc_id': 'RMCE01', 'sources': {}}
    for name, source in SOURCES.items():
        archive = output / 'archives' / (name + '.szs')
        archive.parent.mkdir(exist_ok=True)
        subprocess.run([sys.executable, str(ROOT/'tools/extract_disc.py'),
                        str(args.disc.resolve()), str(output/'inventory'),
                        '--file', source, '--to', str(archive)], check=True)
        subprocess.run([sys.executable, str(ROOT/'tools/unpack_szs.py'),
                        str(archive), str(output/'unpacked'/name)], check=True)
        receipt['sources'][source] = {'archive': str(archive.relative_to(output)),
                                     'sha256': hashlib.sha256(archive.read_bytes()).hexdigest()}
    for name, source in RAW.items():
        target = output / 'archives' / (name + Path(source).suffix)
        subprocess.run([sys.executable, str(ROOT/'tools/extract_disc.py'),
                        str(args.disc.resolve()), str(output/'inventory'),
                        '--file', source, '--to', str(target)], check=True)
        receipt['sources'][source] = {'archive': str(target.relative_to(output)),
                                     'sha256': hashlib.sha256(target.read_bytes()).hexdigest()}
    scene, logo = 'funky', output/'source'/'logo.png'
    logo.unlink(missing_ok=True)
    if args.rr_skin:
        scene = 'billboard'
        subprocess.run([sys.executable, str(ROOT/'tools/unpack_szs.py'),
                        str(args.rr_skin), str(output/'unpacked'/'rr-skin')], check=True)
        import rr_logo
        logo.parent.mkdir(parents=True, exist_ok=True)
        rr_logo.logo(args.rr_title).save(logo)
        for key, path in (('retro-rewind skin', args.rr_skin), ('retro-rewind title', args.rr_title)):
            receipt['sources'][key] = {'archive': path.name, 'sha256': hashlib.sha256(path.read_bytes()).hexdigest()}
    (output/'banner-scene.json').write_text(json.dumps({'scene': scene})+'\n')
    (output/'banner-source-receipt.json').write_text(json.dumps(receipt, indent=2)+'\n')
    print('Extracted original banner model, animation, assembly and lighting inputs.')
    print('CGFX conversion and HOME packaging are separate steps.')


if __name__ == '__main__':
    main()
