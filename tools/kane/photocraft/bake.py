"""Build the indexed Kane rifle sheet from the PhotoCraft master."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.runner.bake import ART, PALETTE, finish, indexed
from tools.runner_art import leg_keys
from tools.runner_poses import WALK_ANGLES

OUT = ROOT / 'build/kane'
DEST = ART / 'kane/kane.png'
COLUMNS = len(WALK_ANGLES)


def photocraft():
    cli = os.getenv("PHOTOCRAFT") or shutil.which("photocraft-cli")
    if cli:
        return cli
    path = subprocess.check_output(
        ["flatpak", "info", "--show-location", "ai.storyteller.photocraft"], text=True)
    return Path(path.strip()) / "files/bin/photocraft-cli"


def process(cli, source, dest, *steps):
    args = [cli, "run", source, "--no-gpu"]
    for command, options in steps:
        args.extend(["--cmd", command, "--params", json.dumps(options)])
    subprocess.run([*args, "--out", dest], check=True)


def ink(pixel):
    # The neutral suit and close-cut dark hair share the blue-grey ramp.
    # Hold more of the shadow range to keep the shoulder strap visible.
    r, g, b, alpha = pixel
    if alpha >= 110 and max(r, g, b) - min(r, g, b) < 16:
        return 1 + sum(g >= stop for stop in (35, 66, 100, 141, 196))
    return indexed(pixel)


def grade(edited):
    cli = photocraft()
    master = OUT / 'Kane.pcraft'
    source = OUT / 'Kane-source.png'
    small = OUT / 'Kane-64.png'
    if not edited:
        sheet = Image.new('RGBA', (COLUMNS * 240, 5 * 240))
        for row in range(5):
            for col in range(COLUMNS):
                with Image.open(OUT / 'render' / f'{row}_{col}.png') as cell:
                    if cell.mode != 'RGBA' or cell.size != (240, 240):
                        raise ValueError(f'Invalid capture {row}/{col}')
                    sheet.paste(cell, (col * 240, row * 240))
        sheet.save(source)
        process(cli, source, master,
                ('filter.sharpen.unsharpMask', dict(amount=96, radius=3, threshold=5)),
                ('layer.newAdjustmentLayer.brightnessContrast',
                 dict(brightness=3, contrast=9, name='Jacket and shirt')),
                ('layer.newAdjustmentLayer.vibrance',
                 dict(vibrance=15, saturation=3, name='Skin and steel')))
    size = COLUMNS * 64, 5 * 64
    process(cli, master, small, ('image.imageSize', dict(width=size[0], height=size[1],
                                                          resample='bicubicSharper')))
    with Image.open(small) as image:
        if image.mode != 'RGBA' or image.size != size:
            raise ValueError('Expected 64×64 RGBA cells')
        return image.copy()


def bake(edited):
    graded = grade(edited)
    layout = json.loads((ART / 'armory.json').read_text())
    sheet = Image.new('P', (COLUMNS * 64, 9 * 64))
    sheet.putpalette(PALETTE)
    with Image.open(ART / 'armory.png') as lynch:
        if lynch.getpalette()[:48] != PALETTE:
            raise ValueError('Cast palette changed')
        for col, angle in enumerate(WALK_ANGLES):
            x = col * 64
            for row in range(5):
                raw = graded.crop((x, row * 64, x + 64, row * 64 + 64))
                cell = Image.new('P', (64, 64))
                cell.putpalette(PALETTE)
                cell.putdata([ink(raw.getpixel((u, v))) for v in range(64) for u in range(64)])
                finish(cell, 'Kane')
                if row:
                    # The rifle stance holds still through recoil and reload.
                    # Reuse the sight legs where the posed silhouettes agree.
                    if row == 1:
                        sight = cell.crop((0, 32, 64, 64))
                    elif row in (2, 3):
                        legs = cell.crop((0, 32, 64, 64))
                        if all(bool(a) == bool(b) for a, b in zip(legs.tobytes(), sight.tobytes())):
                            cell.paste(sight, (0, 32))
                    sheet.paste(cell, (x, (row + 4) * 64))
                else:
                    # Reuse the exact leg parts, including both passing steps.
                    for phase, key in enumerate(leg_keys(angle)):
                        i = layout.index([angle, 2, key])
                        u, v = (i % 8) * 64, (i // 8) * 64
                        sheet.paste(cell.crop((0, 0, 64, 32)), (x, phase * 64))
                        sheet.paste(lynch.crop((u, v + 32, u + 64, v + 64)), (x, phase * 64 + 32))

            for row in range(9):
                cell = sheet.crop((x, row * 64, x + 64, row * 64 + 64))
                bounds = cell.getbbox()
                if not bounds or min(bounds[:2]) == 0 or max(bounds[2:]) == 64:
                    raise ValueError(f'Empty or clipped cell {angle}/{row}: {bounds}')
    DEST.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(DEST, bits=4, transparency=0)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--edited', action='store_true', help='reuse the edited PhotoCraft master')
    bake(parser.parse_args().edited)
