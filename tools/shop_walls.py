"""Compile the shop's facing panels and side elevations for the column sampler."""
from functools import lru_cache

if __package__:
    from .side_art import cartridge_sides, elevation, receding
    from .shopfront import shopfront, facades
else:
    from side_art import cartridge_sides, elevation, receding
    from shopfront import shopfront, facades


def counter(x):
    """Two sections of rooftop duct, with a rolled rim and inset louvers."""
    k = x % 64
    c = bytearray([1]*64)
    c[:8] = bytes((11, 11, 10, 8, 2, 6, 5, 4))
    c[8:26] = bytes([4]*18)
    c[26:30] = bytes((2, 6, 4, 3))
    if 6 <= k < 58:
        c[8:26] = bytes([1]*18)
        if 9 <= k < 55 and not 30 <= k < 34:
            for y in (10, 15, 20):
                c[y:y+4] = bytes((6, 5, 3, 2))
    elif k in (3, 4, 59, 60):
        c[10:12] = c[22:24] = bytes((7, 2))
    if k < 2:
        c[:30] = bytes([2]*30)
    if x >= 64 and 40 <= k < 55:
        c[9:25] = bytes([4]*16)
        c[11:22] = bytes([2]*11)
        if 43 <= k < 52:
            c[13:17] = bytes([15, 14, 13, 13])
            c[18:20] = bytes([6, 6])
    return bytes(c)


def distant(cols, rgb):
    """Area-filter a 4×2 footprint with a one-texel feather on each edge."""
    @lru_cache(None)
    def choose(total):
        return min(range(1,16), key=lambda i: sum((32*v-s)**2 for v,s in zip(rgb[i],total)))

    def taps(i, n, weights):
        return [(min(n-1,max(0,i+k)),w) for k,w in enumerate(weights, -1)]

    for x in range(0,384,4):
        col = bytearray()
        us = taps(x,384,(1,1,2,2,1,1))
        for y in range(0,128,2):
            total = [0,0,0]
            for v, b in taps(y,128,(1,1,1,1)):
                for u, a in us:
                    for k,c in enumerate(rgb[cols[u][v]]):
                        total[k] += a*b*c
            col.append(choose(tuple(total)))
        yield bytes(col)


def partition_mip(panel, rgb):
    """Keep the wayfinding glyph bright after neutral surface filtering."""
    # Only the dressed elevations use warm paint or cyan beyond the plate.
    brady = any(max(c) >= 12 or max(c[:72]) >= 8 for c in panel)
    for x, column in enumerate(distant(panel, rgb)):
        out = bytearray(column)
        for y in range(64):
            # Thin lit fields should keep their hue when the kernel
            # crosses a dark shutter. Limit the rule to the Stock artwork.
            if brady and 24 <= y < 62:
                patch = [v for c in panel[4*x:4*x+4] for v in c[2*y:2*y+2]]
                for source in (10, 9, 8, 15, 14, 13, 12):
                    if patch.count(source) >= 4:
                        out[y] = source
                        break
            # Preserve the simple two-row dark joints of the wooden slats.
            if panel[4*x][2*y:2*y+2]==bytes((2,2)):
                out[y]=2
            # The plate starts at row 77. Its two-pixel strokes map to
            # exact mip samples. Keep the black surround out of the RGB
            # filter too, or the lamp tint bleeds into the arrowhead.
            if 38 <= y <= 50 and any(11 in c for c in panel[4*x:4*x+4]):
                out[y] = panel[4*x][2*y+1]
        yield bytes(out)


def filter_side(col, rgb):
    """Nearest opaque RGB555 match to a three-row mean with clamped edges."""
    def mean(a, b, c):
        total = tuple(map(sum, zip(rgb[a], rgb[b], rgb[c])))
        return min(range(1, 16), key=lambda i: sum((3*v-s)**2 for v, s in zip(rgb[i], total)))

    return bytes(mean(a, b, c) for a, b, c in zip(col[:1]+col, col, col[1:]+col[-1:]))


def column_ids(offsets, bank):
    """Pack a bank of tagged stripe offsets, retaining nibble parity."""
    height = 64 << (bank & 1)
    ids = []
    for offset in offsets:
        pair = (offset - bank) // height
        index = 2*pair + ((offset >> 1) & 1)
        decoded = bank + (index >> 1)*height + ((index & 1) << 1)
        if not 0 <= index < 256 or decoded != offset:
            raise ValueError(f'cannot pack wall offset {offset} in bank {bank}')
        ids.append(index)
    return ids


