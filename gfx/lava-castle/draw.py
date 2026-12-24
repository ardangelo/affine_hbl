"""Lava Castle. Draw at native pixel size, with no antialiasing or resampling."""
from pathlib import Path

from PIL import Image, ImageDraw, ImageOps

OUT = Path(__file__).parent
COLORS = [
    "000000", "151222", "2b2439", "463c53", "6e6179", "9d8fa0", "d6c5ad",
    "56192b", "962236", "d73724", "ff691c", "ffb52e", "fff397",
    "673632", "b26236", "eda851",
]
PALETTE = list(bytes.fromhex("".join(COLORS)))


def blank(n=32, color=1):
    im = Image.new("P", (n, n), color)
    im.putpalette(PALETTE)
    return im


def remap(im, changes):
    result = im.point([changes.get(i, i) for i in range(256)])
    result.putpalette(PALETTE)
    return result


def line(d, color, *points):
    d.line(points, color)


def box(d, color, x, y, r, b):
    d.rectangle((x, y, r, b), color)


def poly(d, color, *points):
    d.polygon(points, color)


def stamp(d, x, y, pattern):
    for v, row in enumerate(pattern.split()):
        for u, c in enumerate(row):
            if c != ".":
                d.point((x + u, y + v), int(c, 16))


def mirror(im):
    half = im.width // 2
    im.paste(ImageOps.mirror(im.crop((0, 0, half, im.height))), (half, 0))


def bevel(d, x, y, r, b, face=3, lit=4, shadow=2, cut=1):
    """Worn octagonal slab."""
    a = cut
    poly(d, face, x+a, y, r-a, y, r, y+a, r, b-a, r-a, b, x+a, b, x, b-a, x, y+a)
    line(d, lit, x, b-a-1, x, y+a, x+a, y, r-a, y)
    line(d, shadow, x+1, b-a+1, x+a, b, r-a, b, r, b-a, r, y+a)


def stud(d, x, y):
    stamp(d, x, y, """
        .111.
        1ffe1
        1eed1
        1dd1.
        .11..
    """)


def courses(d):
    for v, (shift, span) in enumerate(((5, 16), (-3, 12), (8, 18), (2, 14))):
        y = v*8
        for left in (shift - 32, shift):
            bevel(d, left, y, left+span-2, y+6, 3, 4, 2)
            bevel(d, left+span, y, left+30, y+6, 3, 4, 2)
            line(d, 2, left+1, y+5, left+4, y+5, left+6, y+4)
            line(d, 4, left+span+4, y+1, left+span+8, y+1)


def barbican():
    im = blank()
    d = ImageDraw.Draw(im)
    courses(d)
    # Flanking limestone buttresses and a deep lancet recess.
    poly(d, 1, 0, 8, 10, 8, 15, 3, 16, 3, 16, 28, 0, 28)
    poly(d, 2, 0, 10, 9, 10, 15, 5, 16, 5, 16, 26, 0, 26)
    line(d, 4, 6, 26, 6, 13, 10, 7, 15, 2)
    line(d, 5, 7, 26, 7, 13, 11, 7, 15, 3)
    line(d, 3, 8, 26, 8, 13, 11, 9, 15, 5)
    line(d, 1, 9, 25, 9, 15, 11, 11, 15, 7)
    line(d, 1, 0, 22, 4, 22)
    line(d, 4, 0, 23, 4, 23)
    for y in [4, 14, 24]:
        bevel(d, 1, y, 5, y+8, 4, 5, 2)
        line(d, 3, 3, y+2, 3, y+6)
    for y in (0, 26):
        box(d, 1, 0, y, 15, y+4)
        box(d, 3, 0, y+1, 15, y+3)
        line(d, 5, 0, y+1, 15, y+1)
        line(d, 4, 0, y+2, 11, y+2)
        bevel(d, 0, y, 7, y+4, 4, 5, 2)
        line(d, 6, 1, y, 3, y)
    mirror(im)
    # Fire drop cut into the centre stone.
    stamp(d, 11, 8, """
        ....d....
        ...dfe...
        ..dfe1d..
        ..de91d..
        .de991ed.
        .de9a9ed.
        de99b91ed
        de9ab991d
        d9abbaa91
        d9abcb991
        .d9ab991.
        ..d9911..
        ...d11...
        ...ee1...
        ....d....
    """)
    line(d, 2, 4, 14, 3, 16, 4, 17)
    line(d, 2, 25, 27, 23, 28, 24, 29)
    line(d, 2, 27, 7, 29, 9, 28, 11)
    return remap(im, {6:5, 13:2, 14:3, 15:4, 12:11})


