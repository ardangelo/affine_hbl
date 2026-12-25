"""Doorway trial. Draw opaque indexed panels and share repeated columns."""
from functools import lru_cache
from pathlib import Path
import sys

sys.path.insert(0, str(Path.cwd()))
from tools import generate_demo_assets as assets

OUT = Path('build/wall-detail/atlas/game/generated/demo_assets.gen.hpp')


def cabinet(x):
    """One six-unit bay. Four rows of cases above a pair of rental terminals."""
    col = bytearray([1]*128)

    def band(y, end, ink):
        col[y:end] = bytes([ink])*(end-y)

    x %= 96
    # Recessed light box, top lip and pull-down handles.
    band(0, 4, 3)
    band(5, 13, 8 if 6 <= x < 90 else 3)
    if 8 <= x < 88:
        band(6, 9, 10)
        band(9, 11, 9)
    band(13, 15, 5)
    for row, y in enumerate((16, 36, 56, 76)):
        band(y, y+3, 2)
        # Pair texels on the spines so a two-texel step preserves the gap.
        i = (x + (0, 12, 6, 18)[row]) % 48
        n = i//6
        base, label, shine = ((3, 6, 4), (8, 10, 9), (4, 7, 5), (2, 13, 4),
                              (12, 14, 13), (4, 6, 5), (3, 5, 4), (2, 7, 3))[n]
        start = y+(2, 0, 0, 3, 1, 0, 2, 1)[n]
        if i%6 < 4:
            # Narrow bevels carry the fine detail. Keep their contrast below
            # the two-texel spine separators to limit shimmer on lateral moves.
            band(start, y+15, shine if i%6 == 0 else base)
            band(start+2, start+4, label)
            if i%6 != 0:
                band(start+5, y+10, shine)
            band(y+12, y+14, shine)
        band(y+15, y+16, 3)
        band(y+16, y+18, 6)
        band(y+18, y+19, 4)
        if 18 <= x%48 < 30:
            band(y+15, y+19, 2)
            band(y+16, y+18, 9 if 20 <= x%48 < 28 else 4)

    # Brushed metal return slots. Deep inset, contrasting indicator lights,
    # receipt bezel and cooling fins in the toe kick.
    k = x%48
    band(96, 122, 3)
    if 2 <= k < 46:
        band(97, 120, 4)
        band(97, 99, 5)
    if 4 <= k < 44:
        band(100, 118, 2)
        band(117, 119, 6)
    if 6 <= k < 42:
        band(101, 117, 8)
        band(102, 105, 10)
        band(105, 106, 9)
        band(107, 116, 3)
        if 12 <= k < 30:
            band(108, 114, 1)
            band(109, 111, 5)
            band(114, 115, 4)
        if 31 <= k < 36:
            band(109, 113, 13)
            band(109, 111, 14)
    if k%6 < 4:
        band(123, 126, 3)
    if x < 4 or x >= 92:
        band(0, 122, (2, 4, 5, 2, 1, 2, 3, 3)[x-92 if x>=92 else x+4])
        if x in (93,94):
            band(6, 12, 9)
            band(97, 103, 9)
    return bytes(col)


def portal(x, left, right, tint):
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
        return cabinet(x)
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
            if k%12 < 8:
                c[14:24] = bytes([1]*10)
                c[15:23] = bytes([4 if k<40 else 12]*8)
                c[15:18] = bytes([6 if k<40 else 13]*3)
                if k%12 == 1:
                    c[18:23] = bytes([5 if k<40 else 13]*5)
    if k < 2:
        c[:30] = bytes([2]*30)
    return bytes(c)


def pack(offsets, data, palette, world):
    # Store the row count in bit zero of each aligned column offset.
    tables, placed = {}, {}
    pool = bytearray()

    def store(col):
        if col in placed:
            return placed[col]
        if len(col) not in (64, 128) or not 1 <= min(col) <= max(col) <= 15:
            raise ValueError('invalid wall stripe')
        placed[col] = len(pool) | int(len(col)==128)
        pool.extend(col)
        return placed[col]

    rgb = [tuple((v>>s)&31 for s in (0,5,10)) for v in palette[:16]]

    @lru_cache(None)
    def mean(a,b,c,d):
        sums = tuple(map(sum, zip(rgb[a],rgb[b],rgb[c],rgb[d])))
        return min(range(1,16), key=lambda i: sum((4*v-s)**2 for v,s in zip(rgb[i],sums)))

    panels = {'terminal': [cabinet(x) for x in range(384)]}
    for name, opening, tint in zip(('arch','door'), world['openings'], ((8,9,10),(12,13,14)), strict=True):
        l, r = (192 + opening[k]//16 for k in ('left','right'))
        if not (16 <= l < r <= 368) or any(opening[k]%16 for k in ('left','right')):
            raise ValueError('opening does not fit the panel grid')
        if opening['top']-opening['bottom'] != 1600:
            raise ValueError('door height changed')
        panels[name] = [portal(x,l,r,tint) for x in range(384)]
    for name, cols in panels.items():
        tables[name] = list(map(store, cols))
    print('Full size', len(placed), 'unique stripes')
    for name, cols in panels.items():
        for a,b in zip(cols[::2],cols[1::2]):
            tables[name].append(store(bytes(mean(a[i],a[i+1],b[i],b[i+1]) for i in range(0,128,2))))
    print('With filtered mip', len(pool), 'bytes')
    tables['railDetail'] = [store(counter(x)) for x in range(128)]
    for name in ('elevation', 'farElevation'):
        tables[name] = [store(data[i:i+64]) for i in offsets[name]]
    if len(pool)>65536:
        raise ValueError('wall column offset overflow')
    for col, addr in placed.items():
        assert pool[addr&~1:(addr&~1)+len(col)] == col
    return tables, pool


if __name__ == '__main__':
    world, data = assets.compile_level(assets.ROOT/'maps/doorway.json', assets.ASSET_MAP)
    faces, specs, colors = assets.artwork()
    tiles, _ = assets.compose(faces, specs)
    banks, tilemap = assets.allocate_banks(tiles, data['tilemap'], world)
    assets.allocate_portal_tiles(world, banks, tilemap, faces)
    OUT.parent.mkdir(parents=True,exist_ok=True)
    assets.write_header(banks,tilemap,colors,*assets.load_obj_assets(data),faces,world,OUT,wall_pack=pack)
