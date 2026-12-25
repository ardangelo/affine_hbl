"""Lava Castle wall elevations. Each drawing spans one entire face."""
from PIL import ImageDraw
import draw
from draw import bevel, box, line, poly, stamp, stud


def wall(width=64):
    im = draw.blank(width).crop((0, 0, width, 64))
    d = ImageDraw.Draw(im)
    for row in range(8):
        for x in range(-8 * (row % 2), width, 16):
            y = row * 8
            bevel(d, x, y, x+14, y+6, 2, 3, 1)
            line(d, 3, x+1, y+1, x+5, y+1)
    return im


def beam(d, x, y, width):
    box(d, 1, x, y, x+width-1, y+7)
    for a, b in ((0, 4), (1, 3), (3, 2), (5, 4), (6, 3)):
        line(d, b, x, y+a, x+width-1, y+a)


def column(d, x, top=8, foot=56):
    box(d, 1, x, top, x+7, foot)
    for y in range(top, foot, 16):
        bevel(d, x, y, x+6, y+14, 3, 4, 2)
        line(d, 4, x+2, y+1, x+2, y+12)
        line(d, 2, x+4, y+2, x+4, y+12)
    for y in (top-3, top+3, foot-3):
        bevel(d, x-1, y, x+7, y+3, 4, 5, 2)


def flame(d, x, y):
    stamp(d, x, y, """
        ......9....
        .....9a....
        ....9a9..9.
        .9..9a9..9.
        .99.9aa99a.
        .9a99aaa9a9
        9aaaaabaa99
        9aababbba9.
        9aabbbbba9.
        .9abbcbaa9.
        ..99bbb99..
        .111111111.
        .4eeeeeeed.
        ..3ddddd1..
        ...33331...
        ....221....
    """)


def embers(d, points):
    for x, y in points:
        line(d, 9, x, y, x+1, y-1)
        d.point((x+1, y-1), 10)


def gatehouse():
    im = wall()
    d = ImageDraw.Draw(im)
    beam(d, 0, 0, 64)
    beam(d, 0, 56, 64)
    # A recessed red archivolt with a projecting, gold-capped keystone.
    for x in (0, 48):
        box(d, 1, x, 14, x+15, 56)
        column(d, x, 16)
        column(d, x+8, 16)
        bevel(d, x, 10, x+15, 16, 3, 5, 2)
        bevel(d, x, 45, x+15, 48, 3, 4, 2)
        bevel(d, x, 55, x+15, 60, 3, 5, 2)
    poly(d, 1, 9, 15, 22, 2, 41, 2, 54, 15)
    poly(d, 4, 11, 15, 22, 4, 41, 4, 52, 15)
    poly(d, 7, 14, 15, 23, 6, 40, 6, 49, 15)
    line(d, 14, 16, 15, 24, 7, 39, 7, 47, 15)
    for x in (21, 40):
        line(d, 13, x, 14, x+2, 11)
    poly(d, 1, 24, 0, 39, 0, 36, 15, 27, 15)
    stamp(d, 26, 1, """
        .ffffffffff.
        .e33333333e.
        .e222ff222e.
        .e22f99f22e.
        .d2f9aa9f2d.
        .d2e9bb9e2d.
        ..de9bb9ed..
        ..d2e99e2d..
        ..d22ee22d..
        ..d322223d..
        ...e4444e...
        ...deeeed...
        ....dddd....
    """)
    for x in (2, 50):
        box(d, 1, x+3, 33, x+7, 42)
        stud(d, x+3, 39)
        flame(d, x, 23)
    line(d, 2, 5, 17, 3, 19, 4, 22, 2, 23)
    line(d, 1, 54, 55, 56, 53, 56, 50, 59, 48)
    return im


def arch(d, left, right, top, foot):
    mid = (left+right)//2
    h = (right-left)//2
    for inset, color in ((0, 1), (1, 4), (2, 3), (4, 2), (5, 1)):
        a, b = left+inset, right-inset
        poly(d, color, a, foot, a, top+h, a+3, top+h-6, mid, top+inset,
             b-3, top+h-6, b, top+h, b, foot)
    bevel(d, left-1, foot-1, right+1, foot+3, 3, 4, 1)


