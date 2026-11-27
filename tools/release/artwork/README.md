# Supplied HOME artwork

- `icon.png`: the supplied Mario icon (256x256, Mario over a rainbow, the supplied
  PNG as is). `tools/build.py` scales it to the HOME
  icon's 48 and 24 pixels.
- `logo.png`: the supplied Mario Kart WiiDS logo (2000x718, converted losslessly
  from the supplied WebP). Builds without Retro Rewind use it on the HOME banner,
  the title screen (`tools/title_logo.py`) and the race loading picture; with
  Retro Rewind those show Retro Rewind's own logo, taken from your Retro Rewind
  download when you build (`tools/rr_logo.py`), never stored here.
- `banneraudio.wav`: the earlier banner sound, kept for manual builds. `tools/build.py` uses the start of the Disc Channel banner sound from your disc instead.
- `manifest.json`: SHA-256 fingerprints and audio source/format details.

These two PNGs and the banner sound are explicit publication
exceptions alongside the eight inherited MK7 map markers. Inclusion does not
extend the code license to these media assets.
Do not add a CGFX model, banner binary, game texture dump, native Mii resource
or personal save to this directory. Generate the main banner model from the
builder's own USA Mario Kart Wii disc outside the repository (with Retro
Rewind, its Bill Board skin on the Wild Wing from the builder's own Retro
Rewind download).
