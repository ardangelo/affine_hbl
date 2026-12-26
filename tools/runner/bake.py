"""Convert the cast to two indexed sheets with a common 4bpp palette."""
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw


HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from runner_poses import COVER_NAMES, COVER_STILLS, WALK_ANGLES, cover_available
from runner_poses import ANGLES, CLOSE, GUARDS, KITS, aim_layout, layout, source_id

ROOT = HERE.parents[1]
OUT = ROOT / 'build/runner'


def stabilize(frames, palette):
    """Suppress lighting noise on fixed surfaces before dictionary construction."""
    # Each camera, framing, tile coordinate and silhouette gets separate candidates.
    # Keep skin, hair, weapon highlights and muzzle flash exact.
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


def contact_sheet(frames, actors):
    """Review recombined poses on an opaque background, with no interpolation."""
    rows = []
    def block(title, labels, items):
        rows.append((title, labels))
        rows.extend(items)

    block('Guards', ['Front', '45 deg', 'Side', '135 deg', 'Back', 'Reload', '45 deg', 'Side'],
          [(name, [actors.crop((x, y, x+32, y+32)).resize((64, 64), Image.Resampling.NEAREST)
                   for x in range(0, 256, 32)])
           for (name, _, _), y in zip(GUARDS, (0, 32))])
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


ART = ROOT / 'gfx/lava-castle'
# Shadow, cool suit ramp, flash, hair and flesh, brass, salmon shirt, blue and cyan steel.
PALETTE = list(bytes.fromhex(
    '000000 100e22 272640 424967 637ea4 abc8de fff1de 4a2532 '
    '99503d e78151 ffcea0 ffbd38 e55466 4db7cf 43f9fa e6fbff'))


def finish(cell, name):
    # One pixel of reflected shop light on the upper left, dark key on
    # the opposite edge. Paint inside the approved alpha mask only.
    px = cell.load()
    small = cell.width == 32
    for y in range(cell.height):
        for x in range(cell.width):
            c = px[x, y]
            if not c:
                continue
            left = x and not px[x-1, y]
            top = y and not px[x, y-1]
            right = x+1 < cell.width and not px[x+1, y]
            if c in (1, 2, 3, 4, 5):
                if left or top:
                    px[x, y] = 13 if c >= 3 else 4
                elif right:
                    px[x, y] = min(c, 2)
                elif name.startswith('Electro') and 8 <= y < 16 and c == 4:
                    px[x, y] = 5
            if c in (7, 8, 9) and (left or top):
                px[x, y] = 10 if c >= 8 else 9
    if small and name.startswith(('Electro', 'Roof')) and name.endswith('_0'):
        # Brow, nose and chin in the four-pixel front view.
        bald = name.startswith('Roof')
        rows = ((10, 10, 10, 9) if bald else (3, 1, 1, 1),
                (9, 10, 10, 8), (7, 9, 7, 8), (8, 10, 9, 7))
        for y, row in enumerate(rows, 2):
            for x, c in enumerate(row, 14 if '_18_' in name else 15):
                if px[x, y]:
                    px[x, y] = c


