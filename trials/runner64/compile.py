"""Build the trial's 4bpp tile dictionary from the indexed Runner atlas."""
import json
from pathlib import Path
from PIL import Image
from bake import ART, ROOT, SHEET

NAMES = 'idle stepL passL stepR passR runL runR left right cover rise plant tuck raise sight recoil magazine'.split()


def compile_sheet():
    patches = json.loads((ROOT/'game/generated/doorway.json').read_text())['sprite_patches']
    if [p['id'] for p in patches[16:]] != NAMES or any(
            (p['tile_index'], p['width'], p['height'], p['pivot_x'], p['pivot_y']) !=
            (256 + i*16, 32, 32, 16, 32) for i, p in enumerate(patches[16:])):
        raise ValueError('Runner trial requires the original shop patches and pivots')
    sheet = Image.open(SHEET)
    if (sheet.size != (512, 192) or sheet.mode != 'P' or sheet.getextrema()[1] > 15 or
            sheet.info.get('transparency') != 0 or
            sheet.getpalette()[:48] != Image.open(ART/'actors.png').getpalette()[:48]):
        raise ValueError('Runner requires a 512x192 indexed shop atlas with transparent zero')
    poses = []
    for i, name in enumerate(NAMES):
        x, y = 64*(i%8), 64*(i//8)
        pose = sheet.crop((x, y, x+64, y+64))
        if not pose.getbbox():
            raise ValueError(f'empty pose {name}')
        poses.append(pose)
    # The barrel extends right in the intermediate zoom. Center its visible
    # extent in the OBJ and include two top-anchored crops for closer views.
    raise_pose = poses[13]
    l, t, r, b = raise_pose.getbbox()
    if l < 14 or r > 62 or t < 4:
        raise ValueError('raise pose exceeds the shifted aim window')
    poses[13] = raise_pose.crop((6, 0, 70, 64))
    poses.extend(raise_pose.crop((6, -dy, 70, 64-dy)) for dy in (4, 8))
    tiles, ids = {}, []
    for pose in poses:
        for y in range(0, 64, 8):
            for x in range(0, 64, 8):
                raw = pose.crop((x, y, x+8, y+8)).tobytes()
                tile = bytes(a | b << 4 for a, b in zip(raw[::2], raw[1::2]))
                ids.append(tiles.setdefault(tile, len(tiles)))
    return list(tiles), ids


def emit():
    tiles, ids = compile_sheet()
    out = ROOT/'build/runner64/runner_art.hpp'
    out.parent.mkdir(exist_ok=True, parents=True)
    with out.open('w') as header:
        print('#pragma once\n#include <cstdint>\nnamespace runner64 {', file=header)
        print('alignas(4) inline constexpr uint16_t tiles[][16] = {', file=header)
        for tile in tiles:
            print('    {' + ','.join(str(a | b << 8) for a, b in zip(tile[::2], tile[1::2])) + '},', file=header)
        print('};\ninline constexpr uint16_t ids[][64] = {', file=header)
        for i in range(0, len(ids), 64):
            print('    {' + ','.join(map(str, ids[i:i+64])) + '},', file=header)
        print('};\n}', file=header)
    print(f'Runner64 unique tiles={len(tiles)} dictionary={32*len(tiles)} maps={2*len(ids)} bytes')


if __name__ == '__main__':
    emit()
