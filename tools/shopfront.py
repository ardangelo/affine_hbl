"""Indexed elevations for the folded route. Author at half horizontal resolution
so two-texel sampling preserves the silhouettes at gameplay distance.
"""
from PIL import Image, ImageDraw

if __package__:
    from . import street_props, side_art
else:
    import street_props, side_art

if __package__:
    from .stonework import conduit, notice, weather, wires
else:
    from stonework import conduit, notice, weather, wires


class Panel:
    def __init__(self, width=192, height=128, ink=2):
        self.image = Image.new('L', (width, height), ink)
        self.pen = ImageDraw.Draw(self.image)

    def rect(self, x, y, w, h, color):
        self.pen.rectangle((x, y, x+w-1, y+h-1), color)

    def line(self, points, color, width=1):
        self.pen.line(points, color, width)

    def stamp(self, x, y, motif, sx, sy, color):
        for row, pattern in enumerate(motif.split('/')):
            for col, pixel in enumerate(pattern):
                if pixel != '.':
                    self.rect(x+col*sx, y+row*sy, sx, sy, color)

    def columns(self, scale=2):
        w, h = self.image.size
        pixels = self.image.transpose(Image.Transpose.TRANSPOSE).tobytes()
        return [pixels[i:i+h] for i in range(0, w*h, h) for _ in range(scale)]


DVD = '###...#...#.###../#.##..#...#.#.##./#..#..#...#.#..#./#..#...#.#..#..#./#.##...#.#..#.##./###.....#...###..'
CAFE = '.##..#..###.###/#...#.#.#...#../#...###.##..##./#...#.#.#...#../.##.#.#.#...###'
HEART = '.##.##./#..#..#/#.....#/.#...#./..#.#../...#...'
ARROW = '...#.../....#../######./#######/######./....#../...#...'


def plaster(p, x, y, w, h, base=4):
    r = p.rect
    r(x, y, w, h, base)
    for i in range(x+7, x+w-9, 39):
        r(i, y, 1, h, base-1)
        r(i+1, y, 1, h, base+1)
        for j in range(y+15, y+h-5, 33):
            r(i+4, j, 2, 2, base-2)
            r(i+4, j+2, 2, 1, base+1)


def window(p, x, y):
    r = p.rect
    r(x, y, 20, 27, 1)
    r(x+1, y+2, 18, 23, 3)
    r(x+1, y+2, 18, 7, 8)
    r(x+1, y+9, 18, 2, 5)
    r(x+1, y+12, 9, 3, 4)
    r(x+9, y, 2, 26, 2)
    r(x, y+15, 20, 2, 2)
    r(x-1, y+26, 22, 4, 2)
    r(x-1, y+26, 22, 1, 6)


def fan(p, x, y):
    r = p.rect
    r(x-1, y, 25, 27, 1)
    r(x, y, 23, 24, 5)
    r(x, y, 23, 2, 7)
    r(x+1, y+2, 21, 19, 6)
    for j in range(6, 19, 4):
        r(x+15, y+j, 6, 2, 3)
    r(x+17, y+3, 4, 2, 12)
    p.pen.ellipse((x+2, y+3, x+12, y+20), 2)
    for j in range(6, 19, 3):
        r(x+4, y+j, 7, 1, 4)
    r(x+6, y+10, 3, 4, 6)


def parapet(p):
    """Metal coping on a low wall with corrugated panels and a cable tray."""
    r = p.rect
    r(0, 0, 192, 128, 2)
    r(0, 60, 192, 5, 6)
    r(0, 65, 192, 9, 4)
    r(0, 74, 192, 8, 1)
    for x in range(0,192,32):
        r(x+1, 84, 30, 31, 3)
        for u in range(x+3,x+29,4):
            r(u, 84, 2, 30, 4)
        r(x+1, 93, 30, 3, 2)
        r(x+1, 94, 30, 1, 5)
        r(x, 116, 32, 4, 1)
        r(x, 116, 32, 1, 5)
        r(x, 70, 2, 46, 2)
        r(x, 70, 2, 3, 5)
        r(x+2, 84, 3, 3, 6)
    for x in (12, 140):
        r(x, 88, 12, 14, 1)
        r(x+2, 90, 8, 5, 13)
        r(x+2, 90, 8, 3, 15)
        r(x+2, 98, 8, 1, 5)


    # Overlapping sheet edges and rust from the copings.
    for x in range(0, 192, 32):
        r(x+19, 65, 10, 4, 12)
        r(x+25, 68, 2, 6, 12)
        r(x+20, 85, 1, 29, 5)
        r(x+21, 85, 2, 29, 2)
        r(x+22, 85, 1, 6, 12)
        r(x+26, 110, 4, 4, 12)
    weather(p.image, 0, 192, 74, 32)
    r(0, 0, 192, 60, 2)


