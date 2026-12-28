"""Refine Kane's player cells and register them against the shared gait."""
from pathlib import Path
import sys

from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from bake import ART, OUT, PALETTE, finish, ink, photocraft, process
from tools.runner_poses import ANGLES, COVER_NAMES, cover_available, layout

OUT = OUT / 'player'
DEST = ART / 'kane'


def grade(name, keys, cols):
    rows = (len(keys)+cols-1)//cols
    sheet = Image.new('RGBA', (cols*240, rows*240))
    for i, key in enumerate(keys):
        with Image.open(OUT / name / (key + '.png')) as cell:
            if cell.mode != 'RGBA' or cell.size != (240, 240):
                raise ValueError(f'Invalid {name} capture {key}')
            sheet.paste(cell, (i%cols*240, i//cols*240))
    source = OUT / (name+'-source.png')
    master = OUT / (name+'.pcraft')
    reduced = OUT / (name+'-64.png')
    sheet.save(source)
    cli = photocraft()
    process(cli, source, master,
            ('filter.sharpen.unsharpMask', dict(amount=96, radius=3, threshold=5)),
            ('layer.newAdjustmentLayer.brightnessContrast',
             dict(brightness=3, contrast=9, name='Jacket and shirt')),
            ('layer.newAdjustmentLayer.vibrance',
             dict(vibrance=15, saturation=3, name='Skin and steel')))
    process(cli, master, reduced, ('image.imageSize', dict(width=cols*64, height=rows*64,
                                                          resample='bicubicSharper')))
    with Image.open(reduced) as paint:
        for i, key in enumerate(keys):
            x, y = i%cols*64, i//cols*64
            cell = Image.new('P', (64, 64))
            cell.putpalette(PALETTE)
            cell.putdata([ink(paint.getpixel((x+u, y+v))) for v in range(64) for u in range(64)])
            finish(cell, 'Kane')
            yield cell


def armory():
    keys = list(layout())
    holds = [key for key in keys if key[2] not in range(1, 9)]
    frames = dict(zip(holds, grade('armory', ['%d_%d_%d' % key for key in holds], 8)))
    sheet = Image.open(ART / 'armory.png').copy()
    for i, (angle, kit, action) in enumerate(keys):
        x, y = i%8*64, i//8*64
        if action in range(1, 9):
            cell = frames[angle, 2, 0]
        else:
            cell = frames[angle, kit, action]
        if not action or action in range(1, 9) or action >= 32:
            sheet.paste(cell.crop((0, 0, 64, 32)), (x, y))
        else:
            sheet.paste(cell, (x, y))
    sheet.save(DEST / 'armory.png', bits=4, transparency=0)


def crouch():
    holds = Image.open(DEST / 'armory.png').copy()
    cover = Image.open(DEST / 'cover.png').copy()
    keys = list(layout())
    jobs = {}
    for kit in range(4):
        for action in (11, 12):
            i = keys.index((22, kit, action))
            jobs[f'22_{kit}_{action}'] = (holds, i%8, i//8)
        for action in (4, 11, 12):
            if cover_available(kit, action):
                jobs[f'{kit}_{action}'] = (cover, action, kit)
    for (sheet, col, row), cell in zip(jobs.values(), grade('crouch', list(jobs), 6)):
        sheet.paste(cell, (64*col, 64*row))
    holds.save(DEST / 'armory.png', bits=4, transparency=0)
    cover.save(DEST / 'cover.png', bits=4, transparency=0)


def sprint():
    sheet = Image.open(ART / 'sprint.png').copy()
    keys = [f'{angle}_{k}_{p}' for angle in ANGLES for k in range(4) for p in range(4)]
    for i, cell in enumerate(grade('sprint', keys, 16)):
        x, y = i%16*64, i//16*64
        sheet.paste(cell.crop((0, 0, 64, 40)), (x, y))
    sheet.save(DEST / 'sprint.png', bits=4, transparency=0)


def vault():
    sheet = Image.open(ART / 'motion.png').copy()
    keys = [f'{k}_{p}' for k in range(4) for p in range(4)]
    for i, cell in enumerate(grade('vault', keys, 4)):
        x, y = i%4*64, i//4*64
        sheet.paste(cell.crop((0, 0, 64, 32)), (x, y))
    sheet.save(DEST / 'motion.png', bits=4, transparency=0)


def cover():
    sheet = Image.open(ART / 'cover.png').copy()
    for name, columns in [('recovery', (0,1,2,3,5,6,7,8,9,10,13,14)),
                          ('crawl', range(15, len(COVER_NAMES)))]:
        keys = [(k,i) for k in range(4) for i in columns if cover_available(k, i)]
        for (kit, pose), cell in zip(keys, grade(name, ['%d_%d' % key for key in keys], 8)):
            sheet.paste(cell, (pose*64, kit*64))
    sheet.save(DEST / 'cover.png', bits=4, transparency=0)


def incline():
    sheet = Image.open(ART / 'incline.png').copy()
    holds = Image.open(DEST / 'armory.png')
    run = Image.open(DEST / 'sprint.png')
    keys = list(layout())
    for row, angle in enumerate((22,-26,0,157,-158)):
        i = keys.index((angle,2,0))
        x, y = i%8*64, i//8*64
        if angle:
            for col in range(8):
                sheet.paste(holds.crop((x, y, x+64, y+32)), (col*64, row*64))
        y = ANGLES.index(angle)*64
        for col in range(8,16):
            x = col%4*64
            sheet.paste(run.crop((x, y, x+64, y+40)), (col*64, row*64))
    sheet.save(DEST / 'incline.png', bits=4, transparency=0)


if __name__ == '__main__':
    DEST.mkdir(parents=True, exist_ok=True)
    for name in sys.argv[1:] or ('armory', 'sprint', 'vault', 'cover', 'incline', 'crouch'):
        globals()[name]()