def shop_columns(palette, world, market=None, section="market"):
    # The short, frequently used doorway tables stay in work RAM.
    # Distinct per-zone panels use a separate pool of initialized data.
    tables = {}
    pool = bytearray()

    def bank(name, stripes, height):
        start = len(pool)
        ids = {}
        for col in stripes:
            if len(col) != height or not 1 <= min(col) <= max(col) <= 15:
                raise ValueError(f'invalid {name} column')
            if col not in ids:
                upper = len(ids) & 1
                base = len(pool) - upper*height
                ids[col] = base | (upper<<1) | int(height==128)
                if upper:
                    for y, ink in enumerate(col):
                        pool[base+y] |= ink << 4
                else:
                    pool.extend(col)
        for col, addr in ids.items():
            base = addr & ~7
            decoded = bytes((i >> (4 if addr&2 else 0)) & 15 for i in pool[base:base+height])
            if decoded != col or len(col) != 64<<(addr&1):
                raise ValueError(f'{name} failed round trip')
        print(name, len(ids), 'unique columns,', len(pool)-start, 'bytes')
        return ids

    rgb = [tuple((v>>s)&31 for s in (0,5,10)) for v in palette[:16]]

    if "sales" in world and "partitions" not in world:
        # Only these elevations use the indexed column pool. The Hall,
        # east shop and approaches have separate packed strips.
        sides = [(p, p[::-1]) for p in (elevation("neon"), elevation("stockwall"))]
        baked = []
        for pair in sides:
            levels = []
            for height in (128, 64):
                panels = pair if height == 128 else [receding(p) for p in pair]
                ids = bank("sales", (c for p in panels for c in p), height)
                levels.append([[((ids[c] >> 6) << 4) | 8 | (ids[c] & 3)
                                for c in panel] for panel in panels])
            baked.append(levels)
        if len(pool) > 110*1024:
            raise ValueError("sales walls exceed the cartridge column allocation")
        return {}, b"", {}, {"sides": baked}, pool

    for opening in world["openings"]:
        left, right = (opening[k] for k in ("left", "right"))
        if left % 32 or right % 32 or not -2816 <= left < right <= 2816:
            raise ValueError("opening does not fit the panel grid")
        if opening["top"] - opening["bottom"] != 1600:
            raise ValueError("door height changed")
    panels = shopfront(world["openings"])
    if set(panels) != {"arcade", "gallery", "terminal", "arch", "door"}:
        raise ValueError("missing shop facade")
    if any(len(p) != 384 for p in panels.values()):
        raise ValueError("unexpected facing panel width")
    near = bank('nearBase', (c for panel in panels.values() for c in panel), 128)
    mips = {name: list(distant(cols, rgb)) for name, cols in panels.items()}
    mip_base = len(pool)
    far = bank('mipBase', (c for panel in mips.values() for c in panel), 64)
    for name, cols in panels.items():
        tables[name] = (column_ids((near[c] for c in cols), 1) +
                        column_ids((far[c] for c in mips[name]), mip_base))

    # The short rail uses a single byte per sample in the hot counter loop.
    rail_base = len(pool)
    rails = {}
    tables['railDetail'] = [rails.setdefault(counter(x), len(rails)) for x in range(128)]
    if any(len(c) != 64 or min(c) < 1 or max(c) > 15 for c in rails):
        raise ValueError('invalid counter column')
    pool.extend(b''.join(rails))
    if len(pool) >= 32768 or max(max(tables[name]) for name in panels) >= 192:
        raise ValueError("doorway IDs overlap the radio shelf")
    resident = pool
    pool = bytearray()
    fronts, returns = facades(world[section if market else "partitions"], section if market else "shop")
    sides = cartridge_sides(section if market else "shop")
    if len(fronts) != 7 or len(returns) != 7 or len(sides) != 9:
        raise ValueError("expected seven partitions and nine pairs of sides")
    facing = fronts + returns + ([market.terminal()] if market else [])
    if any(len(p) != 384 for p in facing) or any(
            len(pair) != 2 or any(len(p) != 64 for p in pair) for pair in sides):
        raise ValueError("unexpected facade width")
    for height, row in ((128, facing), (128, [p for pair in sides for p in pair])):
        if any(len(c) != height or not 1 <= min(c) <= max(c) <= 15 for p in row for c in p):
            raise ValueError("facades require opaque columns of the declared height")
    mip = [list(partition_mip(p, rgb)) for p in fronts + returns]
    if market:
        mip.append(list(distant(facing[-1], rgb)))
    filtered = [[receding(panel) for panel in pair] for pair in sides]
    small_panels = [p for pair in filtered for p in pair] + mip
    small = bank("facadeSmall", (c for p in small_panels for c in p), 64)
    small_bytes = len(pool)
    tall = facing + [p for pair in sides for p in pair]
    near = bank("facadeNear", (c for p in tall for c in p), 128)
    if len(pool) > 256*1024:
        raise ValueError("facade exceeds 16-bit tagged column addresses")
    if not market and len(pool) > 110*1024:
        raise ValueError("facade columns exceed 110 KiB EWRAM allocation")

    def encode(addr):
        # Bits 4..15 index a 64-byte block. Bit 3 selects the facade pool.
        # The two low bits have the same meaning as in the doorway banks.
        return ((addr >> 6) << 4) | 8 | (addr & 3)

    faces = [[encode(near[c]) for c in panel] + [encode(small[c]) for c in low]
             for panel, low in zip(facing, mip)]
    side_ids = [[[[encode(bank_ids[c]) for c in panel] for panel in level]
                 for bank_ids, level in zip((near, small), pair)] for pair in zip(sides, filtered)]
    boxes = world["partitions"]
    cuts = [(a["z1"]+b["z0"])//2 for a,b in zip(boxes,boxes[1:])]
    zones = [sum(z*256 >= boundary for boundary in cuts) for z in range(128)]
    tables["zone"] = zones
    baked = dict(fronts=faces[:7], returns=faces[7:14], sides=side_ids)
    if market:
        boxes = world[section]
        cuts = [(a["z1"]+b["z0"])//2 for a,b in zip(boxes,boxes[1:])]
        tables["zone"] = [sum(z*256 >= cut for cut in cuts) for z in range(128)]
        baked["terminal"] = faces[14]
    return tables, resident, dict(mipBase=mip_base, railBase=rail_base, smallInkBytes=small_bytes), baked, pool


def emit_panels(name, values):
    shape = ""
    row = values
    while isinstance(row, (list, tuple)):
        shape += f"[{len(row)}]"
        row = row[0]

    def emit(group, indent):
        if isinstance(group[0], int):
            for i in range(0, len(group), 24):
                yield indent + ", ".join(map(str, group[i:i+24])) + ","
        else:
            for g in group:
                yield indent + "{"
                yield from emit(g, indent + "    ")
                yield indent + "},"

    return [f"inline constexpr uint16_t {name}{shape} = {{", *emit(values, "    "), "};"]