def standard():
    im = blank()
    d = ImageDraw.Draw(im)
    courses(d)
    # Pointed and torn ends on the two sides of the pennant.
    poly(d, 1, 5, 4, 27, 4, 27, 24, 22, 26, 22, 24, 16, 31, 12, 26, 10, 27, 6, 24)
    poly(d, 7, 6, 4, 25, 4, 25, 22, 21, 25, 21, 22, 16, 29, 10, 23, 10, 25, 6, 22)
    poly(d, 8, 8, 5, 22, 5, 21, 20, 16, 26, 12, 22, 10, 12, 9, 20, 8, 21)
    line(d, 9, 10, 6, 12, 6, 12, 12)
    line(d, 9, 13, 17, 13, 20, 15, 23)
    line(d, 13, 22, 7, 22, 20)
    line(d, 14, 7, 6, 7, 20, 9, 22)
    line(d, 15, 7, 7, 7, 13)
    line(d, 14, 24, 7, 24, 21, 23, 22)
    line(d, 14, 13, 23, 16, 26, 19, 23)
    box(d, 1, 3, 2, 28, 5)
    line(d, 15, 3, 2, 28, 2)
    line(d, 14, 3, 3, 28, 3)
    for x in (1, 26):
        stud(d, x, 1)
    for x in (7, 13, 21):
        box(d, 7, x, 1, x+3, 5)
        box(d, 9, x+1, 1, x+2, 4)
    stamp(d, 11, 7, """
        .....f.....
        ....ff.....
        ...fff..f..
        ...ffff.f..
        .f.fffff.f.
        .fffffffff.
        .fff8fffff.
        fff888fffff
        fff8888ffff
        .fff888fff.
        .ffff88fff.
        ..fffffff..
        ...fffff...
        .....f.....
        .....f.....
    """)
    return remap(im, {13:7, 14:9})


def lock():
    im = blank()
    d = ImageDraw.Draw(im)
    # Forged gate with diagonal braces, teeth and the padlock.
    for x in range(0, 32, 8):
        bevel(d, x, 0, x+6, 27, 2, 3, 1)
        line(d, 3, x+2, 1, x+2, 8)
        poly(d, 4, x, 23, x+6, 23, x+3, 31)
        poly(d, 2, x+3, 24, x+6, 24, x+3, 31)
    for y in (0, 19):
        bevel(d, 0, y, 31, y+5, 3, 4, 1)
        for x in (1, 13, 25):
            stud(d, x, y)
    for y0, y1 in ((4, 19), (19, 4)):
        for j, c in enumerate((1, 4, 3, 3, 2, 1)):
            line(d, c, 0, y0+j, 31, y1+j)
    d.rounded_rectangle((10, 3, 21, 14), 4, 1)
    d.rounded_rectangle((11, 4, 20, 14), 3, 5)
    d.rounded_rectangle((12, 5, 19, 14), 2, 3)
    d.rounded_rectangle((14, 7, 17, 14), 1, 1)
    bevel(d, 8, 10, 23, 23, 13, 1, 1, 3)
    bevel(d, 9, 11, 22, 22, 14, 15, 13, 2)
    line(d, 15, 11, 12, 12, 12)
    line(d, 13, 17, 20, 20, 20, 21, 19)
    stamp(d, 13, 13, """
        .1111.
        111111
        111111
        .1111.
        ..11..
        .1111.
        .1111.
        .ffff.
    """)
    return im


