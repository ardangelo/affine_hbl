"""Compile Doorway's gameplay atlas into unused BG characters for multiboot."""
from collections import Counter
from struct import pack

from . import generate_demo_assets as demo, shopfront, street_art, market_art, street_props
from . import reduction, side_art
from .shop_walls import counter, distant, filter_side


def dictionary(columns, rgb, limit):
    """Reuse complete source stripes, favoring common and high-contrast details."""
    import numpy as np
    counts = Counter(columns)
    if any(min(c) < 1 or max(c) > 15 for c in counts):
        raise ValueError("non-opaque wall stripe")
    row = np.array([list(c) for c in counts])
    samples = np.array(rgb, dtype=np.int32)[row]
    nearest = np.full(len(row), 1 << 30)
    usage = np.array(list(counts.values()))
    ids = np.zeros(len(row), dtype=np.int32)
    stripes = []
    for i in range(min(limit, len(row))):
        choice = (nearest * usage).argmax()
        stripes.append(bytes(row[choice].tolist()))
        error = ((samples - samples[choice])**2).sum(axis=(1, 2))
        ids[error < nearest] = i
        nearest = np.minimum(error, nearest)
    return stripes, dict(zip(counts, map(int, ids)))


def shutter():
    """A repeatable shop shutter with a lit exit at either free edge."""
    p = shopfront.Panel()
    r = p.rect
    r(0, 0, 192, 46, 3)
    for x in range(0, 192, 32):
        r(x+3, 8, 26, 35, 1)
        r(x+4, 9, 24, 32, 2)
        r(x+4, 9, 24, 4, 5)
        r(x+4, 29, 24, 1, 5)
    r(0, 46, 192, 13, 1)
    r(0, 46, 192, 2, 6)
    r(0, 48, 192, 3, 4)
    r(0, 52, 192, 2, 3)
    r(0, 57, 192, 1, 9)
    for y in range(62, 120, 8):
        r(0, y, 192, 6, 3)
        r(0, y, 192, 1, 5)
        r(0, y+6, 192, 1, 1)
    for x in range(0, 193, 32):
        r(x-2, 59, 4, 69, 1)
        r(x, 59, 1, 69, 5)
    # Broken storefronts. The two ends face different doors. Reuse signs
    # and a few common columns for stained panels and curb-height crates.
    for x in (8, 36, 77, 151, 168):
        r(x, 57, 3, 2, 1)
        r(x, 59, 2, 6, 4)
        r(x+1, 103, 1, 21, 2)
    for y in (79, 82, 86, 90):
        r(74, y, 10, 2, 8)
    r(72, 73, 14, 3, 10)
    r(73, 77, 2, 22, 5)
    for x in (101, 121, 145):
        r(x, 66, 8, 10, 6)
        r(x, 66, 8, 3, 8)
        r(x+3, 71, 4, 1, 3)
    street_props.place(p, *street_props.placements().special["compact/shutter"])
    shopfront.sign(p, 5, 77, True)
    shopfront.sign(p, 165, 77)
    return p.columns()


def walls(palette, world, tiles, tilemap, first):
    profile = reduction.policy()
    with street_props.use_images(reduction.reduce_props(street_props.load(), profile["props"])):
        return pack_walls(palette, world, tiles, tilemap, first, profile)


