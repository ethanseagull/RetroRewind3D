#!/usr/bin/env python3
"""DS Waluigi Pinball's sky from Mario Kart DS, in tools/export_brres.ts's export
format, so tools/cook_model.py cooks it as course_120_sky in place of Retro
Rewind's vrcorn_model.brres (tools/build.py course_row). The user's exception
(Nov 21): assets/waluigi_pinball/sky.json (course_model_V.nsbmd: 26 triangles,
positions x posScale, texcoords in texels) and pin_sky1.png (64x128, the 4x4
texel texture decoded), from the user's own dump.

- Ours, like every race sky, is fixed in the world: scaled to Retro Rewind's
  own dome (radius 159443 at the floor ring), centred on the course's middle
  in x and z. Mario Kart DS shows the sky black with stars right down to the
  course (the user's reference, Nov 21); the texture's dark-blue horizon glow
  (its rows 88-127, the walls' lower part: T clamps to row 127 below them)
  never shows there. The glow is taken out of the texture (below), and the
  dome sits low so the starry rows reach down to the horizon: the glow's
  former top (wall height 146.9 of the DS model) at the course's lowest
  point (y 8215), below every camera's horizon. (Centred on the camera
  height, as first done, the glow rose up to 17 degrees above the horizon.)
- Material as the DS's: the texture times the (white) vertex colour, unlit,
  wrap S repeat, T clamp (the walls' T runs to 192, so their lower third
  takes the texture's last row), no animation. Drawn from both sides.
  The fog index stays Retro Rewind's sky's (0: the course fog's sky rule,
  retail word 3), the projection the race skies' (src/renderer.cpp).
- Texture 2x by nearest neighbour (128x256): about one texel a pixel on the top
  screen, the DS's unfiltered star pixels kept sharp under the 3DS's bilinear
  filter (1x, 2x and 4x were compared).
usage: export_ds_sky.py <out folder>"""
import json
import struct
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'assets/waluigi_pinball'
CENTRE_XZ = (1313.0, 3672.0)        # course_120's model bounds' middle (x, z)
COURSE_BOTTOM = 8215.0               # course_120's model bounds' lowest y
GLOW_TOP = 146.9                     # DS wall height where T = 88 (the glow's first row)
RADIUS = 159443.0                    # Retro Rewind's vrcorn dome
UPSCALE = 2
IDENTITY = {str(i): 1 if i in (0, 5, 10, 15) else 0 for i in range(16)}
CHANNEL = {'lightingEnabled': False, 'matColorSource': 1, 'ambColorSource': 0, 'litMask': 0, 'diffuseFunction': 2, 'attenuationFunction': 1}
TEV = {'colorInA': 15, 'colorInB': 8, 'colorInC': 10, 'colorInD': 15, 'colorOp': 0, 'colorBias': 0, 'colorScale': 0, 'colorClamp': True,
       'colorRegId': 0, 'alphaInA': 7, 'alphaInB': 4, 'alphaInC': 5, 'alphaInD': 7, 'alphaOp': 0, 'alphaBias': 0, 'alphaScale': 0,
       'alphaClamp': True, 'alphaRegId': 0, 'texCoordId': 0, 'texMap': 0, 'channelId': 0, 'konstColorSel': 12, 'konstAlphaSel': 28,
       'indTexStage': 0, 'indTexFormat': 0, 'indTexBiasSel': 0, 'indTexAlphaSel': 0, 'indTexMatrix': 0, 'indTexWrapS': 0,
       'indTexWrapT': 0, 'indTexAddPrev': False, 'indTexUseOrigLOD': False, 'texSwapTable': [0, 1, 2, 3], 'rasSwapTable': [0, 1, 2, 3]}


