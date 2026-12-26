"""Build the shop's 4bpp tile dictionary from the indexed Runner atlas."""
import json
from collections import Counter
from struct import unpack
from PIL import Image

if __package__:
    from .runner_poses import layout as pose_layout
else:
    from runner_poses import layout as pose_layout


NAMES = 'idle stepL passL stepR passR runL runR left right cover rise plant tuck raise sight recoil magazine'.split()


def compile_sheet(patches, sheet_path, actors):
    if [p['id'] for p in patches[16:]] != NAMES or any(
            (p['tile_index'], p['width'], p['height'], p['pivot_x'], p['pivot_y']) !=
            (256 + i*16, 32, 32, 16, 32) for i, p in enumerate(patches[16:])):
        raise ValueError('Runner requires the original shop patches and pivots')
    layout = json.loads(sheet_path.with_suffix(".json").read_text())
    views = (22, -26, 62, 0, 112, 157, -158, -113, -68)
    required = set(pose_layout())
    if (not isinstance(layout, list) or len(layout) != len(required) or
            not all(isinstance(r, list) and len(r) == 3 and all(type(v) is int for v in r)
                    for r in layout) or set(map(tuple, layout)) != required):
        raise ValueError("missing, duplicate or unexpected armory pose")
    cells = {}
    with Image.open(sheet_path) as sheet, Image.open(actors) as reference:
        if (sheet.size != (512, 64*((len(layout)+7)//8)) or sheet.mode != "P" or
                sheet.getextrema()[1] > 15 or sheet.info.get("transparency") != 0 or
                reference.mode != "P" or sheet.getpalette()[:48] != reference.getpalette()[:48]):
            raise ValueError("expected indexed armory sheet, actor palette and transparent zero")
        for i, key in enumerate(layout):
            x, y = 64*(i%8), 64*(i//8)
            cell = sheet.crop((x, y, x+64, y+64))
            if not cell.getbbox():
                raise ValueError(f"empty armory pose {key}")
            cells[tuple(key)] = cell
    for angle in views:
        holds = [cells[angle,w,0].tobytes() for w in range(4)]
        if len({h[:2048] for h in holds}) != 4 or len({h[2048:] for h in holds}) != 1:
            raise ValueError(f"invalid weapon holds or carry seam at {angle}")
        for t in range(4 if angle==0 else 9):
            if cells[angle,2,t].tobytes()[:2048] != holds[2][:2048]:
                raise ValueError(f"moving upper body crosses the shared seam at {angle}")
    for w in (1, 2, 3):
        for t in (17, 32):
            if 6 not in cells[22,w,t].tobytes():
                raise ValueError(f'missing muzzle flash for kit {w}')
        raised = cells[22,w,15]
        left,top,right,_=raised.getbbox()
        if left<14 or right>62 or top<4:
            raise ValueError("raised weapon outside aim window")
        for shift in (0,4,8):
            cells[22,w,19+shift//4]=raised.crop((6,-shift,70,64-shift))

    # Each part has four sparse tile rows. Independent upper and lower IDs
    # also let full poses share identical lower halves and shifted crops.
    parts, tiles, ids = {}, {bytes(32): 0}, []

    def half(cell, bottom=False, *, unique=False):
        top=32 if bottom else 0
        key=cell.crop((0,top,64,top+32)).tobytes()
        if not unique and key in parts:
            return parts[key]
        index=len(ids)//32
        parts[key]=index
        for y in range(top,top+32,8):
            for x in range(0,64,8):
                raw=cell.crop((x,y,x+8,y+8)).tobytes()
                tile=bytes(a | b<<4 for a,b in zip(raw[::2],raw[1::2]))
                ids.append(tiles.setdefault(tile,len(tiles)))
        return index

    for angle in views:
        for w in range(4):
            half(cells[angle,w,0], unique=True)
    # Columns are rest, walk and sprint. View 3 is sprint only.
    legs = []
    for angle in views:
        order = (range(9) if angle==22 else (0,1,6,3,8,5,6,7,8))
        if angle==0:
            order=(0,0,1,2,3,0,1,2,3)
        row=[half(cells[angle,2,i],True) for i in order]
        if len(set(row[1:5]))!=4 or len(set(row[5:]))!=4:
            raise ValueError(f"missing gait phase at {angle}")
        legs.extend(row)

    # The original patch numbers 7..18 select the first twelve actions.
    # Next come two additional close reload beats and four standing beats.
    actions = []
    for w in range(4):
        for t in (9,10,11,12,13,14,19,16,17,18,20,21,22,23,32,33,34,35):
            if not w and t>=15:
                actions.append(legs[0]<<8)
                continue
            cell=cells[22,w,t]
            upper=half(cell)
            lower=legs[0] if t>=32 else half(cell,True)
            actions.append(upper | lower<<8)
    if len(ids)//32>256:
        raise ValueError("armory part ID overflow")
    return list(tiles), ids, legs, actions


def compile_art(patches, sheet_path, actors):
    tiles, ids, legs, actions = compile_sheet(patches, sheet_path, actors)
    data = pack(tiles, ids)
    data.update(legs=legs, actions=actions)
    return data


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
    for pos in range(0, len(ids), 32):
        starts.append(len(entries))
        for row in range(pos, pos+32, 8):
            cells = ids[row:row+8]
            masks.append(sum(1 << i for i, k in enumerate(cells) if k))
            entries.extend(offsets[k] for k in cells if k)
    if max(len(stream), len(entries)) > 65535:
        raise ValueError('Runner dictionary exceeds 16-bit offsets')
    return dict(groups=table, prefixes=prefixes, stream=stream,
                starts=starts, masks=masks, entries=entries)


def sizes(data):
    return (2*len(data['groups']) + len(data['prefixes']) + len(data['stream']),
            2*(len(data['starts'])+len(data['entries'])) + len(data['masks'])
            +len(data['legs'])+2*len(data['actions']))


def emit(data, out):
    with out.open('w') as header:
        print('#pragma once\n#include <cstdint>\nnamespace runner64 {', file=header)
        for name, values in data.items():
            bits = 16 if name in ('groups','entries','starts','actions') else 8
            print(f'inline constexpr uint{bits}_t {name}[] = {{', file=header)
            for i in range(0, len(values), 24):
                print('    ' + ','.join(map(str, values[i:i+24])) + ',', file=header)
            print('};', file=header)
        print('}', file=header)
    dictionary, maps = sizes(data)
    print(f'Runner64 parts={len(data["starts"])} dictionary={dictionary} maps={maps} bytes')
