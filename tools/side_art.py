"""Baked Last Copy side elevations, packed in an 8 × 3 indexed sheet."""

from pathlib import Path

from functools import lru_cache

from PIL import Image

if __package__:
    from . import asset_catalog, street_props
else:
    import asset_catalog, street_props

if __package__:
    from .stonework import crt, notice, weather, wires
else:
    from stonework import crt, notice, weather, wires

def finish(tile, name, index):
    if __package__:
        from .shopfront import DVD, HEART, Panel
    else:
        from shopfront import DVD, HEART, Panel
    p = Panel(64, 64)
    # Blender bakes have nine metal stops and two three-stop accent ramps.
    # Reassign broad hot reflections to porcelain, saving cyan for actual tubes.
    inks = bytes((0, 1, 2, 3, 3, 4, 5, 5, 6, 7, 8, 9, 10, 12, 13, 14))
    p.image.frombytes(bytes(inks[i] for i in tile.tobytes()))
    weather(p.image, 0, 64, 300+index)
    if name in ('vent', 'rail', 'plant', 'meters', 'flats', 'drying', 'laundry'):
        wires(p, 0, 4, 64, 8 if name != 'vent' else 14)
    if name in ('plant', 'stall', 'lockup', 'ticket', 'meters'):
        notice(p, 6 if name != 'plant' else 44, 34, 10, 16)
    if name == 'dvd':
        p.rect(10, 20, 44, 17, 2)
        p.stamp(15, 24, DVD, 2, 2, 9)
        p.stamp(14, 22, DVD, 2, 2, 11)
    if name == 'diner':
        p.rect(35, 24, 19, 15, 2)
        p.stamp(37, 25, HEART, 2, 2, 15)
    if name in ('produce', 'stall'):
        p.rect(20, 17, 19, 15, 2)
        p.stamp(22, 18, HEART, 2, 2, 15)
    if name in ('dvd', 'screen', 'produce'):
        crt(p, 42, 36)
    if name in ('cafe', 'diner'):
        p.rect(9, 29 if name == 'cafe' else 17, 16, 2, 15)
        p.rect(29, 46, 18, 2, 7)
        for x in (11, 39):
            p.rect(x, 37, 7, 2, 7)
            p.rect(x+1, 39, 5, 3, 5)
            p.rect(x+2, 42, 3, 1, 6)
            p.rect(x+8, 36, 3, 7, 12)
            p.rect(x+9, 33, 1, 4, 13)
            p.rect(x+8, 38, 3, 2, 6)
            p.rect(x-2, 49, 11, 3, 12)
            for dx in (0, 7):
                p.rect(x+dx, 52, 2, 10, 2)
    if name in ('discs', 'dvd', 'cafe', 'ice'):
        p.rect(7, 46, 13, 1, 11)
        p.rect(31, 46, 8, 1, 7)
    street_props.place(p,*street_props.placements().sides.get(name,()))
    if name == "diner":
        # Narrow amber hatch and two cool stacks on the compact alley wall.
        r = p.rect
        r(2, 25, 60, 39, 2)
        r(4, 27, 54, 18, 12)
        r(4, 27, 54, 4, 14)
        r(12, 28, 30, 2, 15)
        for u in (10, 26):
            r(u, 38, 10, 6, 5)
            r(u, 37, 10, 2, 7)
        r(3, 44, 57, 3, 6)
        for u in (6, 26):
            for v in (49, 57):
                r(u, v, 18, 7, 8)
                r(u, v, 18, 2, 9)
                r(u+6, v+3, 6, 2, 1)
    return p.columns(1)


def panels(pairs, path=None):
    """Keep both walls upright. The renderer reverses the right winding."""
    sides = street_props.catalog()["sides"]
    path = path or Path(__file__).resolve().parents[1] / "gfx/lava-castle" / sides["image"]
    with Image.open(path) as sheet:
        if sheet.mode != 'P' or sheet.size != (512, 192):
            raise ValueError('expected 512 × 192 indexed side elevations')
        lo, hi = sheet.getextrema()
        if lo < 1 or hi > 15:
            raise ValueError('side elevations require opaque inks 1–15')

        @lru_cache(None)
        def columns(name):
            i = sides["cells"].index(name)
            x, y = i % 8 * 64, i // 8 * 64
            tile = sheet.crop((x, y, x + 64, y + 64))
            return finish(tile, name, i)

        return [(columns(left), columns(right)) for left, right in pairs]

def material(name, size=(64, 128), limit=7):
    """Read cartridge ink indices without RGB conversion or transparent holes."""
    return asset_catalog.opaque(f"scenery/{name}.png", size, limit).tobytes()