def gears():
    im = blank()
    d = ImageDraw.Draw(im)
    # A heavy double link on the left, gear train to the right.
    for x in [2, 11, 20, 29]:
        box(d, 2, x, 0, x+5, 31)
        line(d, 3, x+1, 0, x+1, 31)
    for y in (-6, 10, 26):
        d.rounded_rectangle((0, y, 9, y+13), 4, 1)
        d.rounded_rectangle((1, y+1, 8, y+12), 3, 4)
        d.rounded_rectangle((3, y+3, 6, y+10), 2, 1)
        line(d, 5, 1, y+4, 1, y+8)
        line(d, 3, 3, y+12, 6, y+12, 8, y+10, 8, y+7)
        bevel(d, 3, y-5, 6, y+4, 4, 5, 2)
    stamp(d, 10, 5, """
        ........1111........
        ........effd........
        ...1e1..eeed..1e1...
        ..1efe1eeeed11eed1..
        ..1feeeeeeeeeeeed1..
        ...1eeefffffeeedd...
        ....eeffddddeedd....
        ...eeffdd11ddeedd...
        .11effdd1ee1ddeed11.
        1feefdd1effd1deeeed1
        1eeefdd1eeed1deeeed1
        .11efedd1dd1ddee111.
        ...deeeddddddeedd...
        ....deeeeeeeeed1....
        ...1eeeeddddeeed1...
        ..1eeeedeeeddeeed1..
        ..1eed11eeed11edd1..
        ...1d1..eeed..1d1...
        ........eeed........
        ........1111........
    """)
    for y in [0, 28]:
        bevel(d, 11, y, 31, y+3, 4, 5, 2)
    return im


def rift():
    im = blank(color=7)
    d = ImageDraw.Draw(im)
    # Lava branches around clinker islands. Features crossing the border
    # are painted into both adjacent copies.
    for x, y in [(0, 0), (-32, 0), (0, -32), (-32, -32)]:
        def vein(points, width):
            pts = [(u+x, v+y) for u, v in points]
            for w, c in ((width+4, 8), (width+2, 9), (width, 10)):
                d.line(pts, c, w, joint="curve")
        vein([(5, 0), (10, 6), (9, 11), (5, 14), (3, 20), (8, 25), (5, 32), (10, 38)], 3)
        vein([(9, 7), (17, 9), (23, 5), (27, 0), (28, -3)], 2)
        vein([(23, 5), (21, 10), (25, 13), (23, 22), (26, 26), (27, 32), (23, 37)], 3)
        vein([(7, 24), (15, 22), (19, 18), (24, 18)], 2)
        vein([(22, 13), (30, 12), (34, 15), (38, 15)], 1)
        line(d, 11, x+10, y+6, x+10, y+10, x+7, y+12)
        line(d, 11, x+8, y+24, x+15, y+22, x+19, y+18)
        line(d, 11, x+25, y+14, x+23, y+20)
        line(d, 11, x+22, y+6, x+25, y+3)
        for u, v in [(20, 3), (14, 14), (29, 25), (11, 27), (17, 19), (6, 20)]:
            d.point((x+u, y+v), 10)
    for x in (-32, 0):
        for y in (-32, 0):
            for points in [[(13, 14), (16, 11), (20, 13), (19, 16), (15, 19), (12, 19)],
                           [(11, 30), (15, 26), (20, 25), (23, 31), (19, 36), (14, 37)],
                           [(29, 16), (33, 17), (32, 20), (35, 24), (32, 29), (29, 25), (27, 19)],
                           [(30, 4), (34, 2), (38, 9), (31, 9), (27, 7)]]:
                q=[(x+u, y+v) for u, v in points]
                d.polygon(q, 2)
                d.line(q[:3], 1)
                d.line(q[3:], 3)
    return im


