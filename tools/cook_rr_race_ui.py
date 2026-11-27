#!/usr/bin/env python3
"""Retro Rewind's UI archives as its English game loads them, over the
disc's, before any cook reads them (the race HUD, the menus' fonts and text;
tools/rr_ui_overlay.py has the rules): its Font in assets/race-ui, its
Title_U in assets/menu-ui, the disc's Race and Race_U, then ReplacedAssets'
files over every scene archive that has them. Without Retro Rewind nothing
changes. tools/cook_race_items.py extracts the race archives again and does
the same."""
import hashlib, json
from pathlib import Path
from unpack_szs import unpack
from rr_ui_overlay import ENGLISH_UI_EXTRA, overlay_all, restore_scene_archives

ROOT = Path(__file__).resolve().parents[1]


def main():
    receipt = []
    if not (ROOT / 'data/retro-rewind/ui-extra').is_dir():
        print('Retro Rewind race UI archives: none')
        return
    restore_scene_archives()
    # English loads the disc's Race and Race_U (an earlier build laid Retro
    # Rewind's over them here: unpack the disc's again).
    for name in ('Race', 'Race_U'):
        disc = ROOT / 'data/extracted/Scene/UI' / (name + '.szs')
        if disc.is_file():
            unpack(disc, ROOT / 'assets/race-ui' / name)
    for name, folder in (('Font', 'race-ui'), ('Title_U', 'menu-ui')):
        assert name in ENGLISH_UI_EXTRA
        archive = ROOT / 'data/retro-rewind/ui-extra' / (name + '.szs')
        if archive.is_file():
            unpack(archive, ROOT / 'assets' / folder / name)
            receipt.append({'source': 'data/retro-rewind/ui-extra/' + archive.name,
                            'sha256': hashlib.sha256(archive.read_bytes()).hexdigest()})
    replaced = overlay_all()
    out = ROOT / 'build/retro-rewind/race-ui.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({'version': 2, 'archives': receipt, 'replaced': replaced}, indent=1) + chr(10))
    print(f'Retro Rewind UI archives: {len(receipt)}; ReplacedAssets over ' +
          ', '.join(f'{k} ({len(v)})' for k, v in replaced.items()))


if __name__ == '__main__':
    main()