def pack_walls(palette, world, tiles, tilemap, first, profile):
    """Keep the original affine floor, ceiling, skyline and zero tile."""
    if first != 195:
        raise ValueError("plane slots changed")
    # The inspector was the only user of the first 24 atlas rows.
    tilemap[:24*64] = [0] * (24*64)
    tilemap[38*64:40*64] = [0] * (2*64)
    for y in range(24, 38):
        tilemap[y*64+56:y*64+64] = [0] * 8
    # Reclaim BG3's portal characters too. The last 4 KiB is the map.
    tiles[49152:] = bytes(12288)
    # Relocate the lower sky to the first nonzero characters. Neither
    # sky layer shares tiles with the floor across this map boundary.
    for bank, start, finish, unused in ((1, 24, 28, 13), (2, 28, 31, 18)):
        for row in range(start, finish):
            for half in (0, 7):
                for x in range(56):
                    cell = (row+half)*64+x
                    if not unused < tilemap[cell] < first:
                        raise ValueError('sky slot out of range')
                    tilemap[cell] -= unused
        origin = bank*16384
        tiles[origin+64:origin+64*(first-unused)] = tiles[origin+64*(1+unused):origin+64*first]
    gaps = ((0, 1, 195), (1, 47, 195), (2, 133, 195))
    for bank, low, high in gaps:
        top = (24 if bank == 1 else 28) * 64
        end = top + (4 if bank == 1 else 3)*64
        sky = tilemap[top:end] + tilemap[top+448:end+448] if bank else []
        if any(low <= index < high for index in sky + tilemap[40*64:]):
            raise ValueError("stripe pool overlaps visible characters")
        tiles[bank*16384+64*low:bank*16384+64*high] = bytes(64*(high-low))
    rgb = [tuple((v>>s)&31 for s in (0,5,10)) for v in palette[:16]]
    panels = shopfront.shopfront(world["openings"])
    panels.update(service=shutter(), dvd=shopfront.rental(), market=market_art.terminal(),
                  exit=street_art.terminal(compact=True))
    # Share the complete arrow columns including the dark surround.
    panels["dvd"][160:224] = panels["service"][320:384]
    strips = side_art.panels([profile["side_pairs"][zone] for zone in reduction.ZONES])
    edges = []
    for pair in strips:
        edges.extend(pair)
        edges.extend([filter_side(col, rgb) for col in p] for p in pair)

    def store(start, limit, source, height):
        cols, ids = dictionary((c for p in source for c in p), rgb, limit)
        if len(cols) & 1:
            cols.append(cols[-1])
        packed = reduction.pack_columns(cols, height)
        tiles[start:start+len(packed)] = packed
        return {c: (start + (i//2)*height) | (i%2)*2 | int(height==128)
                for c,i in ids.items()}

    # Absolute byte offsets from character block zero. Low bits carry
    # nibble parity and height. No per-pixel dictionary decode is needed.
    # Duplicate the exact validated SpritePatch layout for the CPU reader.
    # The linked runtime span and scale table refer to these VRAM slots.
    patches = b''.join(pack('<H7B3x32I', p['tile_index'], p['width'], p['pivot_x'],
                            p['pivot_y'], *p['bounds'], *p['rows']) for p in world['sprite_patches'])
    if len(patches) != 4620:
        raise ValueError('Longplay SpritePatch pool changed')
    tiles[64:64+len(patches)] = patches
    scale = 32768+133*64
    tiles[scale:scale+3074] = pack('<1537H', *(0 if i < 4 else (131072+i//2)//i for i in range(1537)))
    # Preserve the illuminated terminal sign. Above the lintel the hanging
    # lines can repeat across the sign, freeing unrelated column variants.
    cols = panels['exit']
    for i in range(132, 252):
        cols[i] = cols[136][:52] + cols[i][52:]
    priority = list(dict.fromkeys(cols[132:252]))
    for x in (0, 160):
        priority.extend(dict.fromkeys(panels['service'][2*x:2*(x+32)]))
    priority.extend(panels['service'][70:118:6])
    priority.extend(panels['service'][250:308:6])
    # Keep the rental glyph and its repeatable counter columns through packing.
    priority.extend(dict.fromkeys(panels['dvd'][40:160]))
    far = [list(distant(cols, rgb)) for cols in panels.values()]
    tall = store(4736, profile["wall_columns"]["near"], [*panels.values(), priority*150], 128)
    dvd_index = list(panels).index("dvd")
    far[dvd_index][40:56] = far[list(panels).index("service")][80:96]
    short = store(16384+47*64, profile["wall_columns"]["far"], far+edges+[far[dvd_index], strips[2][1], far[5]]*12, 64)
    # Check the actual decoded sign regions after dictionary substitution.
    # Both directional masks and the illuminated EXIT must survive packing.
    for panel, x, end, top, bottom, ink in (
            ("service", 10, 54, 77, 101, 11), ("service", 330, 374, 77, 101, 11),
            ("dvd", 170, 214, 77, 101, 11), ("dvd", 50, 152, 64, 88, 11),
            ("exit", 132, 252, 52, 86, 15)):
        total = errors = 0
        for col in panels[panel][x:end]:
            addr = tall[col]
            base, shift = addr & ~3, (addr & 2)*2
            for y in range(top, bottom):
                before = col[y] == ink
                after = ((tiles[base+y] >> shift) & 15) == ink
                total += before
                errors += before != after
        if not total or errors*10 > total:
            raise ValueError(f"{panel} navigation mask lost at {x}: {errors} errors for {total} pixels")
    rails = {}
    detail = [rails.setdefault(counter(x), len(rails)) for x in range(128)]
    rail = 4736 + 57*128
    if rail+len(rails)*64 > first*64:
        raise ValueError("rail exceeds BG0 gap")
    tiles[rail:rail+len(rails)*64] = b''.join(rails)
    ids = []
    header = [f'inline constexpr unsigned railBase = {rail};']
    # After the scale factors, 894 bytes remain before the first floor
    # tile. Keep immutable rail and zone lookups there during play.
    lookup = scale + 3076
    header += ['#ifdef SYS_GBA', 'extern "C" const uint8_t railDetail[128];',
               'extern "C" const uint8_t zones[3][128];', '#else']
    header += demo.emit_array("railDetail", "uint8_t", detail)
    tables = bytearray(detail)
    header += ["inline constexpr uint8_t zones[3][128] = {"]
    for section in (None, 'market', 'street'):
        boxes = world[section or "partitions"]
        cuts = [(a["z1"]+b["z0"])//2 for a,b in zip(boxes, boxes[1:])]
        zones = [sum(z*256 >= edge for edge in cuts) for z in range(128)]
        tables.extend(zones)
        header.append("    {" + ",".join(map(str, zones)) + "},")
    header += ["};", "#endif"]
    if len(tables)!=512 or lookup+len(tables)>32768+first*64:
        raise ValueError("Longplay wall lookups exceed the BG2 gap")
    tiles[lookup:lookup+len(tables)] = tables
    for (name, cols), mip in zip(panels.items(), far):
        header.append(f'inline constexpr unsigned {name}Offset = {49152 + 2*len(ids)};')
        ids.extend(tall[c] for c in cols)
        ids.extend(short[c] for c in mip)
    header.append(f'inline constexpr unsigned sideOffset = {49152 + 2*len(ids)};')
    ids.extend(short[c] for row in edges for c in row)
    if 49152+2*len(ids) > 60864:
        raise ValueError("wall tables collide with Longplay cover")
    tiles[49152:49152+2*len(ids)] = pack(f'<{len(ids)}H', *ids)
    # The two boot streams are decoded into adjacent VRAM. Continue the
    # cover sheet past the end of BG3 into the retired inspector rows.
    cover, top = side_art.cover_ink(True), side_art.counter_top(True)
    if len(cover) != 1920 or len(top) != 128 or len(tiles) != 61440:
        raise ValueError("Longplay cover layout changed")
    split = len(tiles)-60864
    tail = cover[split:] + top
    if len(tail) > 24*64 or any(tilemap[:len(tail)]):
        raise ValueError("Longplay cover overlaps the sky")
    delivery = side_art.counter_top(True, "delivery-top")
    if len(delivery) != 128 or any(tilemap[38*64:40*64]):
        raise ValueError("Longplay delivery layout changed")
    tilemap[38*64:40*64] = delivery
    tiles[60864:] = cover[:split]
    tilemap[:len(tail)] = tail
    return header
