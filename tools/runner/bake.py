"""Reduce the Blender frames to a single indexed sheet using the shop palette."""
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw


HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from runner_poses import ANGLES, CLOSE, KITS, layout, source_id

ROOT = HERE.parents[1]
OUT = ROOT / 'build/runner'


def stabilize(frames, palette):
    """Suppress lighting noise on fixed surfaces before dictionary construction."""
    # Each camera, framing, tile coordinate and silhouette gets separate candidates.
    # Keep the scarf, emissive details, flash, shell and stock colors exact.
    soft = {1, 2, 3, 4, 5, 13}
    mask = bytes(1 if i in soft else i for i in range(256))
    distance = [[sum((palette[3*a+c]-palette[3*b+c])**2 for c in range(3))
                 for b in range(16)] for a in range(16)]
    banks = {}
    changed = opaque = 0
    for (angle, _, index), cell in frames.items():
        close = index in CLOSE
        for y in range(0, 64, 8):
            for x in range(0, 64, 8):
                tile = cell.crop((x, y, x+8, y+8)).tobytes()
                opaque += 64-tile.count(0)
                bank = banks.setdefault((angle, close, x, y, tile.translate(mask)), set())
                if tile in bank:
                    continue
                error, best = min(((sum(distance[a][b] for a, b in zip(tile, other)), other)
                                   for other in bank), default=(65536, None))
                if error <= 30000:
                    changed += sum(a != b for a, b in zip(tile, best))
                    cell.paste(Image.frombytes('P', (8, 8), best), (x, y))
                else:
                    bank.add(tile)
    print(f'Stabilized {changed} of {opaque} opaque texels')


def check_sheet(frames):
    for angle in ANGLES:
        torsos = [frames[angle, kit, 0].tobytes()[:2048] for kit in range(4)]
        if len(set(torsos)) != 4:
            raise ValueError(f'Indistinguishable holds at {angle}')
        legs = frames[angle, 2, 0].tobytes()[2048:]
        for kit in range(4):
            if frames[angle, kit, 0].tobytes()[2048:] != legs:
                raise ValueError(f'Inconsistent carry seam at {angle}')
        for start in ([0] if angle == 0 else [1, 5]):
            steps = [frames[angle, 2, i].tobytes() for i in range(start, start+4)]
            if len({step[2048:] for step in steps}) != 4:
                raise ValueError(f'Missing gait phase at {angle}')
            if any(step[:2048] != torsos[2] for step in steps):
                raise ValueError(f'Inconsistent gait seam at {angle}')
    for kit in (1, 2, 3):
        for index in (17, 32):
            if 6 not in frames[22, kit, index].tobytes():
                raise ValueError(f'Missing flash for kit {kit}')


def contact_sheet(frames):
    """Review recombined poses on an opaque background, with no interpolation."""
    rows = []
    def block(title, labels, items):
        rows.append((title, labels))
        rows.extend(items)

    block('Carry', [f'{a} deg' for a in ANGLES],
          [(name, [frames[a, k, 0] for a in ANGLES]) for k, name in enumerate(KITS)])
    block('Action', ['Sight', 'Fire', 'Reach', 'Lift', 'Seat', 'Fire', 'Reach', 'Lift', 'Seat'],
          [(KITS[k], [frames[22, k, i] for i in (16, 17, 18, 22, 23, 32, 33, 34, 35)])
           for k in (1, 2, 3)])
    block('Full pose', ['Left', 'Right', 'Cover', 'Rise', 'Plant', 'Tuck', 'Raise'],
          [(KITS[k], [frames[22, k, i] for i in range(9, 16 if k else 15)]) for k in range(4)])
    block('Gait', ['Idle', 'Walk L', 'Pass L', 'Walk R', 'Pass R', 'Run L', 'Drive L', 'Run R', 'Drive R'],
          [(f'{a} deg', [frames[a, 2, i] for i in range(9)] if a else
            [None]*5+[frames[a, 2, i] for i in range(4)]) for a in ANGLES])
    out = Image.new('RGB', (10*72, len(rows)*70), '#404955')
    draw = ImageDraw.Draw(out)
    for n, (label, items) in enumerate(rows):
        y = n*70
        if isinstance(items[0], str):
            draw.rectangle((0, y, out.width, y+69), fill='#1c2137')
        draw.text((8, y+28), label)
        for j, item in enumerate(items):
            x = 76+j*72
            if isinstance(item, str):
                draw.text((x, y+28), item)
            elif item is not None:
                out.paste(item.convert('RGB'), (x, y+3), item.point(lambda i: 255 if i else 0, 'L'))
    out.save(OUT/'contact.png')


def bake():
    with Image.open(ROOT/'gfx/lava-castle/actors.png') as actors:
        palette = actors.getpalette()[:48]
    keys = list(layout())
    sheet = Image.new('P', (512, 64*((len(keys)+7)//8)))
    sheet.putpalette(palette)
    lookup = {}

    def indexed(pixel):
        r, g, b, alpha = pixel
        if alpha < 110:
            return 0
        key = r, g, b
        if key not in lookup:
            lookup[key] = min(range(1, 16), key=lambda k:
                              (r-palette[3*k])**2+(g-palette[3*k+1])**2+(b-palette[3*k+2])**2)
        return lookup[key]

    frames = {}
    for angle, kit, index in keys:
        source = source_id(angle, index)
        with Image.open(OUT/f'{angle}_{kit}_{source}.png') as src:
            if src.size != (160, 160) or src.mode != 'RGBA':
                raise ValueError(f'Expected 160×160 RGBA render for {angle} {kit} {index}')
            im = src.convert('RGBA').resize((64, 64), Image.Resampling.BOX)
        cell = Image.new('P', im.size)
        cell.putpalette(palette)
        pixels = im.load()
        cell.putdata([indexed(pixels[x, y]) for y in range(64) for x in range(64)])
        if not cell.getbbox():
            raise ValueError(f'Empty cell {angle} {kit} {index}')
        if index == 15:
            l, t, r, b = cell.getbbox()
            print(kit, 'raise', l, t, r, b)
            if l < 14 or r > 62 or t < 4:
                raise ValueError('Raise exceeds shifted aim window')
        frames[angle, kit, index] = cell
    for (angle, kit, index), cell in frames.items():
        if index == 0 or index >= 32:
            cell.paste(frames[angle, 2, 0].crop((0, 32, 64, 64)), (0, 32))
        if index in range(1, 9):
            cell.paste(frames[angle, 2, 0].crop((0, 0, 64, 32)))
    stabilize(frames, palette)
    check_sheet(frames)
    contact_sheet(frames)
    for n, cell in enumerate(frames.values()):
        sheet.paste(cell, (n%8*64, n//8*64))
    sheet.save(ROOT/'gfx/lava-castle/armory.png', bits=4, transparency=0)
    (ROOT/'gfx/lava-castle/armory.json').write_text(json.dumps(list(frames)).replace('], [', '],\n [')+'\n')


if __name__ == '__main__':
    bake()
