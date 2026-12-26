"""Indexed elevations for the folded route. Author at half horizontal resolution
so two-texel sampling preserves the silhouettes at gameplay distance.
"""
from PIL import Image, ImageDraw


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


def brick(p, x, y, w, h, dark=3, light=4):
    p.rect(x, y, w, h, dark)
    for j in range(0, h-5, 6):
        for i in range(-5 if j%12 else 0, w, 10):
            left = max(i, 0)
            p.rect(x+left, y+j, min(i+9, w)-left, 5, light)


def window(p, x, y):
    r = p.rect
    r(x, y, 20, 27, 1)
    r(x+1, y+2, 18, 23, 3)
    r(x+1, y+2, 18, 7, 8)
    r(x+1, y+9, 18, 2, 10)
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


def skyline(p):
    r = p.rect
    for y, k in ((0, 4), (31, 5), (53, 6), (82, 7)):
        r(0, y, 192, 128-y, k)
    # Beacon spires and continuous strips of luminous glazing.
    for x in (32, 55):
        r(x+3, 37, 2, 18, 2)
        r(x+13, 37, 2, 18, 2)
        r(x+3, 37, 2, 4, 15)
        r(x+2, 46, 14, 17, 2)
        r(x+2, 48, 14, 6, 11)
        r(x, 57, 18, 45, 1)
        for j in range(59, 99, 12):
            r(x+1, j, 16, 9, 11)
            r(x+1, j+8, 16, 2, 10)
            r(x+8, j, 2, 10, 9)
    # Lattice crane above the construction site.
    r(140, 53, 5, 50, 1)
    for y in range(67, 102, 6):
        r(141, y, 3, 4, 5)
    r(110, 60, 49, 6, 1)
    r(150, 64, 9, 10, 3)
    r(136, 64, 6, 9, 13)
    r(136, 66, 6, 7, 15)
    p.line([(110, 60), (142, 49), (158, 60)], 3, 3)
    r(141, 47, 3, 4, 14)
    r(119, 64, 2, 23, 2)
    r(118, 84, 4, 6, 1)
    r(118, 84, 4, 3, 14)
    # A terrace of silhouettes underneath the crane.
    r(0, 97, 192, 31, 2)
    r(0, 108, 192, 2, 5)
    # The close roof, cables and corrugated sheds are below the skyline.
    r(116, 88, 2, 32, 1)
    r(112, 91, 10, 2, 1)
    r(112, 94, 10, 2, 1)
    r(110, 100, 37, 8, 3)
    r(110, 100, 37, 2, 6)
    for u in range(111, 146, 4):
        r(u, 102, 2, 6, 4)
        r(u, 111, 3, 7, 1)
    r(0, 120, 192, 8, 1)
    for x in (0, 16, 74, 92, 156, 174):
        r(x, 79, 14, 20, 4)
        r(x+2, 75, 8, 4, 4)
        for j in (82, 88):
            r(x+2, j, 8, 3, 5)
        r(x+2, 93, 16, 15, 2)
        r(x+2, 93, 16, 2, 3)
        for u in (3, 8, 13):
            r(x+u, 99, 4, 5, 1)
            r(x+u, 100, 4, 3, 15 if u == 8 else 4)
            r(x+u, 111, 4, 7, 3)


def laundry(p):
    r = p.rect
    r(0, 0, 192, 128, 6)
    r(0, 22, 192, 100, 7)
    for x in (0, 48, 96, 144):
        brick(p, x, 29, 48, 92, 3, 4)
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
        for u, c, h in ((x+4, 14, 39), (x+20, 7, 26), (x+33, 10, 34)):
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


def gate(p, left, right, ink):
    r = p.rect
    w = right-left
    r(left-6, 34, w+12, 94, 1)
    r(left-4, 37, w+8, 8, 4)
    r(left-4, 38, w+8, 2, 6)
    r(left, 45, w, 3, ink)
    for x in (left-4, right+1):
        r(x, 47, 3, 74, 4)
        r(x+1, 48, 1, 72, ink)
        for y in (57, 101, 119):
            r(x, y, 3, 4, 2)


