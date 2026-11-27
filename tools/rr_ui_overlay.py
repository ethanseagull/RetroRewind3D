#!/usr/bin/env python3
"""Retro Rewind's UI archives as its English game loads them (the player's
pack: RetroRewind6.xml, PulsarEngine/IO/Misc.cpp and Languages.cpp at 5211cdce).

- Font.szs and Title_U.szs replace the disc's (tools/retro_rewind.py copies
  them to data/retro-rewind/ui-extra). Its UI/Race.szs is loaded only for the
  other languages (/Xcene/UI/Race.szs, Languages.cpp RenameRace) and its
  UI/Race_U.szs not at all, so English races use the disc's Race and Race_U.
  Its UI/Common.szs and UI/Common_U.szs are the disc's Race/Common.szs and
  Race/Common_U.szs, byte for byte.
- ReplacedAssets.szs is loaded as the first archive of every UI scene's
  holder (LoadAssetsFile, UI archive 0). A layout reads its files from the
  first archive that has them (nw4r MultiArcResourceAccessor, attached in
  archive order), so its files win over the scene archive's: the title's
  PressStart control lower, under Retro Rewind's logo, the race's course name
  banner, the Mirror slot's class icon and the rest.
- UIAssets.szs and RaceAssets.szs are the last archive: they add files.

Without Retro Rewind nothing changes."""
import hashlib, shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ENGLISH_UI_EXTRA = ('Font', 'Title_U')
REPLACED = ROOT / 'data/retro-rewind/assets/ReplacedAssets.szs'
UNPACKED = ROOT / 'assets/menu-ui/ReplacedAssets'
# Kept from the scene archive: Retro Rewind's team plate layout drew the
# team-confirm plates without their red and blue (its ExtendedTeamSelect
# colours them in code, not ported); to check against the Wii.
KEEP = {'control/blyt/common_w051_team_blue_red_chara_point.brlyt'}


def replaced_assets():
    """assets/menu-ui/ReplacedAssets unpacked from the pack (again when it
    changes), or None without Retro Rewind."""
    if not REPLACED.is_file():
        return None
    digest = hashlib.sha256(REPLACED.read_bytes()).hexdigest()
    stamp = UNPACKED / '.source-sha256'
    if not stamp.is_file() or stamp.read_text() != digest:
        from unpack_szs import unpack
        if UNPACKED.exists():
            shutil.rmtree(UNPACKED)
        unpack(REPLACED, UNPACKED)
        stamp.write_text(digest)
    return UNPACKED


def overlay(folder):
    """ReplacedAssets' files over the same paths in one unpacked scene archive
    (assets/menu-ui/Title, assets/race-ui/Race, ...). Returns the paths
    replaced, relative to folder."""
    base = replaced_assets()
    if base is None or not Path(folder).is_dir():
        return []
    replaced = []
    for path in sorted(base.rglob('*')):
        if not path.is_file() or path.name.startswith('.'):
            continue
        rel = path.relative_to(base)
        if rel.as_posix() in KEEP:
            continue
        target = Path(folder) / rel
        if target.is_file():
            if target.read_bytes() != path.read_bytes():
                shutil.copyfile(path, target)
            replaced.append(rel.as_posix())
    return replaced


def restore_scene_archives():
    """Unpack the scene archives again (data/extracted/Scene/UI, as tools/build.py
    extract does), so the overlay below starts from them on every run."""
    from unpack_szs import unpack
    for archive in sorted((ROOT / 'data/extracted/Scene/UI').glob('*.szs')):
        unpack(archive, ROOT / 'assets/menu-ui' / archive.stem)


def overlay_all():
    """Every unpacked UI scene archive the cooks read (menus and race)."""
    out = {}
    for parent in (ROOT / 'assets/menu-ui', ROOT / 'assets/race-ui'):
        if not parent.is_dir():
            continue
        for folder in sorted(p for p in parent.iterdir() if p.is_dir()):
            if folder.name in ('ReplacedAssets', 'UIAssets'):
                continue
            done = overlay(folder)
            if done:
                out[f'{parent.name}/{folder.name}'] = done
    return out