def basalt():
    im = blank(color=7)
    d = ImageDraw.Draw(im)
    # Sheared crystal columns with a hot fault between them.
    for x in (-32, 0, 32):
        for y in (-32, 0, 32):
            def face(points, c):
                d.polygon([(x+u, y+v) for u, v in points], c)
            face([(3, -2), (19, -2), (16, 4), (9, 10), (7, 15), (2, 18),
                  (1, 22), (-6, 28), (2, 12)], 9)
            face([(8, -3), (18, -2), (14, 4), (9, 7), (6, 14), (3, 15),
                  (3, 12), (9, 5)], 10)
            face([(0, 1), (10, -2), (8, 3), (3, 9), (0, 14), (-1, 12)], 2)
            face([(2, 1), (9, -2), (3, 5), (1, 11), (-1, 11)], 3)
            face([(0, 0), (8, -1), (5, 2), (2, 3)], 4)
            face([(20, -1), (25, 6), (20, 18), (15, 21), (5, 23),
                  (8, 14), (11, 10), (13, 7)], 1)
            face([(20, 0), (23, 7), (19, 15), (16, 17), (8, 20),
                  (10, 14), (13, 10)], 3)
            face([(20, 0), (20, 8), (14, 18), (8, 20),
                  (10, 14), (13, 10)], 2)
            face([(9, 19), (18, 15), (21, 12), (19, 15), (16, 17), (8, 20)], 4)
            face([(25, 2), (30, -1), (29, 10), (26, 14), (21, 16), (24, 10)], 3)
            face([(25, 3), (27, 2), (25, 11), (21, 15)], 2)
            face([(24, 17), (32, 15), (30, 22), (27, 26), (21, 33), (14, 32), (17, 24)], 1)
            face([(24, 18), (31, 16), (28, 21), (24, 24), (18, 27), (15, 32), (17, 24)], 2)
            face([(24, 18), (31, 16), (29, 19), (20, 22)], 4)
            face([(10, 24), (17, 21), (14, 27), (10, 30), (2, 32), (4, 28)], 3)
            face([(10, 24), (17, 21), (13, 24), (6, 27)], 4)
            line(d, 11, x+9, y+6, x+7, y+9, x+6, y+12)
            line(d, 10, x+4, y+18, x+3, y+21, x-2, y+25)
            line(d, 9, x+19, y+21, x+16, y+25, x+15, y+29)
    return im


def slag():
    im = blank(color=1)
    d = ImageDraw.Draw(im)
    # An iron throat pouring a double stream over the cooling basalt.
    for x, v in [(0, 1), (8, -4), (16, 2), (24, 0)]:
        for y in range(v-16, 32, 16):
            bevel(d, x, y, x+7, y+14, 3, 4, 2, 2)
            line(d, 2, x+3, y+8, x+4, y+6, x+4, y+1)
    poly(d, 7, 4, 6, 26, 6, 24, 12, 24, 30, 21, 26, 19, 17, 17, 13, 13, 17, 11, 31, 8, 28, 8, 14)
    poly(d, 9, 6, 7, 25, 7, 22, 12, 22, 25, 20, 20, 19, 13, 16, 11, 11, 15, 10, 28, 9, 19, 8, 12)
    poly(d, 10, 7, 7, 24, 7, 21, 13, 21, 20, 19, 12, 14, 10, 11, 13, 10, 20, 9, 12)
    line(d, 11, 10, 10, 10, 16)
    line(d, 11, 11, 10, 18, 10)
    line(d, 11, 21, 10, 20, 13)
    poly(d, 1, 3, 0, 28, 0, 26, 6, 24, 9, 8, 9, 5, 6)
    bevel(d, 2, 0, 29, 4, 3, 4, 2)
    for x in (5, 11, 17, 23):
        box(d, 2, x, 4, x+2, 7)
        line(d, 4, x, 4, x, 6)
    line(d, 9, 15, 19, 15, 22)
    line(d, 10, 15, 21, 15, 22)
    for x, y in [(11, 30), (16, 12), (23, 29), (25, 22), (19, 30)]:
        d.point((x, y), 10)
    return im


def crown():
    im = blank()
    d = ImageDraw.Draw(im)
    # Basalt face over a furnace grate. Build from a half silhouette.
    for y in (0, 8, 16, 24):
        bevel(d, 0, y, 15, y+6, 2, 3, 1)
    poly(d, 1, 1, 3, 6, 9, 9, 10, 9, 7, 14, 5, 15, 1, 15, 31, 6, 31, 6, 22, 4, 17, 1, 12)
    poly(d, 13, 2, 6, 7, 11, 10, 11, 10, 8, 14, 6, 15, 3, 15, 29, 7, 29, 7, 23, 5, 18, 2, 12)
    line(d, 15, 2, 6, 4, 11, 8, 13, 10, 13)
    line(d, 14, 3, 11, 5, 15, 10, 16)
    line(d, 14, 10, 10, 14, 7, 15, 4)
    poly(d, 1, 7, 13, 13, 16, 15, 13, 15, 28, 7, 28, 9, 20, 6, 16)
    poly(d, 3, 6, 13, 12, 14, 15, 17, 15, 19, 13, 17, 8, 16)
    line(d, 4, 7, 13, 12, 14, 15, 17)
    line(d, 9, 8, 17, 11, 19, 14, 19)
    line(d, 11, 9, 17, 12, 18, 13, 18)
    line(d, 14, 8, 21, 11, 22, 14, 21)
    line(d, 13, 9, 22, 12, 23, 15, 22)
    box(d, 9, 9, 24, 15, 27)
    line(d, 11, 9, 26, 15, 26)
    for x in (10, 13):
        box(d, 1, x, 24, x+1, 27)
        line(d, 13, x, 24, x, 26)
    bevel(d, 4, 28, 15, 31, 3, 4, 2)
    mirror(im)
    stamp(d, 13, 5, """
        ..ff..
        .feef.
        fe99ef
        e9bb9e
        d9bb9d
        .d99d.
        ..dd..
    """)
    return remap(im, {4:3})


