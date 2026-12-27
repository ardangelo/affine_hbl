"""Refine the grade animation in PhotoCraft and preview its row-40 splice."""
import json
from pathlib import Path
import sys

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.runner.bake import ART, PALETTE, stabilize
from tools.runner.stride import refine
from tools.runner_poses import ANGLES, source_id

VIEWS = (22, -26, 0, 157, -158)


def bake():
    atlas = Image.new('P', (1024, 320))
    atlas.putpalette(PALETTE)
    keys = [(angle, i) for angle in VIEWS for i in range(16) if angle or i >= 8]
    cells = refine('incline', [f'{a}_{i}' for a, i in keys], 12)
    frames = {(a, 0, i): cell for (a, i), cell in zip(keys, cells)}
    stabilize(frames, PALETTE)
    walk = json.loads((ART/'armory.json').read_text())
    with Image.open(ART/'armory.png') as walking, Image.open(ART/'sprint.png') as running:
        for (angle, _, col), cell in frames.items():
            if col < 8:
                index = walk.index([angle, 2, source_id(angle, col%4+1)])
                src, x, y = walking, index%8*64, index//8*64
            else:
                src, x, y = running, col%4*64, ANGLES.index(angle)*64
            cell.paste(src.crop((x, y, x+64, y+40)))
            atlas.paste(cell, (col*64, VIEWS.index(angle)*64))
    atlas.save(ART/'incline.png', bits=4, transparency=0)


if __name__ == '__main__':
    bake()
