"""Share a native Armature dictionary between both players and support sprites."""
import json
import math
from pathlib import Path
import re
from struct import unpack

from PIL import Image

if __package__:
    from . import runner_art as arm
    from .runner_poses import WALK_ANGLES
else:
    import runner_art as arm
    from runner_poses import WALK_ANGLES


def rifle_cells(folder, reach_limit, manifests):
    """Project the player's carbine onto the standing gloves for the actor pass.

    The foreground gun uses HUD fragments. A companion needs depth-tested
    ink instead, including the flash. Keep each barrel inside the clipped
    source cell, foreshortening it as it turns toward the vanishing point.
    """
    source = (Path(__file__).resolve().parents[1]/'game/render/Barrels.hpp').read_text().split('rifle[] = {')[1].split('}')[0]
    gun = [int(word, 16) for word in re.findall(r'0x[\da-f]+', source)]
    stock = [0x0123310, 0x0012310, 0x0013410, 0x01234f5, 0x0124510, 0x0124510]
    manifest = json.loads((manifests/'aim.json').read_text())
    with Image.open(folder/'aim.png') as sheet:
        for i, (kit, view, fire, _, u, v, ex, ey) in enumerate(manifest):
            if kit != 2 or view != 'standing':
                continue
            x, y = 64*(i%16), 64*(i//16)
            cell = sheet.crop((x,y,x+64,y+64))
            length = math.hypot(u-ex, v-ey)
            co, si = (u-ex)/length, (ey-v)/length
            # Reserve three pixels beyond the muzzle for the flash.
            reach = min(reach_limit, int((60-u)/max(.01,co)), int((v-4)/max(.01,si)))
            for y in range(1,31):
                for x in range(1,63):
                    along = round((x-u)*co-(y-v)*si)
                    cross = round((x-u)*si+(y-v)*co)
                    if fire and 0 <= along-reach <= 2 and abs(cross) <= 2-along+reach:
                        ink = 6 if abs(cross)+along-reach < 2 else 11
                    elif -len(stock) <= along < reach and -2 <= cross <= 2:
                        column = stock[along] if along<0 else gun[round(along*(len(gun)-1)/(reach-1))]
                        ink = column >> (4*(3+cross)) & 15
                    else:
                        continue
                    if ink:
                        cell.putpixel((x,y), ink)
            yield cell
            yield cell.transpose(Image.Transpose.FLIP_LEFT_RIGHT)


def lynch_cells(folder):
    layout = json.loads((folder/'armory.json').read_text())
    with Image.open(folder/'armory.png') as art, Image.open(folder/'lynch-support.png') as support:
        for action in range(10):
            for col, angle in enumerate(WALK_ANGLES):
                if action>=7:
                    x,y=64*col,64*(action-7)
                    yield support.crop((x,y,x+64,y+64))
                else:
                    step = arm.leg_keys(angle)[action if action<5 else 0]
                    index = layout.index([angle,2,step])
                    x,y=64*(index%8),64*(index//8)
                    yield art.crop((x,y,x+64,y+64))


def extend(tiles, ids, legs, sheet_path, palette):
    cast = sheet_path.parent.parent
    with Image.open(sheet_path) as sheet, Image.open(sheet_path.with_name('kane-cover.png')) as cover:
        for art, height in ((sheet, 576), (cover, 64)):
            if (art.mode != 'P' or art.size != (512, height) or
                    art.info.get('transparency') != 0 or art.getextrema()[1] > 15 or
                    art.getpalette()[:48] != palette):
                raise ValueError('Expected a 4bpp Kane sheet with the cast palette and clear index zero')
        lookup = {tile: i for i, tile in enumerate(tiles)}
        bank = len(ids) // 32
        parts = {}
        pairs = []
        bounds = []

        def part(cell, y):
            row = []
            for v in range(y, y+32, 8):
                for u in range(0, 64, 8):
                    raw = cell.crop((u, v, u+8, v+8)).tobytes()
                    tile = bytes(a | b << 4 for a, b in zip(raw[::2], raw[1::2]))
                    if tile not in lookup:
                        lookup[tile] = len(tiles)
                        tiles.append(tile)
                    row.append(lookup[tile])
            return tuple(row)

        def index(row):
            if row not in parts:
                parts[row] = len(parts)
                ids.extend(row)
            return parts[row]

        for action in range(10):
            for col, angle in enumerate(WALK_ANGLES):
                source = cover if action == 9 else sheet
                x, y = col*64, 0 if action == 9 else action*64
                cell = source.crop((x, y, x+64, y+64))
                box = cell.getbbox()
                if not box or min(box[:2]) == 0 or max(box[2:]) == 64:
                    raise ValueError(f'Empty or clipped Kane pose {angle}/{action}')
                if action == 9 and (box[1] < 32 or box[3] != 62):
                    raise ValueError(f'Kane cover head or sole outside crouch band at {angle}')
                upper, lower = part(cell, 0), part(cell, 32)
                if action != 8:
                    # The optional extension is a single 8- or 16-wide
                    # object beside the rifle. The other half stays central.
                    if (box[0] < 16 and box[2] > 48) or any(
                            tile for i, tile in enumerate(upper if action == 9 else lower) if i%8 not in range(2,6)):
                        raise ValueError(f'Kane pose exceeds split object at {angle}/{action}')
                if action < 5:
                    key = legs[5*arm.VIEWS.index(angle)+action]
                    if lower != tuple(ids[32*key:32*key+32]):
                        raise ValueError(f'Kane legs differ from Lynch at {angle}/{action}')
                    if action and index(upper) != pairs[col] & 255:
                        raise ValueError(f'Kane carry seam changes at {angle}/{action}')
                pairs.append(index(upper) | index(lower) << 8)
                bounds.extend(box)
        def append(cell):
            box = cell.getbbox()
            if not box or min(box[:2])==0 or max(box[2:])==64:
                raise ValueError(f'Clipped support pose {len(pairs)}: {box}')
            pairs.append(index(part(cell,0)) | index(part(cell,32)) << 8)
            bounds.extend(box)

        def weapons(folder):
            for reach in (14, 10, 6):
                for cell in rifle_cells(folder, reach, cast):
                    append(cell)

        weapons(sheet_path.parent)
        if len(pairs)!=188 or len(parts)>256:
            raise ValueError('Missing Kane aim cells or part bank overflow')
        second = len(parts)
        parts.clear()
        for cell in lynch_cells(cast):
            append(cell)
        weapons(cast)
        if len(pairs)!=376 or len(parts) > 256:
            raise ValueError('Kane part bank exceeds byte indices')
        return bank, pairs, bounds, second


def player(patches, path, actors, manifests):
    tables = {k: [] for k in ('cover', 'aimed', 'sockets', 'eyes', 'sprint', 'incline')}
    tiles, ids, tables['legs'], tables['actions'] = arm.compile_sheet(patches, path, actors, manifests=manifests, **tables)
    tables['footprints'] = arm.footprints(path.parent, grades=True, manifests=manifests)
    return tiles, ids, tables


def compile_art(patches, sheet_path, actors):
    tiles, ids, data = player(patches, sheet_path, actors, sheet_path.parent)
    other = sheet_path.parent/'kane'/sheet_path.name
    alt, parts, tables = player(patches, other, actors, sheet_path.parent)
    if tables['sockets'] != data['sockets'] or tables['eyes'] != data['eyes']:
        raise ValueError('Both actors must share aim bones')
    del tables['sockets'], tables['eyes']
    data['partnerBase'] = [len(ids)//32]
    for name, values in tables.items():
        data['partner'+name.capitalize()] = values
    lookup = {tile:i for i,tile in enumerate(tiles)}
    for tile in alt:
        if tile not in lookup:
            lookup[tile] = len(tiles)
            tiles.append(tile)
    ids.extend(lookup[alt[i]] for i in parts)
    with Image.open(sheet_path) as lynch:
        bank, pairs, bounds, second = extend(tiles, ids, data['legs'], other.parent/'kane.png',
                                     lynch.getpalette()[:48])
    # A native key is the tile number itself. Both players, both support
    # actors and both VRAM cache pages see exactly the same key space.
    rows = {}
    starts = []
    for i in range(0,len(ids),32):
        row = tuple(ids[i:i+32])
        starts.append(rows.setdefault(row,len(rows)))
    if any(tiles[0]) or max(len(tiles),len(starts),len(rows)) >= 65535:
        raise ValueError('Invalid native Armature dictionary')
    data.update(direct=list(unpack(f'<{16*len(tiles)}H',b''.join(tiles))), starts=starts,
                entries=[key for row in rows for key in row])
    expanded = []
    indices = {}
    tile_map = []
    for key in ids[32*bank:]:
        if key and key not in indices:
            indices[key] = len(indices)+1
            tile = unpack('<16H',tiles[key])
            for y in (0, 4):
                for x in (0, 1):
                    for row in range(y, y+4):
                        pixels = tile[2*row+x]
                        expanded.extend((pixels >> shift & 15)*17 for shift in (0,4,8,12))
        tile_map.append(indices.get(key, 0))
    data.update(kaneZoom=expanded, kaneZoomMap=tile_map, kane=[bank, *pairs], supportLayout=[len(pairs)//2,second], kaneBounds=bounds)
    print(f'Armature: {len(tiles)} unique tiles, {len(rows)} half maps, {len(pairs)} support cells')
    return data