def brazier():
    im = blank()
    d = ImageDraw.Draw(im)
    courses(d)
    poly(d, 1, 4, 5, 8, 2, 20, 2, 27, 7, 27, 27, 4, 27)
    poly(d, 7, 8, 9, 13, 4, 18, 4, 24, 11, 24, 24, 8, 24)
    line(d, 4, 4, 27, 4, 7, 10, 1, 21, 1, 27, 7, 27, 27)
    line(d, 2, 5, 26, 5, 8, 11, 2, 20, 2, 26, 8, 26, 26)
    for x in (4, 24):
        bevel(d, x, 11, x+3, 26, 3, 4, 2)
    poly(d, 9, 12, 23, 9, 16, 11, 10, 13, 17, 16, 13, 15, 8, 19, 4, 18, 10, 21, 14, 21, 19, 23, 15, 21, 23)
    poly(d, 10, 13, 22, 10, 16, 13, 19, 17, 14, 16, 10, 20, 15, 19, 20, 22, 17, 20, 23)
    poly(d, 11, 13, 23, 12, 19, 14, 21, 17, 15, 17, 20, 20, 18, 19, 23)
    for x, y in [(11, 7), (20, 9), (14, 12), (21, 11), (13, 8)]:
        d.point((x, y), 10)
    poly(d, 1, 6, 21, 25, 21, 20, 28, 11, 28)
    line(d, 4, 8, 22, 23, 22)
    line(d, 3, 10, 23, 21, 23)
    for x in [11, 15, 19]:
        line(d, 3, x, 24, x, 25)
    bevel(d, 11, 27, 20, 30, 3, 4, 2)
    return im


def flags():
    im = blank()
    d = ImageDraw.Draw(im)
    for x, y, c in [(0, 0, 3), (16, 0, 4), (0, 16, 4), (16, 16, 3)]:
        bevel(d, x, y, x+14, y+14, c, 5, 2, 3)
        line(d, c+1, x+3, y+1, x+7, y+1)
        line(d, c-1, x+8, y+13, x+11, y+13, x+13, y+11)
    for x in (0, 16, 32):
        for y in (0, 16, 32):
            stamp(d, x-4, y-4, """
                ...1...
                ..151..
                .15441.
                1544431
                .14431.
                ..131..
                ...1...
            """)
    for x, y, a, b in [(7, 0, 8, 4), (8, 4, 6, 5), (6, 5, 11, 8), (10, 7, 11, 6), (18, 20, 22, 21),
                    (23, 21, 26, 18), (16, 24, 18, 20), (8, 29, 12, 26), (11, 25, 11, 27)]:
        line(d, 4, x, y+1, a, b+1)
        line(d, 2, x, y, a, b)
    return im


def grate():
    im = blank()
    d = ImageDraw.Draw(im)
    for x in (0, 16):
        for y in (0, 16):
            bevel(d, x, y, x+14, y+14, 3, 4, 2, 2)
            for i in (0, 4, 8):
                line(d, 1, x+3, y+5+i, x+11, y+1+i)
                line(d, 1, x+3, y+6+i, x+11, y+2+i)
                line(d, 4, x+3, y+7+i, x+11, y+3+i)
                if y + i < 16:
                    line(d, 9, x+4, y+5+i, x+8, y+3+i)
    for x in (-3, 13, 29):
        for y in (-3, 13, 29):
            stud(d, x, y)
    return im