def window(d, x, y):
    # Distant orange light, with silhouettes of towers beyond the slit.
    for i, c in enumerate((7, 8, 9, 10)):
        box(d, c, x, y+5*i, x+9, y+5*i+4)
    poly(d, 7, x, y+16, x+6, y+9, x+9, y+13, x+9, y+19, x, y+19)
    stamp(d, x, y+6, """
        .1.1......
        .111......
        .111......
        ..11......
        ..11......
        ..91....1.
        ..11...111
        ..11...111
        1111.1.111
        1111111111
        1111111191
        1111111111
        1111111111
        1111111111
    """)


def court(right):
    im = wall()
    d = ImageDraw.Draw(im)
    beam(d, 0, 0, 64)
    beam(d, 0, 56, 64)
    for x in (0, 56):
        column(d, x)
    if not right:
        arch(d, 10, 53, 4, 52)
        # One full draped pennant. A damaged edge points toward the gate.
        poly(d, 7, 21, 13, 42, 13, 42, 42, 40, 44, 38, 42, 32, 50,
             26, 44, 24, 45, 21, 41)
        poly(d, 8, 23, 17, 39, 17, 39, 38, 32, 46, 29, 40, 27, 41, 23, 38)
        line(d, 14, 22, 18, 22, 40, 24, 42)
        line(d, 14, 41, 19, 41, 40, 37, 40, 32, 46, 27, 41)
        line(d, 9, 27, 18, 27, 25, 26, 32)
        line(d, 9, 30, 35, 31, 40)
        flag = draw.standard()
        im.paste(flag.crop((0, 1, 32, 6)), (16, 13))
        im.paste(flag.crop((11, 7, 22, 22)), (27, 21))
    else:
        for x in (10, 34):
            arch(d, x, x+19, 10, 44)
            window(d, x+5, 23)
            line(d, 13, x+6, 22, x+9, 19, x+13, 22)
        column(d, 28)
        line(d, 1, 52, 43, 48, 47, 48, 50, 46, 51, 44, 55)
        line(d, 3, 49, 48, 49, 50, 46, 53)
    return im


def chain(im, x, top, end):
    source = draw.gears()
    for y in range(top, end, 16):
        im.paste(source.crop((0, 0, 10, min(16, end-y))), (x, y))


def girder(d, x, y, w):
    bevel(d, x, y, x+w-1, y+7, 3, 4, 1)
    line(d, 2, x+1, y+4, x+w-2, y+4)
    for u in range(x+1, x+w-3, 16):
        stud(d, u, y+1)


def struts(d, x, end, y0, y1):
    for offset, c in enumerate((1, 4, 3, 3, 2, 1)):
        line(d, c, x, y0+offset, end, y1+offset)


def hoist():
    im = wall(128)
    d = ImageDraw.Draw(im)
    for x in (0, 96):
        struts(d, x, x+31, 48, 16)
        struts(d, x, x+31, 16, 48)
        chain(im, x+11, 0, 64)
        im.paste(draw.lock().crop((7, 2, 25, 24)), (x+7, 21))
        for u in (x, x+24):
            bevel(d, u, 8, u+7, 63, 3, 4, 1)
            line(d, 2, u+4, 9, u+4, 60)
            for y in (16, 32, 48):
                stud(d, u+1, y)
        girder(d, x, 56, 32)
    box(d, 1, 32, 0, 95, 15)
    for x in range(32, 96, 8):
        poly(d, 4, x, 6, x+6, 6, x+3, 15)
        poly(d, 2, x+3, 6, x+6, 6, x+3, 15)
        line(d, 14, x+1, 10, x+3, 14)
    girder(d, 0, 0, 128)
    for x in (0, 96):
        girder(d, x, 8, 32)
    return im


