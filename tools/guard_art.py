"""Pack combat drawings with their exact coverage masks for the guard stream."""
import json
import struct
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / "gfx/lava-castle"


def pack(cell):
    bounds = cell.getbbox()
    if not bounds or min(bounds[:2]) < 1 or max(bounds[2:]) > 31:
        raise ValueError(f"Empty or clipped guard {bounds}")
    px = cell.load()
    rows = [sum(bool(px[x, y]) << x for x in range(32)) for y in range(32)]
    # OBJ 1D layout. Four neighbouring 4-bit indices per halfword.
    words = [sum(px[x+k, y] << (4*k) for k in range(4))
             for ty in range(0, 32, 8) for tx in range(0, 32, 8)
             for y in range(ty, ty+8) for x in (tx, tx+4)]
    for y in range(32):
        for x in range(32):
            at = ((y//8)*4+x//8)*16 + (y%8)*2 + (x%8)//4
            if (words[at] >> ((x%4)*4)) & 15 != px[x, y]:
                raise ValueError("Guard tile round trip failed")
    return bounds, rows, words


def cartridge(cell):
    bounds, rows, words = cell
    mask = ','.join(f'{v:#x}u' for v in rows)
    patch = '{0,32,16,30,' + ','.join(map(str, bounds)) + ',{' + mask + '}}'
    return patch, struct.pack('<256H', *words)


REACTIONS = ('ready', 'flinch', 'kneel', 'fall')
COMBAT = ('low', 'lift', 'aim', 'fire', 'recoil', 'reload1', 'reload2', 'reload3',
          'dip', 'crouch', 'peek', 'walk0', 'walk1', 'walk2', 'walk3',
          'run0', 'run1', 'run2', 'run3', 'stagger', 'buckle',
          'back1', 'back2', 'slump1', 'slump2')
BEATS = REACTIONS[1:] + COMBAT
MODELS = ('Roof-01', 'Electro-04')
VIEWS = ('front', 'quarter', 'profile', 'rear-quarter', 'rear')
# Longplay keeps the two live runner banks at tiles 256..383. The rest
# of the former inspection atlas is available until the first shadow.
SLOTS = (*range(0, 256, 16), *range(384, 528, 16))


def read_sheet(name, actions, palette):
    width = len(actions)
    manifest = json.loads((ART/f'characters/{name}.json').read_text())
    if manifest['size'] != 32 or manifest['pivot'] != [16, 30] or len(manifest['cells']) != 10*width:
        raise ValueError(f'Invalid guard layout in {name}')
    with Image.open(ART/f'characters/{name}.png') as sheet:
        if (sheet.mode != 'P' or sheet.size != (width*32, 320) or sheet.getextrema()[1] > 15
                or sheet.getpalette()[:48] != palette or sheet.info.get('transparency') != 0):
            raise ValueError(f'Expected ten rows in the cast palette in {name}')
        cells = []
        seen = set()
        for i, key in enumerate(manifest['cells']):
            y, x = divmod(i, width)
            expected = (MODELS[y//5], VIEWS[y%5], actions[x], x, y)
            if tuple(key[k] for k in ('model','view','action','x','y')) != expected:
                raise ValueError(f'Unexpected {name} key at {x}, {y}')
            cell = sheet.crop((32*x, 32*y, 32*x+32, 32*y+32))
            if cell.tobytes() in seen or tuple(key['bounds']) != cell.getbbox():
                raise ValueError(f'Duplicate drawing or stale bounds at {name} {x}, {y}')
            if name == 'combat':
                hot = {6, 11} & set(cell.tobytes())
                if hot != ({6, 11} if actions[x] == 'fire' else set()):
                    raise ValueError(f'Unexpected flash inks at {name} {x}, {y}')
            seen.add(cell.tobytes())
            cells.append(pack(cell))
        return [cells[i:i+width] for i in range(0,len(cells),width)]


def support(cell):
    # Use the runner's foot and lower-body bands on a common 64 px grid.
    # Guard pivots are already at floor level. Exclude the weapon silhouette
    # from standing support and widen the base only for a grounded torso.
    from tools.runner_art import footprint
    bounds, rows, _ = cell
    image = Image.new("L", (32, 32))
    image.putdata([(row >> x) & 1 for row in rows for x in range(32)])
    x, _, rx, ry = footprint(image.resize((64, 64), Image.Resampling.NEAREST),
                             prone=bounds[3]-bounds[1] <= 10)
    return (x if x < 128 else x-256, rx, ry)


def guide(cell):
    return '{' + ','.join(map(str, support(cell))) + '}'


def drawings():
    with Image.open(ART/'actors.png') as boot:
        palette = boot.getpalette()[:48]
    old = read_sheet('guards', REACTIONS, palette)
    new = read_sheet('combat', COMBAT, palette)
    return [a[1:] + b for a, b in zip(old, new)]


def validate_selection(selection):
    if (not isinstance(selection, dict) or set(selection) != {'model', 'poses', 'aliases'}
            or selection['model'] not in MODELS):
        raise ValueError('Invalid guard profile')
    poses, aliases = selection['poses'], selection['aliases']
    if (not isinstance(poses, dict) or not isinstance(aliases, dict)
            or poses.keys() | aliases.keys() != set(BEATS) or poses.keys() & aliases.keys()
            or any(not isinstance(target, str) or target not in poses or target == 'fire'
                   for target in aliases.values())
            or not {'fire', 'flinch', 'fall', 'back2', 'slump2'} <= poses.keys()):
        raise ValueError('Missing or invalid guard pose')
    for name, views in poses.items():
        if (not isinstance(views, list) or not views or any(v not in VIEWS for v in views)
                or len(views) != len(set(views))):
            raise ValueError(f'Invalid guard views for {name}')
    if sum(map(len, poses.values())) > len(SLOTS):
        raise ValueError('Too many resident guard drawings')


def resident(selection, patches, obj, bg, output):
    """Store the selected pixels, coverage and selector in the boot streams."""
    validate_selection(selection)
    if len(patches) != 33 or len(obj) != 528*16 or any(
            p['tile_index'] != 16*i or p['width'] != 32 or p['height'] != 32
            for i, p in enumerate(patches)):
        raise ValueError('Unexpected Longplay actor layout')
    model = MODELS.index(selection['model'])*len(VIEWS)
    bank = drawings()
    keys = {}
    records = bytearray()
    guides = []
    for name, views in selection['poses'].items():
        for view in views:
            angle = VIEWS.index(view)
            bounds, rows, words = bank[model+angle][BEATS.index(name)]
            guides.append(guide((bounds, rows, words)))
            tile = SLOTS[len(keys)]
            keys[name, angle] = len(patches)+len(keys)
            obj[tile*16:(tile+16)*16] = words
            records.extend(struct.pack('<H7B3x32I', tile, 32, 16, 30, *bounds, *rows))

    # Append to the canonical patch table, preserving every runner's
    # projection and state ID. Bake nearest retained bearings once.
    start = 64+140*len(patches)
    lookup = len(patches)+len(keys)
    for view in range(len(VIEWS)):
        for beat in BEATS:
            name = selection['aliases'].get(beat, beat)
            angles = map(VIEWS.index, selection['poses'][name])
            angle = min(angles, key=lambda a: abs(view-a))
            records.append(keys[name, angle])
    if start+len(records) > 195*64 or any(bg[start:start+len(records)]):
        raise ValueError('Guard coverage overlaps occupied BG0 tiles')
    bg[start:start+len(records)] = records
    output.write_text(f'''#pragma once
namespace enemyArt {{
inline constexpr GuardSupport supports[]={{{",".join(guides)}}};
// Longplay shares one costume. The table follows the coverage records in BG0.
inline GuardArt drawing(bool, unsigned view, unsigned beat, bool mirror) {{
    const auto* ids=reinterpret_cast<const uint8_t*>(bsp::longplayPatches+{lookup});
    const unsigned id=ids[view*{len(BEATS)}+beat];
    return {{bsp::longplayPatches+id,mirror,supports[id-{len(patches)}]}};
}}
}}
''')


def main():
    bank = drawings()
    rows = [[cartridge(cell) for cell in row] for row in bank]

    # Adjacent drawings may share transparent margins. Keep each source
    # contiguous and word-aligned so VBlank can still transfer 512 B directly.
    pool = bytearray()
    offsets = []
    for row in rows:
        indices = []
        for _, cell in row:
            overlap = min(len(pool)-len(pool.rstrip(b'\0')), len(cell)-len(cell.lstrip(b'\0'))) & ~3
            indices.append((len(pool)-overlap)//4)
            pool.extend(cell[overlap:])
        offsets.append(indices)
    for row, indices in zip(rows, offsets):
        for (_, cell), index in zip(row, indices):
            if index > 65535 or pool[4*index:4*index+512] != cell:
                raise ValueError("Invalid cartridge guard stream")
    pixels = struct.unpack(f'<{len(pool)//2}H', pool)

    def array(data):
        return ',\n'.join('{' + ','.join(map(str, row)) + '}' for row in data)

    out = ROOT/'build/guard_art.hpp'
    out.parent.mkdir(exist_ok=True, parents=True)
    out.write_text('''#pragma once
namespace enemyArt {
inline constexpr bsp::SpritePatch coverage[][28]={
''' + array([[patch for patch, _ in row] for row in rows]) + '''
};
inline constexpr GuardSupport supports[][28]={
''' + array([[guide(cell) for cell in row] for row in bank]) + '''
};
inline constexpr uint16_t offsets[][28]={
''' + array(offsets) + '''
};
alignas(4) inline constexpr uint16_t images[]={
''' + ',\n'.join(','.join(map(str, pixels[i:i+32])) for i in range(0, len(pixels), 32)) + '''
};
inline GuardArt drawing(bool electro,unsigned view,unsigned beat,bool mirror) {
    const unsigned row=(electro ? 5 : 0)+view;
    return {&coverage[row][beat],images+2*offsets[row][beat],mirror,supports[row][beat]};
}
}
''')


if __name__ == '__main__':
    main()