@lru_cache(None)
def elevation(name):
    if name == "neon":
        # A continuous recessed light strip above a heavy tiled dado.
        # At the 10-tread grade the sampler follows the local wall base.
        source = elevation("concrete")
        strips = []
        for x, column in enumerate(source):
            c = bytearray(column)
            for y in range(50, 128):
                c[y] = max(1, min(c[y], 5))
                if y >= 93:
                    c[y] = 2 if y % 14 < 2 or x % 16 == 0 else 3 + (x//16+y//14)%2
            c[77:93] = bytes([2, 1, 1, 8, 9, 12, 12, 12, 12, 9, 8, 1, 1, 2, 2, 5])
            if 1 <= x % 32 <= 3:
                c[77:93] = bytes([3]*16)
            c[116:120] = bytes([1, 8, 10, 1])
            c[120:] = bytes([2]*8)
            strips.append(bytes(c))
        return strips
    if name == "stockwall":
        wall = asset_catalog.read_cover(asset_catalog.catalog(), (name,))[name]
        pixels = wall.resize((64, 128), Image.Resampling.NEAREST).tobytes()
    else:
        pixels = material(name)
    return [pixels[x::64] for x in range(64)]


def cartridge_sides(area):
    """Travel order, then the two shared roof districts. Right bays wind backwards."""
    runs = {
        "shop": ("glass", "tea", "cafe", "arcade", "street", "stockwall", "stockwall"),
        "market": ("arcade", "canopy", "market", "glass", "canopy", "market", "tea"),
        "street": ("glass", "arcade", "street", "canopy", "street", "tea", "glass"),
    }
    bays = runs[area] + ("roof", "roof")
    panels = [(elevation(name), elevation(bays[(i+1)%7] if i < 7 else name)[::-1])
              for i, name in enumerate(bays)]
    if area == "shop":
        for i, name in ((4, "neon"), (5, "stockwall"), (6, "stockwall")):
            panels[i] = (elevation(name), elevation(name)[::-1])
    return panels


@lru_cache(None)
def _low(columns):
    # Coloured signs and CRTs have separate warm and cool ramps. Use a
    # modal ink in each footprint rather than averaging unrelated indices.
    if any(max(col) > 7 for col in columns):
        def ink(x, y):
            taps = [columns[(x+d)%64][y+k] for d in (0, 0, -1, 1) for k in (0, 1)]
            return max(taps, key=taps.count)
        return [bytes(ink(x, y) for y in range(0, 128, 2)) for x in range(64)]
    # Periodic 1:2:1 across the wall and a two-row box vertically.
    # These bakes have a neutral, monotonically increasing steel ramp.
    return [bytes((sum(c[y]+c[y+1] for c in (columns[x-1], col, col, columns[(x+1)%64]))+4)//8
                  for y in range(0, 128, 2)) for x, col in enumerate(columns)]


def receding(columns):
    return _low(tuple(columns))


def cover_columns(scale, height):
    """Fixed face order shared with StreetCover.hpp, before nibble packing."""
    faces = asset_catalog.read_cover(asset_catalog.catalog())
    columns = []
    for name in ("sedan-long", "sedan-end", "sedan-rear"):
        image = faces[name]
        w = image.width
        # Use the same rectangular window band at every distance.
        # Retain the original lower 50 rows, including the wheels.
        left, right, start, stop = (40,136,62,118) if w==192 else (12,84,23,74)
        glass = image.crop((start,0,stop,30)).resize(
            ((right-left)//scale, height*3//8), Image.Resampling.NEAREST)
        face = image.resize((w//scale,height), Image.Resampling.NEAREST)
        for x in range(face.width):
            column = bytearray()
            u = x - left//scale
            cabin = 0 <= u < glass.width
            for y in range(height):
                if y < glass.height:
                    if not cabin:
                        ink = 9
                    elif y < height//16 or u==0 or u==glass.width-1:
                        ink = 10
                    else:
                        ink = glass.getpixel((u,y))
                else:
                    ink = face.getpixel((x,y))
                column.append(ink or 1)
            columns.append(bytes(column))

    for name in ("counter-front", "counter-end"):
        image = faces[name]
        face = image.resize((image.width//scale, height), Image.Resampling.NEAREST)
        pixels = face.tobytes()
        columns.extend(pixels[x::face.width] for x in range(face.width))
    return columns


def cover_ink(compact):
    if compact:
        from . import reduction
        spec = reduction.policy()["cover"]
        columns = cover_columns(spec["width_divisor"], spec["rows"])
        return reduction.pack_columns(columns, spec["rows"])
    return b"".join(cover_columns(1, 64))


def box_ink(compact, material):
    from . import reduction
    faces = asset_catalog.read_cover(asset_catalog.catalog())
    columns = []
    spec = reduction.policy()["cover"]
    for face in ("front", "end"):
        image = faces[f"{material}-{face}"]
        if compact:
            size = image.width // spec["box_width_divisor"], spec["rows"]
            image = image.resize(size, Image.Resampling.NEAREST)
        pixels = image.tobytes()
        columns.extend(pixels[x::image.width] for x in range(image.width))
    return reduction.pack_columns(columns, spec["rows"]) if compact else b"".join(columns)


def counter_top(compact, name="counter-top"):
    top = asset_catalog.read_cover(asset_catalog.catalog())[name]
    if compact:
        from . import reduction
        size = reduction.policy()["cover"]["top_size"]
        pixels = top.resize((size, size), Image.Resampling.NEAREST).tobytes()
        # Row-major XY lookup. Pack horizontal neighbors together.
        return reduction.pack_columns((pixels[::2], pixels[1::2]), len(pixels)//2)
    return top.tobytes()
