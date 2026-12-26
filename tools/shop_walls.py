"""Compile the shop's facing panels and side elevations for the column sampler."""
from functools import lru_cache

if __package__:
    from .shopfront import shopfront
else:
    from shopfront import shopfront


def portal(x, left, right, tint, front):
    # Preserve the clear span and 6.25-unit headroom of the actual opening.
    edge = max(left-1-x, x-right)
    dark, mid, bright = tint
    # Recess the shutter in a dark steel housing. Shelves right up to
    # both jambs camouflage the route when seen across the counter.
    if 16 <= edge < 64 and bright == 14:
        c = bytearray([1]*128)
        for y in range(4, 96, 8):
            c[y:y+4] = bytes((2, 4, 3, 2))
        c[96:122] = bytes([3]*26)
        c[98:100] = bytes([5]*2)
        c[101:119] = bytes([8]*18)
        c[103:106] = bytes([10, 10, 9])
        c[107:117] = bytes([2]*10)
        return bytes(c)
    if edge >= 16:
        return front[x]
    c = bytearray([1]*128)
    if edge >= 0:
        ink = (1, 5, dark, mid, bright, bright, bright, bright, mid, dark, 3, 4, 4, 3, 2, 1)
        c[:] = bytes([ink[edge]])*128
        for y in (14, 44, 100, 121):
            c[y:y+3] = bytes((2, 5, 3))
    if edge < 10:
        c[:48] = bytes([2]*48)
        for y in (3, 7, 11, 15):
            c[y:y+2] = bytes([4, 3])
        c[18:24] = bytes((1, 5, 6, 4, 3, 1))
        c[24:40] = bytes([dark]*16)
        if edge < -3:
            c[25:39] = bytes([mid]*14)
            if 4 <= x%16 < 12:
                c[28:36] = bytes([bright]*8)
                c[28:30] = bytes([15 if bright==14 else 11]*2)
        c[40:48] = bytes((1, 4, 5, dark, mid, bright, bright, 1))
    return bytes(c)


def counter(x):
    k = x%64
    c = bytearray([1]*64)
    c[:8] = bytes((11, 10, 10, 9, 8, 2, 5, 4))
    c[8:26] = bytes([3]*18)
    c[26:30] = bytes((2, 5, 4, 3))
    if 4 <= k < 60:
        c[9:25] = bytes([2]*16)
        c[24:26] = bytes([6, 5])
        if 6 <= k < 58:
            c[10:24] = bytes([8]*14)
            c[10:12] = bytes([9, 9])
            c[14:24] = bytes([2]*10)
            if x < 64:
                if 8 <= k < 34:
                    c[16:23] = bytes((5, 4, 4, 2, 8, 8, 8))
                if 38 <= k < 52:
                    c[14:23] = bytes([12, 13]+[12]*7)
            elif 10 <= k < 52 and k%10 < 8:
                c[15:23] = bytes([4 if k<32 else 3]*8)
                c[15:18] = bytes([5 if k<32 else 8]*3)
    if k < 2:
        c[:30] = bytes([2]*30)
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


def shop_columns(palette, software, world):
    # Offsets are 64-byte aligned. Bits 0, 1 and 2 choose 128 rows,
    # the upper nibble, and original inspection storage respectively.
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

    panels = shopfront()
    front = panels['terminal']
    for name, opening, tint in zip(('arch','door'), world['openings'], ((8,9,10),(12,13,14)), strict=True):
        l, r = (192 + opening[k]//16 for k in ('left','right'))
        if not (16 <= l < r <= 368) or any(opening[k]%16 for k in ('left','right')):
            raise ValueError('opening does not fit the panel grid')
        if opening['top']-opening['bottom'] != 1600:
            raise ValueError('door height changed')
        panels[name] = [portal(x,l,r,tint,front) for x in range(384)]
    mips = {name: list(distant(cols, rgb)) for name, cols in panels.items()}
    near = bank('nearBase', (c for panel in panels.values() for c in panel), 128)
    mip_base = len(pool)
    far = bank('mipBase', (c for panel in mips.values() for c in panel), 64)
    for name, cols in panels.items():
        if len(cols) != 384 or len(mips[name]) != 96:
            raise ValueError('unexpected facing panel width')
        tables[name] = (column_ids((near[c] for c in cols), 1) +
                        column_ids((far[c] for c in mips[name]), mip_base))

    # The inspection renderer already owns the four unfiltered sides.
    plan = world['render_plan']
    if plan['textureBytes'] != 8192 or len(software) != 8192:
        raise ValueError('incompatible inspection storage')
    slots = [slot for pair in plan['elevations'][:2] for slot in pair]
    if len(slots) != 4 or any(slot not in range(4) for slot in slots):
        raise ValueError('invalid inspection slots')
    tables['elevation'] = []
    sides = []
    for slot in slots:
        for x in range(64):
            base = slot//2*4096+x*64
            tables['elevation'].append(base | ((slot&1)<<1) | 4)
            col = bytes((i >> (4*(slot&1))) & 15 for i in software[base:base+64])
            if not all(col):
                raise ValueError('shop side elevations must be opaque')
            sides.append(filter_side(col, rgb))
    tables['elevation'] = column_ids(tables['elevation'], 4)
    side_mip_base = len(pool)
    side_ids = bank('sideMipBase', sides, 64)
    tables['farElevation'] = column_ids((side_ids[c] for c in sides), side_mip_base)

    # The short rail uses a single byte per sample in the hot counter loop.
    rail_base = len(pool)
    rails = {}
    tables['railDetail'] = [rails.setdefault(counter(x), len(rails)) for x in range(128)]
    if any(len(c) != 64 or min(c) < 1 or max(c) > 15 for c in rails):
        raise ValueError('invalid counter column')
    pool.extend(b''.join(rails))
    if len(pool)>65536:
        raise ValueError('wall column offset overflow')
    return tables, pool, dict(mipBase=mip_base, sideMipBase=side_mip_base, railBase=rail_base)
