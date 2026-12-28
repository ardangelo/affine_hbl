"""Render the low rifle stance or bake its eight cells from the captured PNGs.

Run with Blender on Kane-rifle.blend, then run the same script with Python.
"""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = ROOT / 'build/kane'
sys.path.insert(0, str(HERE))


def render():
    import bpy
    from render import rig, frame_camera, WALK_ANGLES, frame

    rig.groups = {name: bpy.data.collections[name] for name in ('Kane', 'Rifle')}
    scene = bpy.context.scene
    scene.frame_set(frame(2, 11))
    scene.cycles.samples = 16
    for col, angle in enumerate(WALK_ANGLES):
        frame_camera(scene, angle, False)
        scene.render.filepath = str(OUT / 'render' / f'cover_{col}.png')
        bpy.ops.render.render(write_still=True)


def bake():
    from PIL import Image
    from bake import ART, COLUMNS, PALETTE, finish, ink, photocraft, process

    source = Image.new('RGBA', (COLUMNS * 240, 240))
    for col in range(COLUMNS):
        with Image.open(OUT / 'render' / f'cover_{col}.png') as cell:
            if cell.mode != 'RGBA' or cell.size != (240, 240):
                raise ValueError(f'Invalid cover capture {col}')
            source.paste(cell, (col * 240, 0))
    path = OUT / 'Kane-cover'
    source.save(path.with_suffix('.png'))
    cli = photocraft()
    master = path.with_suffix('.pcraft')
    process(cli, path.with_suffix('.png'), master,
            ('filter.sharpen.unsharpMask', dict(amount=96, radius=3, threshold=5)),
            ('layer.newAdjustmentLayer.brightnessContrast',
             dict(brightness=3, contrast=9, name='Jacket and shirt')),
            ('layer.newAdjustmentLayer.vibrance',
             dict(vibrance=15, saturation=3, name='Skin and steel')))
    reduced = OUT / 'Kane-cover-64.png'
    process(cli, master, reduced, ('image.imageSize', dict(width=COLUMNS*64, height=64,
                                                            resample='bicubicSharper')))
    sheet = Image.new('P', (COLUMNS*64, 64))
    sheet.putpalette(PALETTE)
    with Image.open(reduced) as image:
        for col in range(COLUMNS):
            raw = image.crop((col*64, 0, col*64+64, 64))
            cell = Image.new('P', (64, 64))
            cell.putpalette(PALETTE)
            cell.putdata([ink(raw.getpixel((x, y))) for y in range(64) for x in range(64)])
            finish(cell, 'Kane')
            bounds = cell.getbbox()
            if not bounds or bounds[0] == 0 or bounds[2] == 64 or bounds[1] < 32 or bounds[3] != 62:
                raise ValueError(f'Invalid crouch bounds for view {col}: {bounds}')
            sheet.paste(cell, (col*64, 0))
    sheet.save(ART / 'kane/kane-cover.png', bits=4, transparency=0)


if __name__ == '__main__':
    if 'bpy' in sys.modules:
        render()
    else:
        bake()