def wheel(d, x, y):
    # One large wheel with four spokes and a brass axle.
    for dx, dy in ((0, 17), (17, 0), (12, 12), (-12, 12)):
        for sign in (-1, 1):
            a, b = x+dx*sign, y+dy*sign
            box(d, 13, a-3, b-3, a+3, b+3)
            line(d, 15, a-3, b+2, a-3, b-3, a+2, b-3)
    for radius, c, w in ((17, 14, 6), (17, 15, 1), (12, 13, 2)):
        d.ellipse((x-radius, y-radius, x+radius, y+radius), outline=c, width=w)
    for a in (-2, -1, 0, 1, 2):
        c = 15 if a == -2 else 13 if a == 2 else 14
        line(d, c, x+a, y-11, x+a, y+11)
        line(d, c, x-11, y+a, x+11, y+a)
    bevel(d, x-6, y-6, x+6, y+6, 3, 5, 1, 4)
    stud(d, x-2, y-2)


def machine(right):
    im = wall()
    d = ImageDraw.Draw(im)
    if not right:
        struts(d, 0, 63, 48, 8)
        chain(im, 48, 0, 64)
        wheel(d, 24, 29)
        girder(d, 0, 48, 48)
    else:
        struts(d, 0, 63, 7, 50)
        struts(d, 0, 63, 50, 7)
        chain(im, 6, 0, 64)
        chain(im, 46, 0, 28)
        stamp(d, 45, 26, """
            ....4444....
            ....4554....
            ....3433....
            .....34.....
            .....3444...
            .4.....354..
            .4......35..
            .44.....35..
            ..43...354..
            ..4444454...
            ...33333....
        """)
        # The quarter turn handle on the counterweight box.
        bevel(d, 16, 33, 40, 52, 3, 4, 1, 3)
        bevel(d, 20, 36, 36, 48, 1, 2, 4, 2)
        for dx, c in enumerate((1, 5, 3, 2)):
            line(d, c, 26+dx, 43, 31+dx, 21)
        bevel(d, 26, 18, 39, 24, 8, 9, 7, 2)
        stud(d, 26, 41)
    girder(d, 0, 0, 64)
    girder(d, 0, 56, 64)
    return im


def cliffs(d, tops):
    for i, y in enumerate(tops):
        x = i*8
        poly(d, 1, x, 63, x, y+4, x+3, y, x+7, y+2, x+7, 63)
        poly(d, 2, x, 63, x, y+4, x+3, y, x+5, y+2, x+5, 63)
        poly(d, 3, x, 63, x, y+4, x+2, y+2, x+2, 57)
        poly(d, 4, x, y+4, x+3, y, x+7, y+2, x+3, y+6)
        line(d, 1, x+3, y+8, x+5, y+10, x+5, y+18)


def pour(d, x, y, end):
    box(d, 7, x-5, y, x+5, end)
    poly(d, 9, x-4, y, x+4, y, x+2, y+9, x+4, end, x-3, end, x-2, y+12)
    poly(d, 10, x-3, y, x+3, y, x+1, y+9, x+1, end, x-1, end, x, y+18)
    line(d, 11, x-1, y+1, x, y+5, x, y+12)
    line(d, 11, x, end-7, x, end-2)
    line(d, 11, x-3, end, x-2, end-2, x+2, end-2, x+4, end)
    for a in (-5, 3):
        d.point((x+a, end-4), 10)
    bevel(d, x-7, y-6, x+7, y, 3, 4, 1, 2)
    box(d, 1, x-5, y-3, x+5, y)
    line(d, 9, x-4, y, x+4, y)