def actors_sheet(reduce):
    actors = Image.new('P', (256, 160))
    actors.putpalette(PALETTE)
    for row, (model, _, _) in enumerate(GUARDS):
        for col in range(8):
            action, view = (16, col) if col < 5 else (18, col-5)
            # Broaden the guards at distance. Leave room for the full
            # weapon in profile and preserve a common vertical scale.
            width = 34 if view in (1, 2) else 38
            cell = reduce(f'{model}_{action}_{view}', 32, width)
            # Align the planted sole to the y=30 pivot. Even one pixel
            # below the floor can trigger a masked upload at the rail.
            _, top, _, bottom = cell.getbbox()
            if bottom-top > 30:
                raise ValueError(f'{model} exceeds guard height')
            actors.paste(cell.crop((0, bottom-30, 32, bottom+2)), (32*col, 32*row))
    for i, pose in enumerate((0, 1, 2, 3, 4, 5, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18)):
        actors.paste(reduce(f'22_2_{pose}', 32), (32*(i%8), 64+32*(i//8)))
    return actors


def bake_cover(reduce):
    atlas = Image.new('P', (64*len(COVER_NAMES), 64*len(KITS)))
    atlas.putpalette(PALETTE)
    for kit in range(len(KITS)):
        for i in range(len(COVER_NAMES)):
            if not cover_available(kit, i):
                continue
            cell = reduce(f'cover/{kit}_{i}', 64)
            l, t, r, b = cell.getbbox()
            if l == 0 or r == 64 or b == 64 or t == 0:
                raise ValueError(f'Clipped cover pose {kit}/{i}')
            atlas.paste(cell, (64*i, 64*kit))
    atlas.save(ART/'cover.png', bits=4, transparency=0)

    def review(name, columns, rows):
        sheet = Image.new('RGB', (80+len(columns)*132, 28+len(rows)*130), '#404955')
        draw = ImageDraw.Draw(sheet)
        for col, label in enumerate(columns):
            draw.text((94+132*col, 10), label)
        for row, (label, kit, indices, mirror) in enumerate(rows):
            y = 28+row*130
            draw.text((6, y+60), label)
            for col, i in enumerate(indices):
                cell = atlas.crop((64*i, 64*kit, 64*i+64, 64*kit+64))
                if mirror:
                    cell = cell.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
                cell = cell.resize((128, 128), Image.Resampling.NEAREST)
                sheet.paste(cell.convert('RGB'), (80+132*col, y), cell.point(lambda n: 255 if n else 0, 'L'))
        sheet.save(OUT/f'{name}.png')

    for label, indices in [('cover', (11, 12, 13, 14, 4, 0, 1, 2, 3)),
                           ('ground', (10, 5, 8, 9, 6, 7))]:
        review(label, [COVER_NAMES[i] for i in indices],
               [(f"{name} {'L' if left else 'R'}", kit, indices, left)
                for kit, name in enumerate(KITS) for left in (False, True)])
    for kit, name in enumerate(KITS):
        start = len(COVER_STILLS)
        review('crawl-'+name, ['Left', 'Drive', 'Right', 'Recover'],
               [(f'{angle} deg', kit, range(start+4*i, start+4*i+4), False)
                for i, angle in enumerate(WALK_ANGLES)])


def bake_aim(reduce):
    layout = list(aim_layout())
    anchors = json.loads((OUT/'aim/muzzle.json').read_text())
    if len(anchors) != len(layout):
        raise ValueError('Incomplete directional poses')
    atlas = Image.new('P', (1024, 64*((len(layout)+15)//16)))
    atlas.putpalette(PALETTE)
    manifest = []
    for i, (key, (u, v)) in enumerate(zip(layout, anchors)):
        cell = reduce(f'aim/{i}', 64)
        # Quantization sometimes drops a narrow muzzle tip. Bind to the
        # nearest surviving barrel texel within two pixels of the socket.
        distance, x, y = min(((x-u)**2+(y-v)**2, x, y)
                             for y in range(v-2, v+3) for x in range(u-2, u+3)
                             if 0 <= x < 64 and 0 <= y < 64 and cell.getpixel((x, y)))
        if distance > 4:
            raise ValueError(f'Disconnected muzzle {key}')
        # Small flashes can quantize to the cool white steel highlight.
        # Give the white core its warm palette entry without adding ink.
        if key[2] and 6 not in cell.tobytes():
            for sy in range(max(0, y-2), min(y+3, 64)):
                for sx in range(max(0, x-2), min(x+3, 64)):
                    if cell.getpixel((sx, sy)) == 15:
                        cell.putpixel((sx, sy), 6)
        atlas.paste(cell, (i%16*64, i//16*64))
        manifest.append((*key, x, y))
    atlas.save(ART/'aim.png', bits=4, transparency=0)
    (ART/'aim.json').write_text(json.dumps(manifest).replace('], [', '],\n [')+'\n')


def bake():
    palette = PALETTE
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
            # Lift dark fabrics above the shop walls before palette fitting.
            if r > g+14 and g > b and r > 66 and r < 215:
                return 10 if r >= 149 else 9 if r >= 105 else 8
            if g > r+30 and b > r+30:
                return 14 if g >= 145 else 13
            gain = 1 + max(0, 150-max(key)) / 103
            r, g, b = r*gain, g*gain, b*gain
            lookup[key] = min(range(1, 16), key=lambda k:
                              (r-palette[3*k])**2+(g-palette[3*k+1])**2+(b-palette[3*k+2])**2)
        return lookup[key]

    def reduce(name, size, guard_width=None):
        with Image.open(OUT/f'{name}.png') as src:
            if src.size != (160, 160) or src.mode != 'RGBA':
                raise ValueError(f'Expected 160×160 RGBA render for {name}')
            framing = (guard_width, 34) if guard_width else (size, size)
            im = src.resize(framing, Image.Resampling.BOX)
            if guard_width:
                margin = (guard_width-size)//2
                bounds = im.getchannel('A').point(lambda a: 255 if a >= 110 else 0).getbbox()
                if not bounds or bounds[0] < margin or bounds[2] > margin+size or bounds[1] < 2:
                    raise ValueError(f'Guard exceeds cell {name}')
                im = im.crop((margin, 2, margin+size, 34))
        cell = Image.new('P', im.size)
        cell.putpalette(palette)
        pixels = im.load()
        cell.putdata([indexed(pixels[x, y]) for y in range(size) for x in range(size)])
        if not cell.getbbox():
            raise ValueError(f'Empty cell {name}')
        finish(cell, name)
        return cell

    if '--aim' in sys.argv:
        bake_aim(reduce)
        return
    if '--cover' in sys.argv:
        bake_cover(reduce)
        return
    actors = actors_sheet(reduce)
    frames = {}
    for angle, kit, index in keys:
        source = source_id(angle, index)
        cell = reduce(f'{angle}_{kit}_{source}', 64)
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
    contact_sheet(frames, actors)
    for n, cell in enumerate(frames.values()):
        sheet.paste(cell, (n%8*64, n//8*64))
    actors.save(ART/'actors.png', bits=4, transparency=0)
    sheet.save(ART/'armory.png', bits=4, transparency=0)
    (ART/'armory.json').write_text(json.dumps(list(frames)).replace('], [', '],\n [')+'\n')


if __name__ == '__main__':
    bake()