def shelf(p, x):
    r = p.rect
    r(x, 19, 36, 102, 3)
    for y in (35, 65, 95):
        r(x+2, y-25, 32, 25, 1)
        for i, c in enumerate((6, 8, 9, 5, 4, 12, 13, 6)):
            u = x+2+i*4
            r(u, y-20, 3, 20, c)
            r(u, y-18, 3, 3, 7 if c != 9 else 11)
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
    # A trio of face-out titles and a lightbox between the bookcases.
    for x, c in ((77, 8), (90, 12), (103, 5)):
        r(x, 22, 12, 35, c)
        r(x+1, 24, 10, 5, c+2)
        r(x+3, 33, 6, 13, 2)
        r(x+1, 42, 10, 9, 2)
        r(x+2, 53, 8, 2, 7)
    r(75, 69, 42, 38, 8)
    p.stamp(80, 73, DVD, 2, 4, 11)
    r(81, 100, 30, 2, 10)
    return p.columns()


def shopfront(openings=None):
    panels = {'terminal': terminal()}
    for i, (name, portal, paint) in enumerate((('arcade', 'arch', skyline), ('gallery', 'door', laundry))):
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


def service(p):
    r = p.rect
    brick(p, 0, 0, 112, 128, 3, 4)
    for x in (6, 38, 70):
        window(p, x, 12)
    r(0, 47, 112, 10, 1)
    r(0, 47, 112, 3, 6)
    r(0, 51, 112, 2, 5)
    for x in (2, 31, 65, 104):
        r(x, 52, 4, 76, 2)
        r(x+1, 52, 2, 76, 6)
        for y in (62, 106):
            r(x, y, 4, 4, 3)
    for x in (9, 39):
        fan(p, x, 69)
    for y in range(64, 125, 8):
        r(72, y, 29, 5, 2)
        r(72, y, 29, 2, 5)
    sign(p, 76, 77)
    r(0, 119, 112, 9, 1)
    r(0, 119, 112, 2, 6)


def awning(p, start, end, top, step, colors):
    r = p.rect
    for j, x in enumerate(range(start, end, step)):
        c = colors[j%len(colors)]
        r(x, top, step, 29, c)
        r(x, top+2, step, 2, c-1)
        r(x, top+16, step, 3, 2)
        r(x, top+19, step, 3, c-1)
        r(x+1, top+29, step-2, 2, c)
        r(x+1, top+31, step-2, 2, 1)