def spill():
    im = wall()
    d = ImageDraw.Draw(im)
    cliffs(d, [10, 14, 18, 16, 14, 11, 12, 9])
    beam(d, 0, 8, 64)
    for x in (7, 55):
        bevel(d, x-7, 3, x+7, 15, 2, 4, 1, 3)
        line(d, 9, x-4, 8, x-2, 10, x-1, 10)
        line(d, 9, x+4, 8, x+2, 10, x+1, 10)
        pour(d, x, 18, 61)
    for x in (20, 28, 36):
        poly(d, 1, x-1, 1, x+4, 4, x+9, 1, x+4, 13)
        line(d, 9, x+1, 4, x+4, 9, x+7, 4)
        line(d, 10, x+4, 5, x+4, 7)
    box(d, 9, 0, 62, 63, 63)
    return im


def caldera(right):
    im = wall()
    d = ImageDraw.Draw(im)
    if not right:
        cliffs(d, [24, 10, 6, 21, 28, 14, 26, 12])
        for w, c in ((9, 1), (6, 7), (4, 9), (2, 10)):
            d.line([(3, 63), (12, 45), (23, 40), (25, 32), (41, 22),
                    (43, 16), (52, 12), (57, 0)], c, w, joint="curve")
        line(d, 11, 10, 49, 13, 45, 20, 41)
        line(d, 11, 35, 26, 41, 22, 42, 18)
        line(d, 9, 23, 40, 33, 39, 35, 43, 45, 39)
        line(d, 9, 25, 32, 20, 29, 18, 19)
        embers(d, [(12, 35), (28, 25), (47, 28), (49, 24), (39, 10)])
    else:
        arch(d, 3, 60, 2, 55)
        # Window over an erupting cone, interrupted by two balusters.
        for y, c in ((14, 7), (24, 8), (31, 9), (36, 10)):
            poly(d, c, 9, 52, 9, max(30, y), max(9, 37-y), y,
                 min(54, 26+y), y, 54, max(30, y), 54, 52)
        poly(d, 7, 9, 38, 14, 33, 20, 37, 26, 36, 49, 30, 54, 38, 54, 54, 9, 54)
        poly(d, 2, 9, 46, 19, 39, 29, 29, 35, 29, 39, 37, 54, 45, 54, 54, 9, 54)
        poly(d, 1, 14, 52, 27, 41, 32, 34, 39, 39, 54, 45, 54, 54, 9, 54)
        poly(d, 10, 26, 29, 29, 28, 28, 23, 31, 27, 34, 22, 33, 27,
             41, 24, 35, 30, 38, 38, 33, 30, 27, 37, 29, 31)
        line(d, 11, 29, 29, 34, 29)
        line(d, 9, 29, 32, 25, 38, 26, 40, 20, 44)
        embers(d, [(26, 19), (39, 20), (35, 16), (32, 22), (16, 27)])
        for x in (17, 45):
            box(d, 1, x, 17, x+2, 54)
            line(d, 3, x, 19, x, 53)
        cliffs(d, [6, 46, 50, 53, 49, 48, 44, 10])
    return im