def laundry(p):
    r = p.rect
    r(0, 0, 192, 128, 3)
    r(0, 22, 192, 100, 4)
    for x in (0, 48, 96, 144):
        plaster(p, x, 29, 48, 92)
        r(x, 24, 48, 6, 2)
        r(x, 24, 48, 2, 5)
        window(p, x+4, 37)
        window(p, x+4, 79)
        r(x+40, 24, 4, 97, 2)
        r(x+40, 24, 1, 97, 6)
        r(x+40, 80, 4, 5, 5)
        r(x, 119, 48, 9, 2)
    for x in (24, 120):
        for u in (x, x+49):
            r(u, 39, 2, 88, 1)
            r(u, 40, 1, 79, 5)
        r(x, 68, 51, 3, 1)
        for u, c, h in ((x+4, 13, 39), (x+20, 6, 26), (x+33, 5, 34)):
            r(u, 71, 12, h, 2)
            r(u, 71, 11, h-3, c)
            r(u+8, 71, 1, h-5, c-1)
            r(u+1, 68, 1, 7, 5)
            r(u+9, 68, 1, 7, 5)
            r(u, 70, 11, 2, 6)
            r(u, 64+h, 11, 2, 7)
        # Sleeves and a dark patch at the collar make the short shirt read.
        r(x+18, 72, 16, 9, 7)
        r(x+23, 71, 5, 4, 4)
        r(x+23, 75, 5, 2, 6)


    # Two mirrored bays share the same stained render and clipped cables.
    for x in (0, 96):
        conduit(p, x+87, 30, 98)
        r(x+53, 39, 8, 7, 14)
        r(x+53, 46, 8, 2, 6)
    for x in (0, 48, 96, 144):
        weather(p.image, x+26, 11, 23)
    r(0, 0, 192, 24, 3)


def gate(p, left, right, ink):
    r = p.rect
    w = right-left
    if ink == 10:
        # The frame rises clear of the parapet. Boxed electrical piers
        # on each side carry the cross rail above the open passage.
        for x in (left-15, right+6):
            r(x, 34, 9, 94, 1)
            r(x+1, 36, 7, 80, 4)
            r(x+2, 37, 1, 78, 5)
            r(x+1, 38, 7, 2, 7)
            r(x+1, 44, 7, 11, 2)
            for y in range(45,54,3):
                r(x+2, y, 5, 1, 5)
            r(x+1, 64, 7, 10, 1)
            r(x+2, 65, 5, 6, 9)
            r(x+2, 65, 5, 3, 11)
            r(x+1, 92, 7, 3, 2)
    r(left-6, 34, w+12, 94, 1)
    r(left-4, 37, w+8, 8, 4)
    r(left-4, 38, w+8, 2, 6)
    r(left, 45, w, 3, ink)
    for x in (left-4, right+1):
        r(x, 47, 3, 74, 4)
        r(x+1, 48, 1, 72, 5)
        r(x+1, 48, 1, 16, ink)
        r(x+1, 106, 1, 11, ink)
        for y in (57, 101, 119):
            r(x, y, 3, 4, 2)


