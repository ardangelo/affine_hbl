"""Build the shop's 4bpp tile dictionary from the indexed Runner atlas."""
import json
from math import atan2, degrees, radians, sin
from collections import Counter
from struct import unpack
from PIL import Image

if __package__:
    from .runner_poses import (ANGLES, layout as pose_layout, CLOSE, COVER_NAMES, COVER_FLASH,
                               aim_layout, cover_available, cover_layout)
else:
    from runner_poses import (ANGLES, layout as pose_layout, CLOSE, COVER_NAMES, COVER_FLASH,
                               aim_layout, cover_available, cover_layout)


NAMES = 'idle stepL passL stepR passR runL runR left right cover rise plant tuck raise sight recoil magazine'.split()


VIEWS = (22, -26, 62, 0, 112, 157, -158, -113, -68)


def leg_keys(angle):
    if not angle:
        return (0, 0, 1, 2, 3)
    return range(5) if angle == 22 else (0, 1, 6, 3, 8)


# Four quarter views for walking, plus the straight sprint.
GRADES = (22, -26, 157, -158, 0)


def incline_cells(folder, palette):
    with Image.open(folder/'incline.png') as art:
        if (art.size != (16*64, len(GRADES)*64) or art.mode != 'P' or
                art.getextrema()[1] > 15 or art.info.get('transparency') != 0 or
                art.getpalette()[:48] != palette[:48]):
            raise ValueError('expected indexed incline sheet with the armory palette')
        slopes = {}
        for row, angle in enumerate((22, -26, 0, 157, -158)):
            for col in range(16):
                x, y = 64*col, 64*row
                cell = art.crop((x,y,x+64,y+64))
                bounds = cell.getbbox()
                if not angle and col<8:
                    if bounds:
                        raise ValueError('unexpected straight walking view')
                    continue
                if not bounds or min(bounds[:2]) == 0 or max(bounds[2:]) == 64:
                    raise ValueError(f'clipped incline pose {angle}/{col}')
                slopes[angle,col] = cell
            for group in range(0 if angle else 8,16,4):
                if len({slopes[angle,group+j].tobytes()[40*64:] for j in range(4)})!=4:
                    raise ValueError(f'incomplete incline cycle {angle}/{group}')
    return slopes


def sprint_legs(cell, free, carried):
    """Keep the equipped wrist and barrel where they cross the leg seam."""
    if cell.crop((0,0,64,40)).tobytes() != free.crop((0,0,64,40)).tobytes():
        raise ValueError('incline sprint upper body changed')
    result = cell.copy()
    result.paste(carried.crop((0,0,64,40)))
    # Follow connected differences from the cuff. Ignore isolated changes
    # in how Cycles lights the denim between two equipment renders.
    diff = {(x,y) for y in range(40,64) for x in range(64)
            if carried.getpixel((x,y)) != free.getpixel((x,y))}
    pending = [xy for xy in diff if xy[1]==40]
    while pending:
        x,y = pending.pop()
        if (x,y) not in diff:
            continue
        diff.remove((x,y))
        color = carried.getpixel((x,y))
        if color:
            result.putpixel((x,y),color)
        pending.extend((x+i,y+j) for i in (-1,0,1) for j in (-1,0,1) if (x+i,y+j) in diff)
    return result