def shrine():
    im = wall(128)
    d = ImageDraw.Draw(im)
    beam(d, 0, 0, 128)
    beam(d, 0, 56, 128)
    for x in (0, 120):
        column(d, x)
    # Two stylized bronze wings lead the eye back to the mask.
    for y, width in ((17, 40), (27, 32), (37, 23)):
        x = 52-width
        poly(d, 1, x-3, y-6, 53, y+5, 50, y+15, x+6, y+5)
        poly(d, 13, x, y-4, 51, y+6, 50, y+13, x+6, y+4)
        line(d, 14, x, y-4, 51, y+6)
        line(d, 15, x+1, y-3, x+13, y+1)
        line(d, 14, x+7, y+1, 50, y+9)
    arch(d, 36, 91, 0, 59)
    flame(d, 11, 38)
    # The crown, hooked horns, cheekbones and hot grille meet at the
    # central axis. The left half is reflected before adding fire damage.
    poly(d, 13, 46, 29, 44, 8, 53, 17, 56, 8, 60, 13, 63, 3,
         64, 29)
    line(d, 15, 44, 8, 53, 17, 56, 8, 60, 13, 63, 3)
    poly(d, 14, 47, 15, 53, 21, 57, 15, 61, 17, 64, 8, 64, 22, 47, 24)
    poly(d, 1, 31, 12, 40, 21, 54, 25, 63, 21, 64, 59,
         43, 58, 45, 49, 39, 40, 37, 31, 32, 25)
    poly(d, 13, 32, 13, 41, 23, 54, 27, 63, 24, 64, 36, 47, 40, 35, 26)
    poly(d, 14, 32, 13, 41, 23, 50, 26, 45, 29, 39, 26)
    line(d, 15, 32, 14, 41, 23, 46, 25)
    poly(d, 2, 39, 27, 56, 30, 63, 35, 64, 47, 50, 45, 42, 38)
    poly(d, 3, 39, 27, 56, 30, 63, 35, 60, 37, 45, 32)
    line(d, 4, 40, 27, 56, 30, 62, 34)
    poly(d, 1, 43, 32, 61, 38, 56, 44, 47, 39)
    poly(d, 9, 46, 34, 60, 38, 57, 42, 51, 40)
    poly(d, 11, 50, 36, 59, 38, 56, 40, 52, 39)
    line(d, 12, 53, 37, 55, 38)
    line(d, 14, 42, 38, 51, 44, 59, 44, 62, 42)
    box(d, 7, 48, 47, 63, 56)
    for x in (49, 54, 59):
        box(d, 9, x, 48, x+2, 55)
        box(d, 10, x+1, 50, x+2, 55)
        line(d, 11, x+1, 53, x+1, 55)
    bevel(d, 42, 57, 83, 62, 3, 4, 1)
    draw.mirror(im)
    stamp(d, 58, 15, """
        .....ff.....
        ....feef....
        ...fe99ef...
        ..fe9aa9ef..
        .fe9abba9ef.
        .fe9abca9ef.
        ..de9aa9ed..
        ...de99ed...
        ....deed....
        .....dd.....
    """)
    embers(d, [(48, 51), (61, 46), (72, 45), (80, 53), (12, 37), (106, 34)])
    return im


def gallery(right):
    im = wall()
    d = ImageDraw.Draw(im)
    beam(d, 0, 0, 64)
    beam(d, 0, 56, 64)
    for x in (0, 56):
        column(d, x)
    arch(d, 9, 54, 4, 53)
    if not right:
        # A greatsword over a faded red swallowtail.
        poly(d, 7, 18, 14, 45, 14, 45, 47, 32, 40, 18, 47)
        for x in (20, 42):
            line(d, 14, x, 16, x, 43)
        box(d, 13, 29, 11, 34, 21)
        poly(d, 4, 28, 21, 35, 21, 35, 40, 32, 50, 28, 40)
        poly(d, 5, 28, 21, 31, 21, 31, 47, 28, 39)
        line(d, 6, 28, 22, 28, 39, 31, 47)
        line(d, 3, 32, 24, 32, 41)
        bevel(d, 21, 19, 42, 22, 14, 15, 13)
        stud(d, 29, 9)
        stud(d, 29, 18)
    else:
        box(d, 7, 16, 23, 47, 51)
        im.paste(draw.brazier().crop((6, 1, 26, 27)).resize((32, 40), 0), (16, 11))
        bevel(d, 17, 48, 46, 52, 3, 4, 1)
        stud(d, 29, 48)
    return im


def compose():
    sheet = draw.blank(256, 0)
    for row, (front, sides) in enumerate(((gatehouse(), court), (hoist(), machine),
                                          (spill(), caldera), (shrine(), gallery))):
        y = 64*row
        w = front.width
        assert front.getextrema()[0] > 0
        if row < 3:
            front.paste(0, (w//4, 16, 3*w//4, 64))
        sheet.paste(front, (0, y))
        for right in (False, True):
            side = sides(right)
            assert side.getextrema()[0] > 0
            sheet.paste(side, (128+64*right, y))
    return sheet


if __name__ == "__main__":
    compose().save(draw.OUT / "walls.png", transparency=0, bits=4)
