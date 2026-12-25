"""Build the shop's 4bpp tile dictionary from the indexed Runner atlas."""
from collections import Counter
from struct import unpack
from PIL import Image


NAMES = 'idle stepL passL stepR passR runL runR left right cover rise plant tuck raise sight recoil magazine'.split()


def compile_sheet(patches, sheet_path, actors):
    if [p['id'] for p in patches[16:]] != NAMES or any(
            (p['tile_index'], p['width'], p['height'], p['pivot_x'], p['pivot_y']) !=
            (256 + i*16, 32, 32, 16, 32) for i, p in enumerate(patches[16:])):
        raise ValueError('Runner requires the original shop patches and pivots')
    sheet = Image.open(sheet_path)
    if (sheet.size != (512, 192) or sheet.mode != 'P' or sheet.getextrema()[1] > 15 or
            sheet.info.get('transparency') != 0 or
            sheet.getpalette()[:48] != Image.open(actors).getpalette()[:48]):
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
    # Rows are left rear, straight back and right profile. Keep the
    # original 19 indices stable, including the two shifted aim poses.
    turn = Image.open(sheet_path.with_name("turn64.png"))
    if (turn.size != (256,192) or turn.mode != 'P' or turn.getextrema()[1] > 15 or
            turn.info.get('transparency') != 0 or turn.getpalette()[:48] != sheet.getpalette()[:48]):
        raise ValueError('Runner requires a 256x192 indexed turn atlas with transparent zero')
    for y in (0,128):
        for x in range(0,256,64):
            pose = turn.crop((x,y,x+64,y+64))
            if not pose.getbbox():
                raise ValueError('empty turn pose')
            poses.append(pose)
    for x in (128,192):
        pose = turn.crop((x,64,x+64,128))
        if not pose.getbbox():
            raise ValueError('empty rear sprint pose')
        poses.append(pose)
    motion = Image.open(sheet_path.with_name("motion64.png"))
    if (motion.size != (256,320) or motion.mode != 'P' or motion.getextrema()[1] > 15 or
            motion.info.get('transparency') != 0 or motion.getpalette()[:48] != sheet.getpalette()[:48]):
        raise ValueError('Runner requires a 256x320 indexed motion atlas with transparent zero')
    for y in range(0,320,64):
        for x in range(0,256,64):
            pose = motion.crop((x,y,x+64,y+64))
            if not pose.getbbox():
                raise ValueError('empty motion pose')
            poses.append(pose)
    # Idle follows view IDs 1, 2, 4..8. View 0 already has the original
    # standing pose and view 3 is the straight-back sprint only.
    idle = Image.open(sheet_path.with_name("idle64.png"))
    if (idle.size != (64,448) or idle.mode != 'P' or idle.getextrema()[1] > 15 or
            idle.info.get('transparency') != 0 or idle.getpalette()[:48] != sheet.getpalette()[:48]):
        raise ValueError('Runner requires a 64x448 indexed idle atlas with transparent zero')
    for y in range(0,448,64):
        pose = idle.crop((0,y,64,y+64))
        if not pose.getbbox():
            raise ValueError('empty idle pose')
        poses.append(pose)
    tiles, ids = {}, []
    for pose in poses:
        for y in range(0, 64, 8):
            for x in range(0, 64, 8):
                raw = pose.crop((x, y, x+8, y+8)).tobytes()
                tile = bytes(a | b << 4 for a, b in zip(raw[::2], raw[1::2]))
                ids.append(tiles.setdefault(tile, len(tiles)))
    return list(tiles), ids


def pack(tiles, ids):
    # A halfword is four palette indices. Give common groups one byte,
    # common prefixes two and literal groups three. Zero groups cost one bit.
    words = [unpack('<16H', tile) for tile in tiles]
    counts = Counter(w for tile in words for w in tile if w)
    table = [w for w, _ in counts.most_common(192)]
    high = Counter()
    for w, n in counts.items():
        if w not in table:
            high[w >> 8] += n
    prefixes = [v for v, _ in high.most_common(63)]
    codes = {v: [i] for i, v in enumerate(table)}
    for v in counts:
        if v not in codes:
            hi = v >> 8
            prefix = [192+prefixes.index(hi)] if hi in prefixes else [255, hi]
            codes[v] = prefix + [v & 255]
    offsets, stream = [], []
    if any(words[0]):
        raise ValueError('Runner tile zero must be blank')
    for tile in words:
        offsets.append(len(stream))
        mask = sum(1 << i for i, w in enumerate(tile) if w)
        stream.extend((mask & 255, mask >> 8))
        for w in tile:
            if w:
                stream.extend(codes[w])
    starts, masks, entries = [], [], []
    for pos in range(0, len(ids), 64):
        starts.append(len(entries))
        for row in range(pos, pos+64, 8):
            cells = ids[row:row+8]
            masks.append(sum(1 << i for i, k in enumerate(cells) if k))
            entries.extend(offsets[k] for k in cells if k)
    if max(len(stream), len(entries)) > 65535:
        raise ValueError('Runner dictionary exceeds 16-bit offsets')
    return dict(groups=table, prefixes=prefixes, stream=stream,
                starts=starts, masks=masks, entries=entries)


def sizes(data):
    return (2*len(data['groups']) + len(data['prefixes']) + len(data['stream']),
            2*(len(data['starts'])+len(data['entries'])) + len(data['masks']))


def emit(world, sheet_path, actors, out):
    tiles, ids = compile_sheet(world['sprite_patches'], sheet_path, actors)
    data = pack(tiles, ids)
    with out.open('w') as header:
        print('#pragma once\n#include <cstdint>\nnamespace runner64 {', file=header)
        for name, values in data.items():
            bits = 16 if name in ('groups','entries','starts') else 8
            print(f'inline constexpr uint{bits}_t {name}[] = {{', file=header)
            for i in range(0, len(values), 24):
                print('    ' + ','.join(map(str, values[i:i+24])) + ',', file=header)
            print('};', file=header)
        print('}', file=header)
    dictionary, maps = sizes(data)
    print(f'Runner64 unique tiles={len(tiles)} dictionary={dictionary} maps={maps} bytes')