def shelf(p, x):
    r = p.rect
    r(x, 19, 36, 102, 3)
    for y in (35, 65, 95):
        r(x+2, y-25, 32, 25, 1)
        for i, c in enumerate((4, 8, 5, 3, 4, 12, 5, 6)):
            u = x+2+i*4
            height = 13 + (i*7+y//10)%9
            if i == 5:
                for k in range(3):
                    r(u-4, y-4*k-4, 7, 3, (5, 8, 12)[k])
                continue
            r(u, y-height, 3, height, c)
            r(u, y-height+2, 3, 2, 6)
            r(u, y-6, 3, 2, 2)
        r(x, y, 36, 4, 4)
        r(x, y, 36, 1, 7)
    r(x+1, 100, 34, 18, 4)
    r(x+13, 104, 10, 4, 1)


def terminal():
    p = Panel(ink=1)
    r = p.rect
    for x in (0, 36, 122, 156):
        shelf(p, x)
        r(x+2, 5, 32, 5, 8)
        r(x+4, 5, 28, 2, 11)
    r(70, 0, 52, 128, 2)
    r(73, 15, 46, 103, 4)
    r(74, 17, 44, 100, 1)
    # Recessed public passage through the back of rentals. Keep the
    # lit jambs just outside the walkable four-unit opening.
    r(80,44,32,84,1)
    for x in (76,112):
        r(x,44,4,84,8)
        r(x+1,47,2,78,10)
    r(75,42,42,9,9)
    r(78,44,36,3,11)
    # A recessed alcove, its bright floor tapering into the hall.
    for i in range(6):
        r(81+2*i,113-3*i,30-4*i,3,4 if i%2 else 5)
        for x in (80+2*i,110-2*i):
            r(x,53+i*3,2,59-6*i,3 if i%2 else 5)
            r(x,72+i*2,2,14-i,8)
    r(91,71,10,2,10)
    for y in (55,):
        for x in range(4):
            for u in (88+x*2,102-x*2):
                r(u,y+9-3*x,2,10,11)
    r(80,119,32,2,9)
    r(80,124,32,4,5)
    return p.columns()


def shopfront(openings=None):
    panels = {'terminal': terminal()}
    for i, (name, portal, paint) in enumerate((('arcade', 'arch', parapet), ('gallery', 'door', laundry))):
        p = Panel()
        paint(p)
        panels[name] = p.columns()
        left, right = (80, 112) if openings is None else (
            96+openings[i]['left']//32, 96+openings[i]['right']//32)
        gate(p, left, right, (10, 14)[i])
        panels[portal] = p.columns()
    return panels


def sign(p, x, y, left=False, color=11):
    r = p.rect
    r(x, y, 22, 24, 1)
    r(x+1, y+2, 20, 20, color-2)
    r(x+2, y+3, 18, 18, 2)
    glyph = '/'.join(row[::-1] for row in ARROW.split('/')) if left else ARROW
    p.stamp(x+4, y+5, glyph, 2, 2, color)


def cases(p, x, w):
    r = p.rect
    r(x, 73, w, 55, 1)
    r(x+1, 75, w-2, 49, 3)
    r(x+1, 76, w-2, 29, 8)
    r(x+1, 80, w-2, 23, 2)
    for i in range(x+3, x+w-6, 7):
        c = (5, 9, 12, 8)[i%4]
        r(i, 86, 6, 16, c)
        r(i, 88, 6, 3, 7)
        r(i+2, 93, 2, 6, 1)
    r(x+2, 76, w-4, 2, 6)
    r(x+3, 76, 11, 2, 11)
    p.line([(x+6,102), (x+15,82)], 5, 2)
    r(x+2, 104, w-4, 2, 6)
    for i in range(x+4, x+w-6, 12):
        r(i, 112, 9, 5, 2)


def marquee(p, reverse=False):
    r = p.rect
    for x in (2, 38, 74):
        shelf(p, x)
        cases(p, x, 36)
    # A shallow illuminated sign above the shelves. Preserve the glass below.
    r(0, 24, 112, 51, 1)
    r(1, 25, 110, 47, 4)
    r(2, 27, 108, 42, 8)
    r(3, 29, 106, 38, 2)
    r(5, 29, 39, 2, 10)
    r(78, 29, 19, 2, 7)
    weather(p.image, 0, 112, 52, 36)
    x = 32 if reverse else 15
    p.stamp(x+1, 36, DVD, 4, 5, 8)
    p.stamp(x, 34, DVD, 4, 5, 11)
    sign(p, 8 if reverse else 81, 35, reverse, 15)


def rental():
    """The compact pack retains this landmark verbatim."""
    panel = Panel()
    marquee(panel)
    street_props.place(panel, *street_props.placements().faces["shop"].get(5, ()))
    return panel.columns()


def facades(boxes, district="shop"):
    """Align a flat shutter and its wayfinding plate with each real opening."""
    finishes = {
        "shop": ("metal", "timber", "timber", "metal", "concrete", "metal", "timber"),
        "market": ("metal", "timber", "metal", "timber", "metal", "concrete", "metal"),
        "street": ("metal", "timber", "concrete", "metal", "timber", "metal", "concrete"),
    }
    fronts, backs = [], []
    for i, box in enumerate(boxes):
        # Coordinates are Q8. The elevation spans 24 units at eight pixels/unit.
        x, end = (96 + box[key] // 32 for key in ("x0", "x1"))
        if not 0 <= x < end <= 192:
            raise ValueError("partition outside the elevation")
        p = Panel()
        r = p.rect
        # Align the boards with the edge of each bay.
        name = finishes[district][i]
        if name == "timber":
            spacing = (10, 12, 8)[i % 3]
            r(0, 0, 192, 128, 3)
            for y in range(4, 122, spacing):
                r(0, y, 192, 1, 5)
                r(0, y+spacing-2, 192, 2, 2)
        else:
            tile = side_art.elevation(name)
            sheet = Image.frombytes("L", (128, 64), b"".join(tile)).transpose(Image.Transpose.TRANSPOSE)
            for col in range(x%64-64, 192, 64):
                p.image.paste(sheet, (col, 0))
        r(0, 44, 192, 12, 2)
        r(0, 44, 192, 3, 5)
        r(0, 56, 192, 4, 1)
        for post in [*range(x, end-18, 40), end-4]:
            r(post, 0, 4, 128, 1)
            r(post+1, 0, 2, 124, 4)
        r(0, 122, 192, 6, 1)
        r(0, 122, 192, 1, 5)
        if x == 0 or end == 192:
            sign(p, x+4 if end == 192 else end-26, 77, end == 192)
        columns = p.columns()
        fronts.append(columns)
        backs.append(columns[::-1])
    return fronts, backs