def carpet():
    im = blank(color=7)
    d = ImageDraw.Draw(im)
    for x in [0, 25]:
        box(d, 13, x, 0, x+6, 31)
        line(d, 14, x+3, 0, x+3, 31)
        for y in range(0, 32, 8):
            line(d, 15, x+3, y, x, y+3, x+3, y+6, x+6, y+3, x+3, y)
    box(d, 8, 8, 0, 23, 31)
    for y in range(-16, 32, 16):
        poly(d, 7, 8, y+8, 15, y, 16, y, 23, y+8, 16, y+16, 15, y+16)
        line(d, 9, 9, y+8, 15, y+1, 16, y+1, 22, y+8, 16, y+15, 15, y+15, 9, y+8)
        line(d, 14, 11, y+8, 15, y+4, 16, y+4, 20, y+8, 16, y+12, 15, y+12, 11, y+8)
        box(d, 15, 15, y+7, 16, y+9)
    for x, y in [(2, 21), (19, 12), (16, 11), (9, 17), (27, 25), (29, 26)]:
        line(d, 7, x, y, x+1, y+1)
    return im


def vaults():
    vault = blank(16, 2)
    d = ImageDraw.Draw(vault)
    for c, v in [(1, 2), (4, 1), (3, 0), (1, -1)]:
        for x in range(-16, 16, 16):
            line(d, c, x, v, x+15, 15+v)
            line(d, c, x, 15+v, x+15, v)
    bevel(d, 4, 4, 11, 11, 3, 4, 1, 2)
    stud(d, 6, 6)

    plates = blank(16)
    d = ImageDraw.Draw(plates)
    bevel(d, 0, 0, 14, 14, 2, 3, 1, 2)
    for x in (2, 6, 10):
        bevel(d, x, 4, x+2, 11, 1, 1, 3)
        line(d, 13, x+1, 5, x+1, 8)
    for x in (1, 12):
        for y in (1, 12):
            stamp(d, x, y, "44 31")

    crystal = blank(16, 2)
    d = ImageDraw.Draw(crystal)
    poly(d, 3, 0, 7, 3, 3, 7, 2, 5, 9, 2, 13)
    poly(d, 4, 0, 7, 3, 3, 7, 2, 4, 4)
    poly(d, 1, 8, 1, 7, 9, 4, 14, 12, 12, 14, 6)
    poly(d, 7, 7, 11, 12, 4, 12, 9, 10, 12)
    line(d, 9, 8, 11, 10, 9, 11, 6)
    line(d, 7, 11, 6, 12, 1, 14, 0)

    coffer = blank(16)
    d = ImageDraw.Draw(coffer)
    bevel(d, 0, 0, 15, 15, 3, 4, 2, 2)
    bevel(d, 2, 2, 13, 13, 2, 1, 14, 2)
    bevel(d, 4, 4, 11, 11, 13, 14, 1, 2)
    bevel(d, 5, 5, 10, 10, 7, 8, 1)
    line(d, 9, 6, 7, 7, 6, 8, 6)
    return vault, plates, crystal, remap(coffer, {13:7})


def make_atlas():
    atlas = blank(128)
    for row, (gate, side, floor, ceiling) in enumerate(zip(
            (barbican(), lock(), slag(), crown()),
            (standard(), gears(), basalt(), brazier()),
            (flags(), grate(), rift(), carpet()), vaults())):
        for column, tex in enumerate((gate, side, floor, ceiling)):
            for y in range(0, 32, tex.height):
                for x in range(0, 32, tex.width):
                    atlas.paste(tex, (column*32+x, row*32+y))
    return atlas


# Redrawn for a two-bit sampler. One four-colour ramp per room.
STUDIES = (
    """
    1138111811183113
    1ffffffffffffff1
    1118888888888111
    33188888f8888133
    1118888ff8888111
    13188f8fff8f8113
    33188fff8fff8133
    1118fff888ff8111
    33188ff888ff8133
    13188fff8fff8113
    111888fffff88111
    3318818fff188133
    3118118888818111
    1111111888111111
    3333331181133333
    1111111111111111
    """,
    """
    1141114444444444
    1444111111111111
    441141111ff11111
    411141f11dd11f11
    41414ffdfffffdd1
    114111fffdddd111
    11411ffd1111dd11
    11411fd11ff11d11
    1444ffdd1dd1ddd1
    441141fd1111dd11
    411141fddddddd11
    41414ffdddddddd1
    11411d111dd11dd1
    114111111dd11111
    1444111111111111
    4411414444444444
    """,
    """
    339aaa9111133111
    319aa91111333113
    119a911113133113
    19aa113311131133
    9aa9113311331131
    9a91133111311311
    a911333133111119
    9113333331111991
    1133333111133331
    9111111119333311
    9111333913331119
    113333919331119a
    13311991931199a9
    11199a111119a911
    119aa91113391113
    339a911133311133
    """,
    """
    1111133333311111
    1113311111133111
    1131111119111311
    1311111199111131
    1311191199111131
    1311191199911131
    131119999b991131
    13119999bb991131
    131199b9bbb91131
    131119bbbbb91131
    1311119bbb911131
    1313333333333131
    1311133333311131
    1311111331111131
    1333333333333331
    1111111111111111
    """,
)


