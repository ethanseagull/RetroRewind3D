# Retro Rewind 3D

[![Discord](https://img.shields.io/badge/Discord-Join-5865F2?logo=discord&logoColor=white)](https://discord.gg/vfz8fs6Em)
[![YouTube](https://img.shields.io/badge/YouTube-ethanseagull2-FF0000?logo=youtube&logoColor=white)](https://www.youtube.com/@ethanseagull2)
[![X](https://img.shields.io/badge/X-@ethanseagull2-000000?logo=x&logoColor=white)](https://x.com/ethanseagull2)
[![Release](https://img.shields.io/github/v/release/ethanseagull/RetroRewind3D?label=Release)](https://github.com/ethanseagull/RetroRewind3D/releases/latest)

<p align="center">
  <img src="docs/screenshots/snes-rainbow-road.jpg" alt="SNES Rainbow Road" width="24%">
  <img src="docs/screenshots/n64-bowsers-castle.jpg" alt="N64 Bowser's Castle" width="24%">
  <img src="docs/screenshots/gba-sky-garden.jpg" alt="GBA Sky Garden" width="24%">
  <img src="docs/screenshots/ds-waluigi-pinball.jpg" alt="DS Waluigi Pinball" width="24%">
</p>

Retro Rewind on the 3DS. This is a fork of [Retro Rewind](https://github.com/Retro-Rewind-Team/rr-pulsar)
running on the Mario Kart WiiDS port.

No game files or Retro Rewind files are included. You build it from your own Mario Kart Wii disc and your own copy
of Retro Rewind.

## Features

- All the tracks and arenas from Retro Rewind 6.13.5, plus the 32 original courses
- 150cc, 200cc, 500cc and Mirror
- Offline Time Trials, Knockout, Royale and the rest of Retro Rewind's offline modes
- Dual-screen menus and a DS-style map on the bottom screen
- 3D, 800px Mode, bloom, CRT and dynamic shadows
- Retro visuals to invoke a feeling of nostalgia
- No online play

## What you need

- Your own **Mario Kart Wii USA** disc (RMCE01) as an ISO or WBFS
- **Retro Rewind 6.13.5**, the zip or the `RetroRewind6` folder inside it
- A Windows, macOS or Linux computer with an internet connection and about 110 GB free
- A 3DS with Luma3DS and FBI, and about 6 GB free on the SD card
- DSP firmware dumped with DSP1, if your console has never had homebrew sound

## Building

### Windows

1. Download this repository and unzip it, or clone it.
2. Double-click `Build.bat` and select your disc, then your Retro Rewind download.

It downloads anything else it needs.

### macOS

Install [Homebrew](https://brew.sh), then the tools:

```sh
brew install git python@3.12 node ffmpeg-full gcc@16
curl -LO https://github.com/devkitPro/pacman/releases/latest/download/devkitpro-pacman-installer.pkg
sudo installer -pkg devkitpro-pacman-installer.pkg -target /
```

On Apple Silicon, also run `softwareupdate --install-rosetta`.

Open a new terminal, then build:

```sh
sudo dkp-pacman -Syu --needed --noconfirm 3ds-dev
git clone https://github.com/ethanseagull/RetroRewind3D.git
cd RetroRewind3D
export CXX=g++-16
export FFMPEG="$(brew --prefix ffmpeg-full)/bin/ffmpeg"
python3.12 tools/build.py --disc ~/Games/RMCE01.wbfs --retro-rewind ~/Downloads/RetroRewind6
```

### Linux

On Ubuntu 24.04 (x86-64), install the tools:

```sh
sudo apt update
sudo apt install git python3.12 python3.12-venv build-essential nodejs npm ffmpeg wget
wget https://apt.devkitpro.org/install-devkitpro-pacman
chmod +x install-devkitpro-pacman
sudo ./install-devkitpro-pacman
sudo dkp-pacman -Syu --needed --noconfirm 3ds-dev
```

Then build:

```sh
git clone https://github.com/ethanseagull/RetroRewind3D.git
cd RetroRewind3D
python3.12 tools/build.py --disc ~/Games/RMCE01.wbfs --retro-rewind ~/Downloads/RetroRewind6
```

Other distributions need the same tools: Python 3.12 exactly, GCC 13 or newer,
Node.js, an ffmpeg with soxr, and [devkitPro](https://devkitpro.org/wiki/Getting_Started).

### All systems

Change the two paths to where your disc and Retro Rewind download are. `--retro-rewind` takes the zip or the
`RetroRewind6` folder. It's remembered, so later builds only need `--disc`.

The first build takes an hour or two. Later builds only redo what changed. If a build stops, run it again and it
picks up where it left off. The results are in `build/standard/output`.

Only Windows has been tested so far.

## Installing

1. Copy the `sd/3ds` folder to the root of your SD card.
2. Install the `.cia` file with FBI.

To update, run `Build.bat` again. On macOS or Linux, run `git pull`, then the build command again (with the
`export` lines on macOS). Then copy and install the new files the same way. Your saves are kept.

## Controls

| Button | Action |
| --- | --- |
| Circle Pad | Steer, tilt in the air, aim items |
| A | Accelerate |
| B | Brake and reverse |
| R | Hop and drift, trick off a ramp, dodge a POW |
| L | Use item |
| Y | Switch the lower screen map |
| D-pad | Trick in that direction, Up for a wheelie or to dodge a POW |
| ZR (New 3DS) | Same as D-pad Up |
| X, or ZL | Look behind |
| START | Pause |

## Credits

Retro Rewind is by ZPL and the Retro Rewind team. Their credits, from the team page:

- Developers: ZPL, ppeb, Gab, Jacher, y21, Noël, Dynohack
- Contributors: Rambo, bodacious, Zeraora, Eppe, Ismy, Gaberboo, TheBeefBai, Optllizer, Toadette Hack Fan,
  konekurosawa, Vabold, Nameless
- Retro WFC: ppeb, Jacher, Renverse, Gab, Lami
- WheelWizard: patchzy, WantToBeeMe, lasagna, matellush
- Website: Noël
- Translators: Eppe, Haru, Moo-san, Mosgis, Yawshi, Gab, kytr0nix, Toadette Hack Fan, Krummers, Noël, JGavidia,
  clavey, Ismy, rhproof, Sep, Sinegia, StationAlpha, OrangeCake_, StHydrated, Caxap, Nokiinoka, wrkus, Pattyrix,
  Gui_C__Tuga, Bubble, JMM, ADH, grong, XiaoyeeMoon, Eggzact, Kinsilly, Yauvi
- BKT updaters: Eppe, Evy, Fury, justin, Karson, penrosecat, Shubs
- Community: Gab, Jonny, Roshi, DarkChaos, QSahab, Renverse, Dynohack, wrkus, Fen, Jacher, JP95, Cod, Brazil,
  LuigiTime, sasuke, lotus, Matty, Fendi, Zomb, Empex, Swim, Bad Wolf

Track and music authors are shown in the game when each track starts. Retro Rewind is built on Pulsar by MelgMKW
and MKW-SP by Pablo Stebler.

The 3DS port:

- dudewhat: the original port
- MiniBandit: the continuation this project builds on
- Epic: Redux
- DarthMDev: performance, race sound and menu fixes
- Codiak540 and janedoemk3ds: testing and research
- smol_bug: console photos for the pause screen
- vabold: Kinoko, the physics engine
- noclip.website: BRRES model parsing
- LagoLunatic: gclib
- devkitPro, libctru and Citro3D
- CFL contributors: Mii rendering
- ogws and the mkw decompilation projects
- Project CTR (makerom) and bannertool

## License

GPL-3.0, same as Retro Rewind. See [LICENSE](LICENSE), [NOTICE](NOTICE) and [licenses/](licenses/).
Mario Kart Wii is copyright Nintendo. This is an unofficial fan project, not affiliated with Nintendo or the Retro
Rewind team.
