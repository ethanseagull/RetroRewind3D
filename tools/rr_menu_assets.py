#!/usr/bin/env python3
"""Retro Rewind's own menu assets, from the player's pack (tools/retro_rewind.py
copies them to data/retro-rewind/): Assets/UIAssets.szs holds its pages'
layouts and controls (cup page, arrows, settings, transmission, TT modes,
the engine-class keypad), its cup icons and its English text (message/Menu.bmg
over the disc's Menu.bmg, message/Common.bmg for its own pages).

Without an imported pack every function returns nothing and the menus cook as
before."""
import hashlib, json, shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / 'data/retro-rewind'
UI_ASSETS = PACK / 'assets/UIAssets.szs'
UNPACKED = ROOT / 'assets/menu-ui/UIAssets'

# The UIAssets controls the ported pages read (their names do not clash with
# the disc's; UIAssets' own Back.brctr is left out for that reason).
CONTROLS = [f'button/ctrl/{n}.brctr' for n in (
    'CupsArrowL', 'CupsArrowR', 'PULSelectCup', 'PULrseSelectCup', 'PulTTTwo', 'PulTTFour', 'Settings1P', 'Settings',
    'SettingsPageSelect', 'RegisterFriendKeyboard', 'CustomEngineEditBox', 'FriendCodeEditBoxLetter', 'item_window_new',
    # The ghost page (ExpGhostSelect.cpp): its smaller list buttons and the Select Ghost toggle.
    'GhostListButton', 'SelectGhost')]
CONTROLS += [f'control/ctrl/{n}.brctr' for n in (
    # PULGhostInfo: the ghost page's ghost info (ExpGhostSelect.cpp LoadCustomGhostInfoBRCTR).
    'PULSelectNULL', 'PULInstruction', 'PULGhostInfo', 'RadioBase', 'RadioOption', 'UpDownBase', 'UpDownL', 'UpDownR', 'UpDownText', 'UpDownValue')]


def ui_assets():
    """assets/menu-ui/UIAssets, unpacked from the pack's UIAssets.szs (again
    when that file changes); None without Retro Rewind."""
    if not UI_ASSETS.is_file():
        return None
    digest = hashlib.sha256(UI_ASSETS.read_bytes()).hexdigest()
    stamp = UNPACKED / '.source-sha256'
    if not stamp.is_file() or stamp.read_text() != digest:
        from unpack_szs import unpack
        if UNPACKED.exists():
            shutil.rmtree(UNPACKED)
        unpack(UI_ASSETS, UNPACKED)
        stamp.write_text(digest)
    return UNPACKED


COMMON_ASSETS = PACK / 'assets/CommonAssets.szs'
COMMON_UNPACKED = ROOT / 'assets/common-rr'


def common_assets():
    """assets/common-rr, unpacked from the pack's CommonAssets.szs (Pulsar's
    third archive of the race's Common holder: its files win over
    Race/Common.szs'); None without Retro Rewind."""
    if not COMMON_ASSETS.is_file():
        return None
    digest = hashlib.sha256(COMMON_ASSETS.read_bytes()).hexdigest()
    stamp = COMMON_UNPACKED / '.source-sha256'
    if not stamp.is_file() or stamp.read_text() != digest:
        from unpack_szs import unpack
        if COMMON_UNPACKED.exists():
            shutil.rmtree(COMMON_UNPACKED)
        unpack(COMMON_ASSETS, COMMON_UNPACKED)
        stamp.write_text(digest)
    return COMMON_UNPACKED


RACE_ASSETS = PACK / 'assets/RaceAssets.szs'
RACE_UNPACKED = ROOT / 'assets/race-ui/RaceAssets'


def race_assets():
    """assets/race-ui/RaceAssets, unpacked from the pack's RaceAssets.szs
    (the race scene's added UI archive: Pulsar's HUD controls, the Feather and
    Mega Thunder Cloud item icons); None without Retro Rewind."""
    if not RACE_ASSETS.is_file():
        return None
    digest = hashlib.sha256(RACE_ASSETS.read_bytes()).hexdigest()
    stamp = RACE_UNPACKED / '.source-sha256'
    if not stamp.is_file() or stamp.read_text() != digest:
        from unpack_szs import unpack
        if RACE_UNPACKED.exists():
            shutil.rmtree(RACE_UNPACKED)
        unpack(RACE_ASSETS, RACE_UNPACKED)
        stamp.write_text(digest)
    return RACE_UNPACKED


def controls():
    """The UIAssets controls the ported pages use, or [] without Retro Rewind."""
    base = ui_assets()
    return [base / c for c in CONTROLS] if base else []


def messages():
    """(Menu.bmg, Common.bmg) of UIAssets as {id: text}: Menu.bmg replaces the
    disc's messages with the same ids, Common.bmg holds Pulsar's own pages'."""
    base = ui_assets()
    if not base:
        return {}, {}
    from menu_layout import messages as read
    return read(base / 'message/Menu.bmg'), read(base / 'message/Common.bmg')


def catalog():
    """data/retro-rewind/catalog.json (tools/retro_rewind.py), or None."""
    path = PACK / 'catalog.json'
    return json.loads(path.read_text(encoding='utf-8')) if path.is_file() else None


def menus():
    """data/retro-rewind/menus.json (tools/retro_rewind.py): the text the
    catalog leaves out (variant 0 names), or {}."""
    path = PACK / 'menus.json'
    return json.loads(path.read_text(encoding='utf-8')) if path.is_file() else {}
