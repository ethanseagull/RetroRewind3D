"""The two HOME banner scenes and the one this work directory builds.

funky: Funky Kong on the Flame Runner in his bike cannon pose, from the disc
(Race/Kart/la_bike-fk.szs), under the port's logo (tools/release/artwork/logo.png).

billboard (Retro Rewind): Daisy's "Bill Board" skin (Retro Rewind skin slot 5,
by Dylanmario: a wooden signboard) on the Wild Wing, the wings flapping in the
kart's own dash loop, under Retro Rewind's logo. Both come from the player's
Retro Rewind download at build time (Character/mb_kart-ds-5.szs and the logo
in UI/Title_U.szs, tools/rr_logo.py); the repository holds neither.

extract_banner_sources.py writes the choice to <work>/banner-scene.json.
"""
import json

SCENES = {
    'funky': dict(
        archive='funky-flame', character=22, vehicle=23, vstem='la_bike', bike=True,
        # The bike cannon pose (driverCannonJump: every bike but 26, 29, 35).
        clip='jump', period_ticks=48,
        # Checked on a New 3DS HOME Menu (Nov 13): the whole bike stays on
        # screen at every turn of the spin.
        scale=5.5, lift=.72, yaw=65., world_y=-4.5,
        vehicle_clip=None),
    'billboard': dict(
        archive='rr-skin', character=15, vehicle=7, vstem='mb_kart', bike=False,
        # The signboard has no motion of its own (every clip is one frame).
        clip='drive', period_ticks=40,
        # Console check (Nov 22): HOME's status bar covers the top ~35 px and its
        # camera shows the scene ~10 px higher than bannerview.py: logo lower/smaller.
        scale=5.4, lift=.41, yaw=35., world_y=-4.5, logo_width=28., logo_center=8.0,
        # Wild Wing's kart_model.brres "dash" CHR0 (20 frames) flaps its wings.
        vehicle_clip='dash', vehicle_clip_ticks=40,
        # Console A/B (Nov 22): the usual V flip is
        # right on the HOME Menu; tools' software preview shows the sign
        # upside down, so judge the sign on the console.
        driver_keep_v=False),
}


def load(work):
    path = work / 'banner-scene.json'
    name = json.loads(path.read_text())['scene'] if path.is_file() else 'funky'
    return name, SCENES[name]
