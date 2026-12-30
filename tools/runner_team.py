"""Share a native Armature dictionary between both players and support sprites."""
import json
from pathlib import Path

from PIL import Image

if __package__:
    from . import runner_art as arm
    from .aim_art import rifle_cells, standing
    from .character_poses import COMPOSED, SCENES, WALK, Poses, cell as crop
else:
    import runner_art as arm
    from aim_art import rifle_cells, standing
    from character_poses import COMPOSED, SCENES, WALK, Poses, cell as crop


def support_cells(actor, folder=COMPOSED):
    """Select the same equipped poses when swapping the controlled player."""
    poses = Poses(folder / actor, 'rifle')
    for phase, beat in ((4,'carry'), (0,'carry'), (1,'carry'), (2,'carry'), (3,'carry'),
                        (4,'settle'), (4,'fire'), (4,'transfer')):
        for view in WALK:
            yield poses.walk(view, phase, beat)
    for view in WALK:
        yield poses.crawl(view, 'plant_left')
    for pose in (87, -87, 129, 129, 108, -108, -129, -129):
        cell = crop(poses.sheets['shelter'], abs(pose))
        yield cell if pose > 0 else cell.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    for index in range(18):
        cell = crop(poses.sheets['kit'], 148*13+index)
        yield cell
        yield cell.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    # A short target needs a separate hand layer for the foreshortened barrel.
    for reach in (10, 6):
        yield from rifle_cells(folder, actor, reach)


def extend(tiles, ids, palette, folder):
    bank = len(ids)//32
    bounds, split, offsets = [], [], []
    lookup = {tile:i for i,tile in enumerate(tiles)}

    def append(cell):
        box = cell.getbbox()
        if (cell.mode!='P' or cell.size!=(64,64) or cell.getpalette()[:48]!=palette
                or cell.getextrema()[1]>15 or not box or min(box[:2])==0 or max(box[2:])==64):
            raise ValueError(f'Invalid support pose {len(split)} at {box}')
        # Recenter a narrow silhouette within the four streamed columns.
        # Record its true origin so the camera and contact stay planted.
        shift = 0
        if len(split)%188<80 and box[2]-box[0]<=32:
            shift = min(0,box[0]-16) or max(0,box[2]-48)
            if shift:
                cell = cell.crop((shift,0,shift+64,64))
                box = cell.getbbox()
        offsets.append(shift & 255)
        bounds.extend(box)
        # The side strip is only 32 pixels tall. If the weapon spans
        # both halves or both sides, retain the complete affine square.
        y = 0 if len(split)%188//8==9 else 32
        fixed = cell.crop((0,y,64,y+32)).getbbox()
        split.append(int((box[0]>=16 or box[2]<=48) and
                         (not fixed or (fixed[0]>=16 and fixed[2]<=48))))
        for v in range(0,64,8):
            for u in range(0,64,8):
                raw = cell.crop((u,v,u+8,v+8)).tobytes()
                tile = bytes(a | b<<4 for a,b in zip(raw[::2],raw[1::2]))
                if tile not in lookup:
                    lookup[tile] = len(tiles)
                    tiles.append(tile)
                ids.append(lookup[tile])

    for actor in ('kane', ''):
        start = len(split)
        for cell in support_cells(actor, folder):
            append(cell)
        if len(split) - start != 188:
            raise ValueError('Incomplete companion bank')
    return bank, bounds, split, offsets


def player(patches, path, actors, manifests):
    tables = {k: [] for k in ('cover', 'sprint', 'incline')}
    tiles, ids, tables['legs'], tables['actions'] = arm.compile_sheet(patches, path, actors, manifests=manifests, **tables)
    tables['footprints'] = arm.footprints(path.parent, grades=True, manifests=manifests)
    return tiles, ids, tables


