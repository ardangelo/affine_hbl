"""Refine the new Blender exposures in PhotoCraft, then use the cast palette."""
import json
from pathlib import Path
import sys

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.kane.photocraft.bake import photocraft, process
from tools.runner.bake import ART, OUT, PALETTE, indexed, finish, stabilize
from tools.runner_poses import ANGLES, aim_layout, cover_available


def refine(name, sources, columns):
    cli = photocraft()
    rows = (len(sources)+columns-1)//columns
    sheet = Image.new('RGBA', (columns*240, rows*240))
    for i, source in enumerate(sources):
        with Image.open(OUT/name/(source+'.png')) as cell:
            if cell.mode != 'RGBA' or cell.size != (240,240):
                raise ValueError(source)
            sheet.paste(cell, (i%columns*240, i//columns*240))
    original = OUT/(name+'-source.png')
    master = OUT/(name+'.pcraft')
    small = OUT/(name+'-64.png')
    if '--edited' not in sys.argv:
        sheet.save(original)
        process(cli, original, master,
                ('filter.sharpen.unsharpMask', dict(amount=96, radius=3, threshold=5)),
                ('layer.newAdjustmentLayer.brightnessContrast',
                 dict(brightness=3, contrast=9, name='Separate jacket and denim')),
                ('layer.newAdjustmentLayer.vibrance',
                 dict(vibrance=15, saturation=3, name='Skin and steel')))
    size = columns*64, rows*64
    process(cli, master, small, ('image.imageSize', dict(width=size[0], height=size[1],
                                                         resample='bicubicSharper')))
    with Image.open(small) as im:
        if im.size != size or im.mode != 'RGBA':
            raise ValueError('Expected RGBA PhotoCraft sheet')
        for i, source in enumerate(sources):
            x, y = i%columns*64, i//columns*64
            cell = Image.new('P', (64,64))
            cell.putpalette(PALETTE)
            cell.putdata([indexed(im.getpixel((x+u,y+v))) for v in range(64) for u in range(64)])
            finish(cell, source)
            bounds = cell.getbbox()
            if not bounds or min(bounds[:2]) == 0 or max(bounds[2:]) == 64:
                raise ValueError(f'Clipped {source} at {bounds}')
            yield cell


def sprint():
    keys = [(a,k,p) for a in ANGLES for k in range(4) for p in range(4)]
    cells = refine('sprint', [f'{a}_{k}_{p}' for a,k,p in keys], 16)
    frames = dict(zip(keys,cells))
    stabilize(frames, PALETTE)
    atlas = Image.new('P', (16*64, len(ANGLES)*64))
    atlas.putpalette(PALETTE)
    for i, cell in enumerate(frames.values()):
        atlas.paste(cell, (i%16*64,i//16*64))
    atlas.save(ART/'sprint.png', bits=4, transparency=0)


def crouch():
    layout = json.loads((ART/'armory.json').read_text())
    jobs = {}
    rises = {k:i for i,(k,view,_,_) in enumerate(aim_layout()) if view == "rise"}
    for k in range(4):
        for action in (11, 12):
            index = layout.index([22,k,action])
            jobs[f'22_{k}_{action}'] = ('armory', index%8, index//8)
        for action in (4, 11, 12):
            if cover_available(k, action):
                jobs[f'{k}_{action}'] = ('cover', action, k)
        if k:
            index = rises[k]
            jobs[f'aim_{index}'] = ('aim', index%16, index//16)
    sheets = {name: Image.open(ART/(name+'.png')).copy() for name in ('cover','armory','aim')}
    for (name,x,y), cell in zip(jobs.values(), refine('crouch', jobs, 6)):
        sheets[name].paste(cell, (64*x,64*y))
    for name, sheet in sheets.items():
        sheet.save(ART/(name+'.png'), bits=4, transparency=0)


if __name__ == '__main__':
    sprint()
    crouch()
