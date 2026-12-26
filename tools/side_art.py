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

CELLS = (
    'vent',
    'laundry',
    'cafe',
    'diner',
    'stall',
    'dvd',
    'discs',
    'plant',
    'rail',
    'screen',
    'produce',
    'shutter',
    'lockup',
    'lanterns',
    'ice',
    'crate',
    'cold',
    'glass',
    'ticket',
    'flats',
    'hotel',
    'tram',
    'meters',
    'drying',
)
SHEET = Path(__file__).resolve().parents[1] / 'gfx/lava-castle/market/sides.png'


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
    street_props.place(p,*street_props.SIDES.get(name,()))
    return p.columns(1)


def panels(pairs, path=SHEET):
    """Keep both walls upright. The renderer reverses the right winding."""
    with Image.open(path) as sheet:
        if sheet.mode != 'P' or sheet.size != (512, 192):
            raise ValueError('expected 512 × 192 indexed side elevations')
        lo, hi = sheet.getextrema()
        if lo < 1 or hi > 15:
            raise ValueError('side elevations require opaque inks 1–15')

        @lru_cache(None)
        def columns(name):
            i = CELLS.index(name)
            x, y = i % 8 * 64, i // 8 * 64
            tile = sheet.crop((x, y, x + 64, y + 64))
            return finish(tile, name, i)

        return [(columns(left), columns(right)) for left, right in pairs]