def gx_rgba8(im):
    """GX RGBA8: 4x4 tiles, 16 AR pairs then 16 GB pairs."""
    w, h = im.size
    px = im.convert('RGBA').load()
    out = bytearray()
    for ty in range(0, h, 4):
        for tx in range(0, w, 4):
            texels = [px[tx + i % 4, ty + i // 4] for i in range(16)]
            out += bytes(v for r, g, b, a in texels for v in (a, r))
            out += bytes(v for r, g, b, a in texels for v in (g, b))
    return bytes(out)


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    for stale in out.iterdir():
        if stale.is_file():
            stale.unlink()
    sky = json.loads((SOURCE / 'sky.json').read_text())
    texture = Image.open(SOURCE / sky['texture']).convert('RGBA')
    w, h = sky['width'], sky['height']
    if texture.size != (w, h):
        raise SystemExit('unexpected DS sky texture size')
    # No blue band (the user, Nov 21: Mario Kart DS shows the sky black with
    # stars down to the course): every blue-tinted texel of the texture's lower
    # rows turns black; the stars (grey texels) stay as they are.
    rgba = texture.tobytes()
    texels = [rgba[i:i + 4] for i in range(0, len(rgba), 4)]
    texture = Image.frombytes('RGBA', texture.size, b''.join(bytes((0, 0, 0, t[3])) if t[2] > max(t[0], t[1]) + 4 else t for t in texels))
    big = texture.resize((w * UPSCALE, h * UPSCALE), Image.Resampling.NEAREST)
    (out / 'tex_0.bin').write_bytes(gx_rgba8(big))
    # Also as a prepared image: the cook takes it as a replacement texture, so the
    # world-mip cook makes its levels instead of looking for it in the track's BRRES.
    big.save(out / 'pin_sky1.png')
    floor = max(abs(v[0]) for t in sky['triangles'] for v in t if abs(v[2]) < 1e-3 and v[1] < 0)   # floor ring radius (474)
    scale = RADIUS / floor
    centre = (CENTRE_XZ[0], COURSE_BOTTOM - GLOW_TOP * scale, CENTRE_XZ[1])
    vertices = []
    for t in sky['triangles']:
        for x, y, z, s, tt, r, g, b in t:
            # Export UVs: the GX t flipped (tools/export_brres.ts), in texture units.
            u, v = s / w, 1 - tt / h
            vertices.append([centre[0] + x * scale, centre[1] + y * scale, centre[2] + z * scale, 0, 1, 0, u, v, u, v, r, g, b, 255])
    sampler = {'name': 'pin_sky1', 'namePalette': None, 'lodBias': 0, 'wrapS': 1, 'wrapT': 0, 'minFilter': 1, 'magFilter': 1}
    material = {'index': 0, 'name': 'pin_sky1', 'translucent': False, 'lightSetIdx': -1, 'fogIdx': 0,
                'gxMaterial': {'name': 'pin_sky1', 'cullMode': 0, 'lightChannels': [{'alphaChannel': CHANNEL, 'colorChannel': CHANNEL}],
                               'texGens': [{'type': 1, 'source': 4, 'matrix': 60, 'normalize': False, 'postMatrix': 64}],
                               'tevStages': [TEV], 'indTexStages': [],
                               'alphaTest': {'compareA': 7, 'referenceA': 0, 'op': 0, 'compareB': 7, 'referenceB': 0},
                               'ropInfo': {'fogType': 0, 'fogAdjEnabled': False, 'blendMode': 0, 'blendSrcFactor': 4, 'blendDstFactor': 5,
                                           'blendLogicOp': 3, 'depthTest': True, 'depthFunc': 3, 'depthWrite': True, 'colorUpdate': True,
                                           'alphaUpdate': False},
                               'usePnMtxIdx': True, 'hasDynamicAlphaTest': False, 'hasPostTexMtxBlock': True, 'hasLightsBlock': False,
                               'hasFogBlock': False},
                'samplers': [sampler],
                'texSrts': [{'refCamera': -1, 'refLight': -1, 'mapMode': 0, 'srtMtx': IDENTITY, 'effectMtx': IDENTITY}],
                'indTexMatrices': [], 'colorMatRegs': [{'r': 1, 'g': 1, 'b': 1, 'a': 1}, {'r': 0, 'g': 0, 'b': 0, 'a': 1}],
                'colorAmbRegs': [{'r': 0, 'g': 0, 'b': 0, 'a': 1}, {'r': 0, 'g': 0, 'b': 0, 'a': 0}],
                'colorRegisters': [{'r': 0, 'g': 0, 'b': 0, 'a': 0}] * 4, 'colorConstants': [{'r': 0, 'g': 0, 'b': 0, 'a': 0}] * 4}
    # flags: unlit (8), both sides (4), wrap S repeat (1 << 8), wrap T clamp.
    shape = {'name': 'pin_sky1', 'material': 'pin_sky1', 'sourceMaterial': material, 'primaryMap': 0, 'secondaryMap': -1, 'texture': 0,
             'secondary': -1, 'constant': 0xffffffff, 'lightingMode': 0, 'uvVelocity': [0, 0, 0, 0], 'animationFrames': 0, 'uvLoop': False,
             'flags': 8 | 4 | (1 << 8), 'vertices': vertices, 'tevStages': 1, 'reflection': None, 'textureAlphaAdd': False,
             'skyScreenBlend': False, 'skyRasterAdd': False, 'dotMatrixScreen': False, 'retail': {'word': 3, 'ambient': 0, 'add': 0}}
    model = {'textures': [{'name': 'pin_sky1', 'file': 'tex_0', 'width': w * UPSCALE, 'height': h * UPSCALE, 'format': 6, 'paletteFormat': None}],
             'models': [{'name': 'vrcorn', 'shapes': [shape], 'sampleFrame': 0, 'duration': 0}], 'lighting': 'retail',
             'limitations': ['Static bind pose', 'Mario Kart DS sky (course_model_V) in place of the track\'s vrcorn_model']}
    (out / 'model.json').write_text(json.dumps(model, indent=2) + '\n')
    (out / 'materials.json').write_text(json.dumps([{'name': 'vrcorn', 'materials': [material]}], indent=2) + '\n')
    for name in ('animations.json', 'srt0.json'):
        (out / name).write_text('[]\n')
    print(f'DS sky: {len(vertices) // 3} triangles, scale {scale:.1f}, centre y {centre[1]:.0f}, texture {w * UPSCALE}x{h * UPSCALE}')


if __name__ == '__main__':
    main()