def compile_art(patches, sheet_path, actors, folder=COMPOSED):
    tiles, ids, data = player(patches, sheet_path, actors, sheet_path.parent)
    other = sheet_path.parent/'kane'/sheet_path.name
    alt, parts, tables = player(patches, other, actors, sheet_path.parent)
    # Shortened rifles use just the two standing stages on each costume.
    data['sockets'], data['eyes'] = [], []
    for actor in ('', 'kane'):
        for _, grip, eye in standing(folder, 2, actor):
            data['sockets'].append(grip)
            data['eyes'].append(eye)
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
        palette = lynch.getpalette()[:48]
        bank, bounds, split, offsets = extend(tiles, ids, palette, folder)
    # A native key is the tile number itself. Both players, both support
    # actors and both VRAM cache pages see exactly the same key space.
    support_end = len(ids)
    lookup = {tile:i for i,tile in enumerate(tiles)}
    contacts = json.loads((folder/'contacts.json').read_text())
    if len(contacts)!=4 or any(len(seq)!=108 for seq in contacts):
        raise ValueError('Incomplete weapon sockets')
    for source, target in [('eye','aimOrigins'), ('muzzle','muzzles'), ('emitter','emitters')]:
        coords = [key[source] for seq in contacts for key in seq]
        if any(not (0 <= x < 64 and 0 <= y < 64) for x,y in coords):
            raise ValueError(f'Invalid {source} socket')
        data[target] = [x + 256*y for x,y in coords]
    scenes = json.loads((folder/'environment.json').read_text())
    layouts = SCENES
    for name,cols,count in layouts:
        if len(scenes[name])!=4 or any(len(kit)!=count for kit in scenes[name]):
            raise ValueError(f'Incomplete {name} contacts')
    data.update(vaultBottom=[], bodyBase=[], bodyBias=[], sceneEye=[], sceneMuzzle=[], sceneEmitter=[])
    # Local 16-bit tile references. Keep both pages independent of the
    # previously selected gun, including across alternating OBJ uploads.
    def store(cell):
        for v in range(0,64,8):
            for u in range(0,64,8):
                pixels=cell.crop((u,v,u+8,v+8)).tobytes()
                tile=bytes(a | b<<4 for a,b in zip(pixels[::2],pixels[1::2]))
                if tile not in lookup:
                    lookup[tile]=len(tiles)-offset
                    tiles.append(tile)
                ids.append(lookup[tile])

    offset = 0
    # Both players share control points and logical cell order. Measure
    # ground contacts on each costume and keep its own artwork intact.
    for actor, sheets in enumerate((folder, folder/'kane')):
        support = []
        data['partnerSupport' if actor else 'sceneSupport'] = support
        for kit in range(1,5):
            if kit in (1,3):
                if actor or kit==3:
                    offset = len(tiles)
                    lookup = {tiles[0]:0}
                    tiles.append(tiles[0])
                data['bodyBase'].append(len(ids)//32)
                data['bodyBias'].append(offset)
            with Image.open(sheets/f'kit{kit}.png') as sheet:
                if (sheet.mode != 'P' or sheet.size != (13*64,157*64) or
                        sheet.info.get('transparency') != 0 or sheet.getextrema()[1] > 15 or
                        sheet.getpalette()[:48] != palette):
                    raise ValueError(f'Invalid weapon sheet {kit}')
                seen = set()
                for i in range(2041):
                    x,y=i%13*64,i//13*64
                    cell=sheet.crop((x,y,x+64,y+64))
                    box=cell.getbbox()
                    close=i>=148*13+54
                    if not box or min(box[:2])==0 or box[2]==64 or (not close and box[3]==64):
                        raise ValueError(f'Clipped or empty figure {kit}/{i} at {box}')
                    # Sprint has one drawing per row. Check the source padding
                    # and leave it out of the ROM map.
                    pixels=cell.tobytes()
                    if i%13==0:
                        carry=pixels
                    if 72*13<=i<148*13 and i%13:
                        if pixels!=carry:
                            raise ValueError(f'Unexpected sprint action {kit}/{i}')
                        continue
                    if pixels in seen and (i%13==0 or i>=148*13):
                        raise ValueError(f'Duplicate body {kit}/{i}')
                    seen.add(pixels)
                    if 148*13<=i<148*13+108:
                        u,v=contacts[kit-1][i-148*13]['muzzle']
                        if not cell.crop((u-2,v-2,u+3,v+3)).getbbox():
                            raise ValueError(f'Detached muzzle {kit}/{i}')
                    store(cell)
            if len(tiles)-offset >= 65535:
                raise ValueError('Weapon tile bank overflow')
        for gun in range(4):
            for name,cols,count in layouts:
                rows=(count+cols-1)//cols
                with Image.open(sheets/f'{name}{gun+1}.png') as sheet:
                    if count%cols and sheet.crop((count%cols*64,(rows-1)*64,cols*64,rows*64)).getbbox():
                        raise ValueError(f'Unexpected {name} padding for weapon {gun+1}')
                    if (sheet.mode!='P' or sheet.size!=(cols*64,rows*64) or
                            sheet.info.get('transparency')!=0 or sheet.getextrema()[1]>15 or
                            sheet.getpalette()[:48]!=palette):
                        raise ValueError(f'Invalid {name} sheet for weapon {gun+1}')
                    for i,key in enumerate(scenes[name][gun]):
                        x,y=i%cols*64,i//cols*64
                        cell=sheet.crop((x,y,x+64,y+64))
                        box=cell.getbbox()
                        if not box or min(box[:2])==0 or max(box[2:])==64:
                            raise ValueError(f'Empty or clipped {name} {gun+1}/{i} at {box}')
                        for socket in ('eye','muzzle','emitter','grip'):
                            u,v=key[socket]
                            if not (0<=u<64 and 0<=v<64):
                                raise ValueError(f'Invalid {name} {gun+1}/{i} {socket}')
                            if not actor and socket!='grip':
                                data['scene'+socket.title()].append(u+256*v)
                        if name == 'traverse' and i < 4:
                            # Only a few texels at the palm or boot can need
                            # edge repair when the hand crosses the rail.
                            pixels = cell.load()
                            for x in range(64):
                                data['vaultBottom'].append(next((y+1 for y in range(63, -1, -1)
                                                                 if pixels[x, y]), 0))
                        prone=name=='traverse' and (i==10 or 13<=i<81)
                        support.extend(arm.footprint(cell,prone=prone))
                        store(cell)
        if len(tiles)-offset>=65535:
            raise ValueError('Environment tile bank overflow')
    if __package__:
        from . import character_pack
    else:
        import character_pack
    character_pack.pack(tiles,ids,data,bank)
    data.update(supportLayout=[len(split)//2,bank],kaneBounds=bounds,supportSplit=split,supportOffset=offsets)
    return data