def make_studies():
    sheet = Image.new("P", (64, 16))
    sheet.putpalette(PALETTE)
    out = blank(16)
    for i, pattern in enumerate(STUDIES):
        assert [len(row) for row in pattern.split()] == [16] * 16
        stamp(ImageDraw.Draw(out), 0, 0, pattern)
        assert len(set(out.tobytes())) == 4
        sheet.paste(out, (16*i, 0))
    return sheet


ROOMS = ("Gatehouse", "Chain hoist", "Spillway", "Throne room")
SURFACES = ("Gate / end", "Sidewall", "Floor", "Ceiling")
NAMES = (
    ("Ember lancet", "Royal standard", "Split flagstone", "Rib vault"),
    ("Portcullis", "Chain drive", "Iron grate", "Vent plate"),
    ("Spill gate", "Basalt fault", "Lava field", "Cinder shard"),
    ("Furnace crown", "Fire niche", "Brocade", "Ruby coffer"),
)


def preview(atlas, studies):
    from PIL import ImageFont

    canvas = Image.new("RGB", (1136, 1088), "#100f19")
    d = ImageDraw.Draw(canvas)
    gold, pale, dim = "#ffb45c", "#f0e8dc", "#ada1ae"
    font = {n: ImageFont.load_default(n) for n in [15, 16, 17, 20, 23, 43]}

    def label(x, y, text, size=16, color=pale):
        d.text((x, y), text, color, font=font[size], anchor="lt")

    def swatch(x, y, sw, w):
        canvas.paste(sw.convert("RGB").resize((w, w), Image.Resampling.NEAREST), (x, y))

    # Group the small studies separately from the source art.
    label(43, 33, "LAVA CASTLE", 43, pale)
    label(45, 89, "DOORWAY    /    SURFACE ATLAS", 16, gold)
    label(656, 44, "Shared palette     /     4 bpp", 17, dim)
    for i, c in enumerate(COLORS):
        x = 656 + 28*i
        if i == 0:
            d.rectangle((x, 78, x+23, 101), outline="#51445d")
            line(d, "#51445d", x, 101, x+23, 78)
        else:
            box(d, "#"+c, x, 78, x+23, 101)
    line(d, "#3b3449", 44, 134, 1092, 134)
    for column, name in enumerate(SURFACES):
        label(205+column*180, 161, name.upper(), 16, dim)
    label(962, 161, "SIDEWALL", 16, gold)
    line(d, "#3b3449", 929, 160, 929, 993)
    for row, room in enumerate(ROOMS):
        y=202+row*204
        label(44, y+55, chr(65+row), 23, gold)
        label(44, y+91, room, 20)
        for column, name in enumerate(NAMES[row]):
            x=205+180*column
            u, v=column*32, row*32
            swatch(x, y, atlas.crop((u, v, u+32, v+32)), 160)
            label(x, y+172, name, 16, dim)
        swatch(962, y+15, studies.crop((16*row, 0, 16*row+16, 16)), 128)
        label(962, y+172, "16 x 16    /    2 bpp", 15, dim)
    line(d, "#3b3449", 44, 1021, 1092, 1021)
    label(44, 1045, "32 x 32 swatches    /    16 x 16 ceiling repeats    /    Transparent index 0 reserved for openings", 17, dim)
    return canvas


if __name__ == "__main__":
    atlas = make_atlas()
    for y in range(0, 128, 32):
        for x in range(0, 128, 32):
            colors = set(atlas.crop((x, y, x+32, y+32)).tobytes())
            assert 0 not in colors and len(colors) <= 8
    studies = make_studies()
    atlas.save(OUT / "atlas.png", transparency=0, bits=4)
    studies.save(OUT / "sidewalls.png", transparency=0, bits=4)
    preview(atlas, studies).save(OUT / "preview.png")
