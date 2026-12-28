"""Render from build/runner/runner.blend, then bake the three Lynch buddy rows with Python."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = ROOT / 'build/kane/blender-aim/lynch'
sys.path.insert(0, str(HERE))


def render():
    import bpy
    from render import rig, cover, frame, WALK_ANGLES, frame_camera

    scene = bpy.context.scene
    rig.rig = scene.objects['Runner controls']
    rig.groups = {name: bpy.data.collections[name] for name in
                  ('Lynch', 'Rifle', 'Rifle load', 'Rifle fire')}
    for name in (*rig.MODELS[1:], 'Pistol', 'Shotgun', 'SMG'):
        for suffix in ('', ' load', ' fire'):
            group = bpy.data.collections.get(name+suffix)
            if group:
                group.hide_render = True
    down = cover.pose(2, 5)
    scene.camera.animation_data_clear()
    scene.render.resolution_x = scene.render.resolution_y = 240
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.cycles.samples = 16
    OUT.mkdir(exist_ok=True, parents=True)
    for row, pose in enumerate((frame(2, 18), down, frame(2, 11))):
        scene.frame_set(pose)
        for col, angle in enumerate(WALK_ANGLES):
            frame_camera(scene, angle, pose == down)
            scene.render.filepath = str(OUT / f'{row}_{col}.png')
            bpy.ops.render.render(write_still=True)


def bake():
    from PIL import Image
    from bake import ART, COLUMNS, PALETTE, finish, indexed, photocraft, process

    source = Image.new('RGBA', (COLUMNS*240, 3*240))
    for row in range(3):
        for col in range(COLUMNS):
            with Image.open(OUT / f'{row}_{col}.png') as raw:
                if raw.mode != 'RGBA' or raw.size != (240, 240):
                    raise ValueError(f'Invalid capture {row}/{col}')
                source.paste(raw, (col*240, row*240))
    source.save(OUT / 'support.png')
    cli = photocraft()
    master = OUT / 'support.pcraft'
    process(cli, OUT / 'support.png', master,
            ('filter.sharpen.unsharpMask', dict(amount=96, radius=3, threshold=5)),
            ('layer.newAdjustmentLayer.brightnessContrast',
             dict(brightness=3, contrast=9, name='Jacket and shirt')),
            ('layer.newAdjustmentLayer.vibrance',
             dict(vibrance=15, saturation=3, name='Skin and steel')))
    reduced = OUT / 'support-64.png'
    process(cli, master, reduced, ('image.imageSize', dict(width=COLUMNS*64, height=192,
                                                            resample='bicubicSharper')))
    sheet = Image.new('P', (COLUMNS*64, 192))
    sheet.putpalette(PALETTE)
    with Image.open(reduced) as image:
        if image.mode != 'RGBA' or image.size != sheet.size:
            raise ValueError('Invalid PhotoCraft resize')
        for row in range(3):
            for col in range(COLUMNS):
                x, y = col*64, row*64
                raw = image.crop((x, y, x+64, y+64))
                cell = Image.new('P', (64, 64))
                cell.putpalette(PALETTE)
                cell.putdata([indexed(raw.getpixel((u, v))) for v in range(64) for u in range(64)])
                finish(cell, 'Lynch')
                left, top, right, bottom = cell.getbbox()
                if not left or not top or right == 64 or bottom == 64:
                    raise ValueError(f'Clipped cell {row}/{col}')
                # Keep the crouch sole aligned to the existing contact pivot.
                if row == 2:
                    cell = cell.crop((0, bottom-62, 64, bottom+2))
                    if cell.getbbox()[1] < 32:
                        raise ValueError(f'High crouch at {col}')
                if row != 1:
                    fixed = cell.crop((0, 0 if row else 32, 64, 32 if row else 64)).getbbox()
                    if ((left < 16 and right > 48) or (fixed and (fixed[0] < 16 or fixed[2] > 48))):
                        raise ValueError(f'Pose too wide for split object at {row}/{col}')
                sheet.paste(cell, (x, y))
    sheet.save(ART / 'lynch-support.png', bits=4, transparency=0)


if __name__ == '__main__':
    if 'bpy' in sys.modules:
        render()
    else:
        bake()