def cafe(p, x, w):
    r = p.rect
    brick(p, x, 0, w, 32)
    r(x, 27, w, 5, 1)
    r(x, 27, w, 1, 7)
    r(x, 32, w, 96, 1)
    # Hang the sign from a pair of steel brackets, just above the awning.
    r(x+1, 34, w-2, 29, 8)
    r(x+2, 36, w-4, 24, 2)
    p.stamp(x+w//2-15, 38, CAFE, 2, 4, 11)
    if w >= 64:
        for u in (x+5, x+w-16):
            r(u, 46, 9, 9, 7)
            r(u+2, 43, 2, 3, 9)
            r(u+6, 41, 2, 5, 9)
            r(u+9, 47, 2, 5, 7)
            r(u+1, 56, 9, 2, 14)
    awning(p, x, x+w, 63, 4, (14, 7))
    r(x, 94, w, 34, 3)
    for i in range(x+2, x+w-10, 13):
        r(i, 96, 11, 13, 5)
        r(i, 96, 11, 3, 11)
        for j in (101, 105):
            r(i+1, j, 5, 2, 7)
            r(i+7, j, 2, 2, 14)
    # Bowls of noodles and bottles at the pass.
    for i in range(x+2, x+w-12, 14):
        r(i, 111, 9, 3, 15)
        r(i, 114, 9, 2, 7)
        r(i+1, 116, 7, 4, 10)
        r(i+3, 120, 3, 2, 7)
        r(i+10, 109, 3, 13, 13)
        r(i+11, 103, 1, 9, 14)
        r(i+10, 113, 3, 4, 7)
    r(x, 122, w, 3, 7)
    r(x, 125, w, 3, 4)


def seating(p, x, w):
    # A pale slatted terrace with individual pendant lights and bistro tables.
    r = p.rect
    brick(p, x, 0, w, 128, 4, 5)
    for u in range(x+1, x+w-28, 32):
        r(u+3, 35, 24, 59, 2)
        for j in range(38, 89, 7):
            r(u+4, j, 22, 4, 4)
        r(u+14, 25, 2, 29, 1)
        p.pen.polygon([(u+8, 59), (u+14, 49), (u+16, 49), (u+22, 59)], 12)
        r(u+8, 59, 14, 4, 15)
        r(u+10, 60, 10, 4, 11)
        for j in range(5):
            r(u+10-j, 65+j*5, 10+2*j, 4, 6 if j < 3 else 5)
        r(u+9, 83, 6, 8, 7)
        r(u+9, 83, 6, 2, 11)
        r(u+14, 85, 3, 4, 7)
        r(u+18, 80, 4, 11, 13)
        r(u+19, 76, 2, 4, 14)
        r(u+18, 84, 4, 4, 15)
        r(u+5, 91, 20, 6, 2)
        r(u+5, 91, 20, 3, 7)
        r(u+14, 97, 2, 24, 2)
        r(u+9, 121, 12, 3, 3)
        for i in (u, u+21):
            r(i, 101, 9, 6, 8)
            r(i, 101, 9, 2, 11)
            r(i+1, 107, 2, 15, 3)
            r(i+6, 107, 2, 15, 3)
            r(i if i == u else i+7, 85, 2, 17, 8)
    awning(p, x, x+w, 0, 8, (7, 9))
    r(x, 124, w, 4, 2)


def market(p):
    r = p.rect
    r(0, 0, 72, 128, 1)
    for i in range(0, 72, 12):
        for j, c in enumerate((9, 3, 14, 6, 4, 3)):
            r(i+2*j, 0, 2, 128, c)
    r(0, 4, 72, 34, 1)
    r(0, 6, 72, 30, 12)
    r(0, 7, 72, 26, 2)
    for x in (3, 28, 53):
        p.stamp(x+1, 11, HEART, 2, 3, 9)
        p.stamp(x, 9, HEART, 2, 3, 15)
    awning(p, 0, 72, 40, 6, (9, 7, 13, 7))
    r(0, 74, 72, 33, 2)
    for x in (2, 26, 50):
        r(x, 77, 20, 21, 3)
        r(x, 77, 20, 3, 10)
        for j, c in enumerate((13, 9, 6)):
            r(x+2+6*j, 84, 5, 14, c)
            r(x+2+6*j, 86, 5, 3, 7)
    r(0, 98, 72, 3, 7)
    r(0, 102, 72, 2, 13)
    r(0, 123, 72, 5, 2)
    sign(p, 48, 75, False, 15)


def stair(p):
    r = p.rect
    brick(p, 112, 0, 80, 128)
    for x in (116, 140, 164):
        window(p, x, 11)
    for x in range(112, 192, 8):
        r(x, 46, 5, 28, 12)
        r(x, 46, 2, 28, 14)
    r(112, 74, 80, 3, 7)
    for k in range(10):
        x, y = 112+8*k, 79+5*k
        r(x, y, 8, 128-y, 2)
        r(x, y, 8, 3, 7)
        r(x, y+4, 8, 2, 4)
        r(x, y-29, 1, 29, 1)
    p.line([(112, 48), (191, 97)], 1, 4)
    p.line([(112, 46), (191, 95)], 7, 2)
    sign(p, 117, 76, True)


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
    r(x+2, 76, w-4, 3, 11)
    r(x+2, 104, w-4, 3, 9)
    for i in range(x+4, x+w-6, 12):
        r(i, 112, 9, 5, 2)


def marquee(p, reverse=False):
    r = p.rect
    for x in (2, 38, 74):
        shelf(p, x)
        cases(p, x, 36)
    r(0, 34, 112, 60, 1)
    r(2, 36, 108, 56, 8)
    r(3, 38, 106, 52, 10)
    r(4, 40, 104, 48, 1)
    for x in range(6, 108, 6):
        r(x, 42, 3, 3, 15)
        r(x, 83, 3, 3, 15)
    x = 32 if reverse else 15
    p.stamp(x+1, 51, DVD, 4, 5, 9)
    p.stamp(x, 49, DVD, 4, 5, 11)
    sign(p, 8 if reverse else 81, 52, reverse, 15)


def lightbox(p):
    r = p.rect
    for x in (0, 32):
        cases(p, x, 32)
    r(0, 25, 64, 40, 8)
    r(1, 27, 62, 36, 10)
    r(2, 29, 60, 32, 2)
    p.stamp(8, 33, DVD, 3, 4, 11)
    for x in range(0, 64, 4):
        r(x, 0, 2, 25, 4)


def walkway(p):
    r = p.rect
    for x in range(0, 64, 4):
        r(x, 0, 2, 128, (9, 6, 14, 4)[(x//4)%4])
    for y in (40, 80):
        r(0, y, 64, 39, 2)
        r(0, y, 64, 3, 6)
        r(0, y+34, 64, 3, 7)
    for x in (3, 24, 45):
        p.stamp(x+1, 48, HEART, 2, 4, 9)
        p.stamp(x, 46, HEART, 2, 4, 15)
        r(x, 86, 15, 24, 4)
        r(x+1, 88, 13, 8, 6)
        r(x+2, 99, 11, 8, 2)


def shed(p):
    skyline(p)
    r = p.rect
    for x in range(0, 64, 4):
        r(x, 77, 4, 51, 3)
        r(x, 77, 1, 51, 4)
    r(0, 74, 64, 9, 1)
    r(0, 74, 64, 2, 6)
    r(0, 76, 64, 4, 4)
    window(p, 7, 88)
    fan(p, 36, 90)


def cases_wall(p):
    shelf(p, 0)
    shelf(p, 34)
    cases(p, 0, 64)


def sides():
    def strip(paint, start=0):
        p = Panel()
        paint(p)
        p.image = p.image.crop((start, 0, start+64, 128)).resize((64, 64), Image.Resampling.NEAREST)
        return p.columns(1)

    # The room lookup runs from the service landing to rentals, followed
    # by Arcade and Gallery. The renderer handles the right wall winding.
    units = strip(service)
    kitchen = strip(lambda p: cafe(p, 0, 64))
    tables = strip(lambda p: seating(p, 0, 64))
    stalls = strip(walkway)
    glazing = strip(cases_wall)
    shop = strip(lightbox)
    utility = strip(shed)
    drying = strip(laundry, 15)
    return [
        (units, drying), (kitchen, tables), (tables, kitchen),
        (stalls, tables), (stalls, stalls), (shop, glazing),
        (glazing, shop), (utility, strip(skyline, 108)), (drying, utility),
    ]


def facades():
    panels = [Panel() for _ in range(7)]
    service(panels[0])
    cafe(panels[1], 72, 32)
    cafe(panels[2], 88, 104)
    seating(panels[2], 160, 32)
    sign(panels[2], 91, 83, True)
    market(panels[3])
    stair(panels[4])
    marquee(panels[5])
    shelf(panels[6], 78)
    cases(panels[6], 80, 32)
    fronts = [p.columns() for p in panels]
    # Only the end caps carry directions. Mirror their openings on return,
    # keeping the DVD lettering upright and showing the back of the café.
    returns = [cols[::-1] for cols in fronts]
    back = Panel()
    seating(back, 88, 32)
    returns[1] = back.columns()
    back = Panel()
    seating(back, 0, 64)
    window(back, 72, 52)
    fan(back, 72, 90)
    returns[2] = back.columns()
    back = Panel()
    marquee(back, reverse=True)
    cols = back.columns()
    returns[5] = cols[224:] + cols[:224]
    return fronts, returns, sides()
