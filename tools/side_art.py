"""Baked Last Copy side elevations, packed in an 8 × 3 indexed sheet."""

from pathlib import Path

from functools import lru_cache

from PIL import Image

if __package__:
    from . import street_props
else:
    import street_props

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
    path = Path(__file__).resolve().parents[1] / "gfx/lava-castle/scenery" / (name+".png")
    with Image.open(path) as image:
        if (image.mode != "P" or image.size != size or image.getextrema()[0] < 1
                or image.getextrema()[1] > limit or "transparency" in image.info):
            raise ValueError(f"{name}: expected opaque {size} material with inks 1–{limit}")
        return image.tobytes()


@lru_cache(None)
def elevation(name):
    pixels = material(name)
    return [pixels[x::64] for x in range(64)]


def cartridge_sides(area):
    """Travel order, then the two shared roof districts. Right bays wind backwards."""
    runs = {
        "shop": ("glass", "tea", "cafe", "arcade", "street", "glass", "tea"),
        "market": ("arcade", "canopy", "market", "glass", "canopy", "market", "tea"),
        "street": ("glass", "arcade", "street", "canopy", "street", "tea", "glass"),
    }
    bays = runs[area] + ("roof", "roof")
    return [(elevation(name), elevation(bays[(i+1)%7] if i<7 else name)[::-1])
            for i,name in enumerate(bays)]


@lru_cache(None)
def _low(columns):
    # Periodic 1:2:1 across the wall and a two-row box vertically.
    # These bakes have a neutral, monotonically increasing steel ramp.
    return [bytes((sum(c[y]+c[y+1] for c in (columns[x-1], col, col, columns[(x+1)%64]))+4)//8
                  for y in range(0, 128, 2)) for x, col in enumerate(columns)]


def receding(columns):
    return _low(tuple(columns))


def street_cover(compact):
    """Column-major cover textures. Zero denotes sky around the car."""
    root = Path(__file__).resolve().parents[1] / "gfx/lava-castle/scenery"
    scale = 1
    if compact:
        from . import reduction
        scale = reduction.policy()["street_cover_scale"]
    columns, heights = bytearray(), bytearray()
    for name, w in (("sedan-long",192), ("sedan-end",96), ("sedan-rear",96)):
        with Image.open(root/(name+".png")) as image:
            if image.mode != "P" or image.size != (w,80) or image.getextrema()[1]>15:
                raise ValueError("invalid indexed cover image "+name)
            # Use the same rectangular window band at every distance.
            # Retain the original lower 50 rows, including the wheels.
            left, right, start, stop = (40,136,62,118) if w==192 else (12,84,23,74)
            height = 32 if compact else 64
            glass = image.crop((start,0,stop,30)).resize(
                ((right-left)//scale, height*3//8), Image.Resampling.NEAREST)
            face = image.resize((w//scale,height), Image.Resampling.NEAREST)
            for x in range(face.width):
                u = x - left//scale
                cabin = 0 <= u < glass.width
                heights.extend([0 if cabin else 40]*scale)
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
                    columns.append(ink or 1)
    return columns, heights[::4]