def compile_sheet(patches, sheet_path, actors, cover=None, aimed=None, sockets=None, eyes=None, sprint=None, *, aim_kit=None, incline=None):
    if [p['id'] for p in patches[16:]] != NAMES or any(
            (p['tile_index'], p['width'], p['height'], p['pivot_x'], p['pivot_y']) !=
            (256 + i*16, 32, 32, 16, 32) for i, p in enumerate(patches[16:])):
        raise ValueError('Runner requires the original shop patches and pivots')
    layout = json.loads(sheet_path.with_suffix(".json").read_text())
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
    for angle in VIEWS:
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

    for angle in VIEWS:
        for w in range(4):
            half(cells[angle,w,0], unique=True)
    # Columns are rest and four steps. View 3 is only selected at a sprint.
    legs = []
    for angle in VIEWS:
        row=[half(cells[angle,2,i],True) for i in leg_keys(angle)]
        if len(set(row[1:]))!=4:
            raise ValueError(f"missing gait phase at {angle}")
        legs.extend(row)

    # A grade changes the planted leg, never the equipment or the upper
    # body. The first eight rows below the waist still belong to the carry.
    if incline is not None:
        slopes = incline_cells(sheet_path.parent, cells[22,1,0].getpalette())
        for angle in GRADES[:4]:
            for col in range(8):
                cell = slopes[angle,col]
                original = cells[angle,2,leg_keys(angle)[1+col%4]]
                if cell.tobytes()[:40*64] != original.tobytes()[:40*64]:
                    raise ValueError(f'incline walk upper body changed {angle}/{col}')
                incline.append(half(cell, True))
        # Sprint banks follow the camera order. Reserve four weapon
        # cycles per view in footprint order, including straight ahead.
        incline.extend([0]*(len(GRADES)*4*8))

    # Only the vault uses the motion sheet. Unaimed lateral travel turns
    # through the same directional gait as forward travel.
    actions = []
    with Image.open(sheet_path.with_name("motion.png")) as art:
        if (art.size != (12*64,4*64) or art.mode != "P" or art.getextrema()[1]>15 or
                art.info.get("transparency") != 0 or art.getpalette()[:48] != cells[22,1,0].getpalette()[:48]):
            raise ValueError("expected indexed motion sheet with the armory palette")
        motion = art.copy()
    for w in range(4):
        for i in range(4):
            cell = motion.crop((64*i,64*w,64*i+64,64*w+64))
            bounds = cell.getbbox()
            if not bounds or min(bounds[:2]) == 0 or max(bounds[2:]) == 64:
                raise ValueError(f"clipped motion pose {w}/{i}")
            upper, lower = half(cell), half(cell,True)
            if w and lower != actions[i]>>8:
                raise ValueError(f"motion leg seam {w}/{i}")
            actions.append(upper | lower<<8)
            if i%4==3 and len({a>>8 for a in actions[-4:]}) != 4:
                raise ValueError(f"missing motion phase {w}/{i}")
        for t in (11,12,19,16,17,18,20,21,22,23,32,33,34,35):
            if not w and t>=15:
                actions.append(legs[0]<<8)
                continue
            cell=cells[22,w,t]
            upper=half(cell)
            lower=legs[0] if t>=32 else half(cell,True)
            actions.append(upper | lower<<8)
    if len(ids)//32>256:
        raise ValueError("armory part ID overflow")
    if cover is not None:
        # Each weapon starts a fresh bank of 8-bit half IDs. All banks
        # share one dictionary, so identical tiles still cost one stream.
        with Image.open(sheet_path.with_name("cover.png")) as art:
            if (art.size != (len(COVER_NAMES)*64, 4*64) or art.mode != 'P' or art.getextrema()[1] > 15 or
                    art.info.get('transparency') != 0 or art.getpalette()[:48] != cells[22,1,0].getpalette()[:48]):
                raise ValueError("expected indexed cover sheet with the armory palette")
            for kit in range(4):
                parts.clear()
                first = len(ids)//32
                cover.append(first)

                def append_pose(cell, mirror):
                    # Mirror before packing so masking and edge repair see
                    # the very same pose as the hardware sampler.
                    if mirror:
                        cell = cell.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
                    cover.append((half(cell)-first) | (half(cell, True)-first)<<8)

                for i, mirror in cover_layout():
                    cell = art.crop((64*i, 64*kit, 64*i+64, 64*kit+64))
                    if not cover_available(kit, i):
                        if cell.getbbox():
                            raise ValueError("unexpected unarmed shooting pose")
                        cover.append(0)
                        continue
                    bounds = cell.getbbox()
                    if not bounds or min(bounds[:2]) == 0 or max(bounds[2:]) == 64:
                        raise ValueError(f"clipped cover pose {kit}/{i}")
                    if i in COVER_FLASH and 6 not in cell.tobytes():
                        raise ValueError(f"missing cover flash {kit}/{i}")
                    append_pose(cell, mirror)

                # Shoulder camera and standing reloads retain the full
                # equipment sequence when the runner faces left.
                for index in CLOSE + (33, 34, 35):
                    if kit:
                        append_pose(cells[22,kit,index], True)
                    else:
                        cover.append(0)
                if len(ids)//32-first > 256:
                    raise ValueError("cover part ID overflow")
    if aimed is not None:
        manifest = json.loads(sheet_path.with_name('aim.json').read_text())
        expected = list(aim_layout())
        if not isinstance(manifest, list) or len(manifest) != len(expected):
            raise ValueError('missing directional poses')
        with Image.open(sheet_path.with_name('aim.png')) as art:
            if (art.size != (1024, 64*((len(expected)+15)//16)) or art.mode != 'P' or
                    art.getextrema()[1] > 15 or art.info.get('transparency') != 0 or
                    art.getpalette()[:48] != cells[22,1,0].getpalette()[:48]):
                raise ValueError('expected indexed aim sheet with the armory palette')
            weapon = None
            for i, (row, key) in enumerate(zip(manifest, expected)):
                if (not isinstance(row, list) or len(row) != 8 or tuple(row[:4]) != key or
                        any(type(n) is not int for n in row[:1]+row[2:])):
                    raise ValueError(f'unexpected aim pose {key}')
                u, v, ex, ey = row[4:]
                x, y = i%16*64, i//16*64
                cell = art.crop((x, y, x+64, y+64))
                if not (0 <= u < 64 and 0 <= v < 64 and 7 <= cell.getpixel((u, v)) <= 10):
                    raise ValueError(f'disconnected grip {key}')
                l, t, r, b = cell.getbbox()
                if l == 0 or t == 0 or r == 64 or (b == 64 and key[1] != 'shoulder'):
                    raise ValueError(f'clipped aim pose {key}')
                if not (0 <= ex < 64 and 0 <= ey < 64 and cell.getpixel((ex, ey)) and (ex, ey) != (u, v)):
                    raise ValueError(f'invalid sighting eye {key}')
                if key[1] == 'shoulder' and (ex, ey) != (32, 26):
                    raise ValueError(f'unstable shoulder eye {key}')
                measured = degrees(atan2(ey-v, u-ex))
                if abs(measured-key[3]) > 6:
                    raise ValueError(f'misaligned sight {key}')
                # The sight renderer supplies the equipped weapon separately.
                # Keep the chosen body's eye and grip with its silhouette.
                if aim_kit and key[0] != aim_kit:
                    continue
                sockets.append(u | v<<8)
                eyes.append(ex | ey<<8)
                if key[0] != weapon:
                    weapon = key[0]
                    parts.clear()
                    first = len(ids)//32
                    aimed.append(first)
                aimed.append((half(cell)-first) | (half(cell, True)-first)<<8)
                if len(ids)//32-first > 256:
                    raise ValueError('aim part ID overflow')
    if sprint is not None:
        # Wrists and barrels cross the waist. Intern both halves independently
        # and allow sparse tile patches across all poses in the same dictionary.
        with Image.open(sheet_path.with_name('sprint.png')) as art:
            if (art.size != (16*64, len(ANGLES)*64) or art.mode != 'P' or
                    art.getextrema()[1] > 15 or art.info.get('transparency') != 0 or
                    art.getpalette()[:48] != cells[22,1,0].getpalette()[:48]):
                raise ValueError('expected indexed sprint sheet with the armory palette')
            for view, angle in enumerate(VIEWS):
                y = 64*ANGLES.index(angle)
                parts.clear()
                first = len(ids)//32
                sprint.append(first)
                for kit in range(4):
                    phases = []
                    for phase in range(4):
                        x = 64*(4*kit+phase)
                        cell = art.crop((x, y, x+64, y+64))
                        bounds = cell.getbbox()
                        if not bounds or min(bounds[:2]) == 0 or max(bounds[2:]) == 64:
                            raise ValueError(f'clipped sprint pose {angle}/{kit}/{phase}')
                        upper, lower = half(cell)-first, half(cell, True)-first
                        phases.append(upper | lower<<8)
                    if len({p & 255 for p in phases}) < 3 or len({p >> 8 for p in phases}) != 4:
                        raise ValueError(f'incomplete sprint at {angle}/{kit}')
                    sprint.extend(phases)
                if incline is not None and angle in GRADES:
                    for kit in range(4):
                        for col in range(8,16):
                            x = 64*(4*kit+col%4)
                            carried = art.crop((x,y,x+64,y+64))
                            x = 64*(col%4)
                            free = art.crop((x,y,x+64,y+64))
                            cell = sprint_legs(slopes[angle,col], free, carried)
                            slot = 32 + 32*GRADES.index(angle) + 8*kit + col%8
                            incline[slot] = half(cell, True)-first
                    if len(ids)//32-first>256:
                        raise ValueError('sprint part ID overflow')
    return list(tiles), ids, legs, actions


def footprints(art, *, grades=False):
    """Fit a contact to the support band of each logical pose, before tile reduction.

    Offsets and radii are signed/unsigned source texels at the foot pivot.
    Use the shared walk legs and unarmed sprint and motion cells.
    """
    result = []

    def fit(cell, *, stride=None, prone=False, mirror=False):
        if not cell.getbbox():
            raise ValueError("empty support pose")
        bottom = cell.getbbox()[3]
        def band(rows):
            return cell.crop((0, bottom-rows, 64, bottom)).getbbox()[::2]
        left, right = band(5)
        # Keep a broad base under the pelvis even on a one-boot plant.
        # Trailing limbs contribute to length, not the full contact offset.
        a, b = band(20 if stride or prone else 10)
        center = (left+right-64)//2
        x = (2*center+a+b-64)//4
        y = min(5, max(1, 63-bottom))
        rx = min(17, max(8, (right-left+3)//2, (b-a+4)//2))
        ry = 3
        if stride:
            # Bound the measured spread by projected stride. Arms and
            # bent knees can otherwise double the width on a rear view.
            angle, phase = stride
            side = abs(sin(radians(angle)))
            reach = round(6 + (12 if phase % 2 == 0 else 7)*side)
            rx = min(17, reach+1, max(reach-1, (b-a+1)//2))
            ry = round(7-4*side)
            x = (center+a+b-64)//3
        if prone:
            rx = min(17, max(10, (b-a+2)//2))
            ry = max(3, 9-rx//3)
        if not (-24 <= x <= 24 and 0 < rx <= 17 and 0 < ry <= 8):
            raise ValueError("support outside pose bounds")
        result.extend(((-x if mirror else x) & 255, y, rx, ry))

    def cell(sheet, x, y):
        return sheet.crop((64*x, 64*y, 64*(x+1), 64*(y+1)))

    layout = json.loads((art/'armory.json').read_text())
    with Image.open(art/'armory.png') as sheet:
        def pose(angle, kit, key):
            i = layout.index([angle,kit,key])
            return cell(sheet, i%8, i//8)
        for angle in VIEWS:
            for key in leg_keys(angle):
                fit(pose(angle,2,key))
        for key in (11,12):
            fit(pose(22,0,key))
    with Image.open(art/'sprint.png') as sheet:
        for angle in VIEWS:
            for phase in range(4):
                fit(cell(sheet, phase, ANGLES.index(angle)), stride=(angle, phase))
    with Image.open(art/'motion.png') as sheet:
        for key in range(4):
            fit(cell(sheet,key,0))
    with Image.open(art/'cover.png') as sheet:
        for key, mirror in cover_layout():
            fit(cell(sheet, key, 1), mirror=mirror, prone=5 <= key <= 9 or key >= 15)
    if len(result) != 4*(45+2+36+4+62):
        raise ValueError("incomplete contact table")
    if grades:
        with Image.open(art/'armory.png') as sheet:
            slopes = incline_cells(art, sheet.getpalette())
        for start, angles in ((0, GRADES[:4]), (8, GRADES)):
            for angle in angles:
                for phase in range(8):
                    fit(slopes[angle,start+phase], stride=(angle,phase%4) if start else None)
    return result


def compile_art(patches, sheet_path, actors):
    cover, aimed, sockets, eyes, sprint = [], [], [], [], []
    incline = []
    tiles, ids, legs, actions = compile_sheet(
        patches, sheet_path, actors, cover, aimed, sockets, eyes, sprint, incline=incline)
    data = pack(tiles, ids, aimed, sprint, cover, incline=incline)
    data.update(footprints=footprints(sheet_path.parent, grades=True), incline=incline,
                legs=legs, actions=actions, cover=cover, aimed=aimed, sockets=sockets, eyes=eyes, sprint=sprint)
    return data


def pack(tiles, ids, aimed, sprint=(), cover=(), *, incline=()):
    # Intern reflected tiles before comparing across equipment and poses.
    # The high bit records a reflection until the final key is assigned.
    # The cache needs a distinct key for each facing on either OBJ page.
    if any(tiles[0]):
        raise ValueError('Runner tile zero must be blank')
    # Dropping behind a rail can change both halves on consecutive ticks.
    # Keep both facings of the kneel and rise available without reflection.
    transition = set()
    for first in range(0, len(cover), 71):
        for pose in (12, 24, 25, 28):
            pair = cover[first+pose]
            for part in (pair & 255, pair >> 8):
                start = 32*(cover[first]+part)
                transition.update(ids[start:start+32])
    transition.discard(0)
    words, indices, refs = [], {}, []
    for i, tile in enumerate(tiles):
        if tile not in indices:
            key = len(words)
            if key >= 32768:
                raise ValueError('Runner tile ID exceeds 15 bits')
            words.append(unpack('<16H', tile))
            mirror = bytes((v >> 4) | (v & 15) << 4 for y in range(0,32,4)
                           for v in tile[y:y+4][::-1])
            if i not in transition:
                indices[mirror] = key | 32768
            indices[tile] = key
        refs.append(indices[tile])
    counts = Counter(refs[i] & 32767 for i in ids)

    # The crowded downhill approach can coincide with an expensive
    # change of both sprint halves. Keep the forward travel views fast
    # across all phases and weapons. Shared holds benefit on level ground.
    downhill = set()
    if incline:
        for row, angle in enumerate(GRADES):
            if abs(angle) > 45:
                continue
            bank = 17*VIEWS.index(angle)
            first = sprint[bank]
            for kit in range(4):
                for phase in range(4):
                    upper = sprint[bank+1+4*kit+phase] & 255
                    # Walk accounts for 32 keys. Each sprint kit then
                    # has four uphill legs followed by four downhill legs.
                    lower = incline[32+32*row+8*kit+4+phase]
                    downhill.add(first+upper)
                    downhill.add(first+lower)

    def keys(part):
        return {refs[i] & 32767 for i in ids[32*part:32*part+32]}

    # Protect rail changes and both halves of the crowded descent. Elsewhere
    # promote tiles by occupied four-pixel groups. A steady close sight
    # changes much of the silhouette while panning through the gallery.
    fast = {refs[i] & 32767 for i in transition}
    for part in downhill:
        fast.update(keys(part))
    candidates = set()
    close = set()
    steady = set()
    for first in range(0, len(aimed), 92):
        for j, pair in enumerate(aimed[first+1:first+28]):
            for part in (pair & 255, pair >> 8):
                index = aimed[first]+part
                tileset = keys(index)
                candidates.update(tileset)
                if j < 18:
                    close.update(tileset)  # No tile patches on shoulder changes.
                if j < 9:
                    steady.add(index)
                    fast.update(tileset)
    if sprint:
        candidates.update(refs[i] & 32767 for i in ids[32*sprint[0]:])
    fast.update(i for i in candidates if words[i].count(0) <= 2)
    fast.discard(0)

    # Choose bases by frequency. Only a plain tile may become a base, so
    # decoding a changed sleeve or glove never walks a chain of poses.
    # Index candidates by the four-texel groups they have in common.
    # Require three saved groups to cover a two-byte base reference.
    matches = {}
    records = {}
    flipped = {x & 32767 for x in refs if x & 32768}
    # Cache keys 0..0xafff address compressed halfwords, 0xb000..0xbfff
    # select native tiles, 0xc000..0xfffe reflect the first 16K halfwords.
    # Reserve 0xffff because the OBJ cache holds key + 1. Pack the blank
    # at offset zero, then the bases that need a reflected alias.
    fast -= flipped
    for index in sorted(counts, key=lambda i: (bool(i), i not in flipped, -counts[i])):
        tile = words[index]
        common = Counter()
        for j, word in enumerate(tile):
            if word:
                common.update(matches.get((j,word), ()))
        blank = [i for i,w in enumerate(tile) if not w]
        base, saved = 0, 2
        for candidate, n in common.most_common():
            if n <= saved:
                break
            score = n - sum(bool(words[candidate][i]) for i in blank)
            if score > saved:
                base, saved = candidate, score
        if not base or index in fast or index in close:
            base = 0
            for j, word in enumerate(tile):
                if word:
                    matches.setdefault((j,word), []).append(index)
        diff = [(i,w) for i,w in enumerate(tile) if w != words[base][i]]
        mask = sum(1 << i for i,w in diff)
        records[index] = base, mask, [w for i,w in diff]

    # Frequent four-texel groups get one byte. A high byte shared by
    # several groups takes two. Other groups escape to native 4bpp.
    # Native tiles never look up a mask or a group code.
    compressed = [record for i, record in records.items() if i not in fast]
    frequency = Counter(w for _, _, values in compressed for w in values)
    table = [w for w, _ in frequency.most_common(224)]
    codes = {w:[i] for i,w in enumerate(table)}
    high = Counter()
    for w,n in frequency.items():
        if w not in codes:
            high[w >> 8] += n
    prefixes = [v for v,_ in high.most_common(31)]
    for w in frequency:
        if w not in codes:
            hi = w >> 8
            prefix = [224+prefixes.index(hi)] if hi in prefixes else [255, hi]
            codes[w] = prefix + [w & 255]

    # One byte selects a common row mask and signals a base reference.
    masks = [mask for mask,_ in Counter(mask for _,mask,_ in compressed).most_common(127)]
    offsets, stream, direct = {}, [], []
    for index,(base,mask,values) in records.items():
        if index in fast:
            offsets[index] = 0xb000 + len(direct)//16
            direct.extend(words[index])
            continue
        stream.extend([0] * (-len(stream) % 2))
        offsets[index] = len(stream)//2
        code = masks.index(mask) if mask in masks else 127
        stream.append(code | (128 if base else 0))
        if code == 127:
            stream.extend((mask & 255, mask >> 8))
        if base:
            offset = offsets[base]
            stream.extend((offset & 255, offset >> 8))
        for w in values:
            stream.extend(codes[w])
    maps = []
    for i in range(0, len(ids), 32):
        row = []
        for k in ids[i:i+32]:
            ref = refs[k]
            row.append(offsets[ref&32767] + (0xc000 if ref & 32768 else 0))
        maps.append(tuple(row))

    dense = {maps[i] for i in downhill | steady}
    starts, entries = pack_maps(maps, aimed, dense=dense)
    if (len(stream) > 0xb000*2 or len(direct) > 4096*16 or
            any(offsets[i] >= 0x3fff for i in flipped)):
        raise ValueError('Runner dictionary exceeds 16-bit offsets')
    return dict(direct=direct, groups=table, prefixes=prefixes, stream=stream, masks=masks,
                starts=starts, entries=entries)


def near_parts(maps, aimed):
    # A close-aim pose can stay fixed under very high scene load. Copy its
    # map as a single 64-byte block per half, even on an OBJ cache hit.
    near_maps = set()
    for first in range(0, len(aimed), 92):
        for pair in aimed[first+1:first+19]:
            for part in (pair & 255, pair >> 8):
                near_maps.add(maps[aimed[first]+part])
    return near_maps


def pack_maps(maps, aimed, *, dense=None):
    # Store nonblank tiles or the replacements over one plain map.
    # Changed slots can explicitly restore tile zero.
    near_maps = near_parts(maps, aimed) if dense is None else dense
    entries, bases, aliases = [], [], {}
    blank = (0,) * 32
    ordered = Counter(maps).most_common()
    for row, _ in ordered:
        if row in near_maps:
            continue
        best = 0
        base = blank
        cost = 32 - row.count(0)
        for candidate in bases:
            n = 1 + sum(a!=b for a,b in zip(row,candidate))
            if n < cost:
                cost, best, base = n, aliases[candidate], candidate
        start = len(entries)
        diff = [(j,x) for j,x in enumerate(row) if x != base[j]]
        mask = sum(1<<j for j,x in diff)
        if base != blank:
            entries.append(best)
            start |= 32768
        else:
            bases.append(row)
        aliases[row] = start
        entries.extend((mask&65535,mask>>16))
        entries.extend(x for j,x in diff)
    if len(entries) >= 16384:
        raise ValueError('Runner sparse maps exceed 14-bit offsets')
    # Dense maps have their own tag. Address these in whole parts so
    # they do not consume the sparse maps' 14-bit halfword address space.
    if near_maps:
        entries.extend([0]*(-len(entries)%32))
        for row, _ in ordered:
            if row in near_maps:
                if len(entries)//32 >= 16384:
                    raise ValueError('Runner dense map index overflow')
                aliases[row] = len(entries)//32 | 16384
                entries.extend(row)
    starts = [aliases[row] for row in maps]
    return starts, entries


def sizes(data):
    dictionary = 2*sum(len(data[k]) for k in ('direct','groups','masks') if k in data)
    dictionary += len(data.get('prefixes', ())) + len(data.get('dense', ())) + len(data['stream'])
    maps = len(data['legs']) + len(data.get('incline', ())) + len(data['footprints']) + 2*sum(len(data[k]) for k in
        ('entries','starts','actions','cover','aimed','sockets','eyes','sprint'))
    return dictionary, maps


def emit(data, out):
    with out.open('w') as header:
        print('#pragma once\n#include <cstdint>\nnamespace runner64 {', file=header)
        for name, values in data.items():
            bits = 16 if name in ('groups','direct','masks','entries','starts','actions','cover','aimed','sockets','eyes','sprint') else 8
            print(f'inline constexpr uint{bits}_t {name}[] = {{', file=header)
            for i in range(0, len(values), 24):
                print('    ' + ','.join(map(str, values[i:i+24])) + ',', file=header)
            print('};', file=header)
        print('}', file=header)
    dictionary, maps = sizes(data)
    print(f'Runner64 parts={len(data["starts"])} dictionary={dictionary} maps={maps} bytes')
