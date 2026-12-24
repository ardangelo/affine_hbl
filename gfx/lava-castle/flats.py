"""Paint the eight complete floor and ceiling surfaces, far end first."""

from PIL import Image, ImageDraw

from draw import OUT, PALETTE, bevel, box, line, poly, stamp, stud, remap, flags, grate, vaults


def surface(width, color=1):
    im = Image.new("P", (width, 64), color)
    im.putpalette(PALETTE)
    return im, ImageDraw.Draw(im)


def fill(im, tile, x, y, width, height):
    for j in range(y, y + height, tile.height):
        for i in range(x, x + width, tile.width):
            im.paste(tile, (i, j))


def diamond(d, x, y, r, c):
    poly(d, c, x - r, y, x, y - r, x + r, y, x, y + r)


def crest(d, x, y):
    stamp(
        d,
        x - 6,
        y - 8,
        """
        ......f......
        .....fee.....
        .....ffe.....
        ....ffefe....
        .e..feedee...
        .fffeeddee.e.
        effeed7deeee.
        efed7777deefe
        fee77f777deee
        eed77fe77deed
        dee7effe7deed
        .ee7eeee7ded.
        .deeddddeedd.
        ..deeeeceed..
        ....dddddd...
    """,
    )


def court():
    im, d = surface(64)
    fill(im, flags(), 0, 0, 64, 64)
    # Split paving under the gate, a drain in the sunken channel,
    # then a single heraldic seal in the center of the approach.
    for x in (1, 59):
        box(d, 2, x, 0, x + 3, 63)
        line(d, 13, x + 1, 0, x + 1, 63)
        for y in (2, 18, 42, 58):
            stud(d, x - 1, y)
    for x in range(8, 56, 8):
        bevel(d, x, 2, x + 7, 10, 3, 4, 2)
        bevel(d, x, 13, x + 7, 23, 2, 3, 1)
        for dx in (2, 5):
            line(d, 1, x + dx, 15, x + dx, 21)
            line(d, 7, x + dx, 17, x + dx, 19)
    for y, c in ((11, 5), (12, 1), (24, 4), (25, 2)):
        line(d, c, 4, y, 59, y)
    for size, c in [(18, 1), (16, 4), (15, 2), (13, 14), (12, 13), (11, 1), (10, 7)]:
        diamond(d, 32, 43, size, c)
    crest(d, 32, 43)
    for x, y in [(16, 43), (48, 43), (32, 27), (32, 59)]:
        diamond(d, x, y, 2, 15)
        diamond(d, x, y, 1, 13)
    line(d, 1, 63, 28, 55, 34, 52, 34, 47, 40)
    line(d, 2, 55, 34, 56, 39, 57, 41)
    return im


def roof():
    im, d = surface(64)
    fill(im, vaults()[0], 0, 0, 64, 64)
    for x in (0, 57):
        bevel(d, x, 0, x + 6, 63, 3, 4, 1)
    for u, v in ((0, 0), (63, 0), (63, 63), (0, 63)):
        for dx, c in ((-3, 1), (-2, 4), (-1, 4), (0, 3), (1, 3), (2, 2), (3, 1)):
            line(d, c, u + dx, v, 32 + dx, 32)
    for r, c in [(14, 1), (13, 4), (11, 2), (9, 14), (8, 13), (7, 1), (5, 9), (3, 11), (1, 12)]:
        diamond(d, 32, 32, r, c)
    for y in (10, 56):
        bevel(d, 0, y - 2, 63, y + 2)
        for x in (6, 30, 54):
            stud(d, x, y - 2)
    return im


def stairs():
    im, d = surface(128)
    plate = grate()
    cool = remap(plate, {9: 1})
    fill(im, cool, 0, 0, 128, 64)
    for x, y in [(16, 0), (32, 32), (80, 16), (96, 48)]:
        im.paste(plate.crop((0, 0, 16, 16)), (x, y))
    # Two continuous chain channels beside a bolted central tread.
    for x in (32, 88):
        box(d, 1, x, 0, x + 7, 63)
        for y in range(-4, 64, 8):
            bevel(d, x + 1, y, x + 6, y + 6, 2, 5, 3)
            box(d, 1, x + 3, y + 1, x + 4, y + 5)
            line(d, 4, x + 3, y + 4, x + 3, y + 9)
    for y in (0, 16, 32, 48):
        for x in (40, 72):
            w = 32 if x == 40 else 16
            bevel(d, x, y, x + w - 1, y + 14, 3, 4, 2, 2)
            for k in range(x + 4, x + w - 5, 6):
                line(d, 2, k, y + 9, k + 4, y + 5)
                line(d, 4, k, y + 10, k + 4, y + 6)
        for x in (46, 78):
            stud(d, x, y + 5)
    for x, y in [(0, 32), (16, 0), (96, 16), (112, 48)]:
        bevel(d, x, y, x + 14, y + 14, 3, 4, 2)
        for j in (4, 7, 10):
            line(d, 1, x + 2, y + j, x + 12, y + j)
    for y in (10, 28, 46):
        box(d, 1, 0, y - 2, 127, y)
        line(d, 5, 0, y - 2, 127, y - 2)
        for x in (0, 96):
            for dx in range(0, 32, 8):
                line(d, 14, x + dx, y - 2, x + dx + 3, y - 2)
    for y in (3, 20, 38, 56):
        for off, c in [(2, 1), (1, 13), (0, 15)]:
            line(d, c, 57, y + 3 + off, 63, y - 1 + off, 64, y - 1 + off, 70, y + 3 + off)
    for x, y in [(12, 24), (26, 53), (54, 31), (92, 7), (109, 18), (106, 22)]:
        line(d, 1, x, y, x + 4, y - 2)
    return im


def hoist():
    im, d = surface(128)
    fill(im, vaults()[1], 0, 0, 128, 64)
    for x in (14, 46, 78, 110):
        bevel(d, x - 2, 0, x + 3, 63, 3, 5, 2)
        for y in range(6, 64, 16):
            stud(d, x - 2, y)
    for y in (10, 43):
        bevel(d, 0, y - 3, 127, y + 3, 3, 4, 1)
        line(d, 2, 0, y + 1, 127, y + 1)
        for x in range(5, 128, 16):
            stud(d, x, y - 2)
    # The recessed hoist shaft spans the stair, off-axis service lamps
    # make near and far plates distinguishable while pitching.
    bevel(d, 29, 16, 98, 40, 2, 4, 1, 4)
    for x in (32, 88):
        bevel(d, x, 18, x + 6, 37, 13, 14, 1)
        for y in (19, 32):
            stud(d, x + 1, y)
    for x in range(41, 87, 4):
        box(d, 1, x, 19, x + 2, 36)
        line(d, 7, x + 1, 20, x + 1, 33)
    for x in (42, 50, 58, 66, 74, 82):
        line(d, 8, x, 21, x, 28)
    for x, y in [(20, 49), (100, 49), (4, 0), (116, 0)]:
        bevel(d, x, y, x + 7, y + 9, 13, 14, 1)
        box(d, 10, x + 2, y + 2, x + 5, y + 6)
        box(d, 11, x + 3, y + 2, x + 4, y + 4)
    return im


def fissure(d, points, width):
    for color, size in [
        (1, width + 4),
        (7, width + 2),
        (8, width),
        (9, width - 2),
        (10, width - 4),
    ]:
        if size > 0:
            d.line(points, color, width=size, joint="curve")


def river():
    im, d = surface(64, 2)
    # Draw two tributaries from the spill gate around a single stone
    # island and join them in the foreground.
    for y in range(0, 64, 8):
        for x in range(-8 if y % 16 else 0, 64, 16):
            bevel(d, x, y, x + 14, y + 7, 3, 4, 1, 2)
            line(d, 2, x + 4, y + 6, x + 11, y + 2)
    fissure(d, [(-2, 9), (7, 9), (18, 16), (35, 20), (52, 12), (66, 14)], 6)
    fissure(d, [(20, 37), (9, 40), (4, 49), (-4, 52)], 6)
    fissure(d, [(66, 53), (57, 52), (48, 45), (46, 34)], 7)
    left = [
        (8, -3),
        (13, 9),
        (23, 17),
        (25, 21),
        (18, 28),
        (18, 34),
        (31, 42),
        (30, 49),
        (23, 55),
        (21, 67),
    ]
    right = [(57, -3), (49, 10), (37, 18), (37, 22), (46, 31), (40, 39), (31, 42)]
    for path in (left, right):
        fissure(d, path, 11)
    for path in (
        [(9, 0), (14, 7), (23, 14)],
        [(54, 1), (49, 9), (41, 14)],
        [(25, 23), (19, 28), (19, 32)],
        [(40, 25), (44, 31), (42, 35)],
        [(33, 43), (32, 50), (25, 56), (23, 63)],
    ):
        d.line(path, 11, width=2)
    for x, y in [(24, 12), (21, 30), (20, 37), (36, 16), (45, 5), (37, 38), (28, 50), (17, 57)]:
        line(d, 11, x, y, x + 1, y + 1)
    poly(d, 1, 26, 28, 33, 25, 39, 31, 34, 37, 27, 35)
    poly(d, 3, 26, 28, 33, 25, 37, 31, 33, 34, 28, 33)
    line(d, 4, 26, 28, 33, 25, 34, 27)
    line(d, 12, 8, 1, 10, 5)
    line(d, 12, 33, 45, 33, 47)
    return im


def cinders():
    im, d = surface(64)
    fill(im, vaults()[2], 0, 0, 64, 64)
    fissure(d, [(10, 0), (20, 13), (40, 19), (46, 34), (39, 40), (43, 46), (57, 50), (65, 62)], 4)
    fissure(d, [(40, 19), (45, 12), (54, 11), (60, 6), (64, 6)], 3)
    fissure(d, [(0, 49), (18, 42), (22, 35), (32, 33), (39, 40)], 3)
    for x, y in [(15, 6), (36, 16), (45, 31), (20, 39), (40, 42), (55, 48)]:
        line(d, 10, x, y, x + 1, y + 2)
    return im


def throne():
    im, d = surface(128)
    fill(im, remap(flags(), {5: 4, 4: 3, 3: 2, 2: 1}), 0, 0, 128, 64)
    for x in (9, 113):
        for y in (6, 24, 42):
            bevel(d, x - 6, y, x + 10, y + 12, 2, 4, 1, 3)
            diamond(d, x + 2, y + 6, 4, 13)
            diamond(d, x + 2, y + 6, 2, 14)
    # A single long carpet, with two borders, a crest and a frayed hem.
    box(d, 1, 39, 0, 88, 60)
    box(d, 7, 40, 0, 87, 58)
    box(d, 8, 48, 0, 79, 55)
    for x in (43, 84):
        line(d, 14, x, 0, x, 58)
        for y in range(0, 56, 8):
            diamond(d, x, y + 3, 3, 15)
            diamond(d, x, y + 3, 2, 13)
    for x in (49, 78):
        line(d, 9, x, 0, x, 54)
        line(d, 13, x, 47, x, 52)
    for y in (6, 44):
        diamond(d, 64, y, 4, 7)
        diamond(d, 64, y, 2, 14)
    for r, c in [(15, 7), (13, 14), (12, 13), (11, 7)]:
        diamond(d, 64, 25, r, c)
    crest(d, 64, 25)
    line(d, 14, 41, 56, 86, 56)
    for x in range(40, 88, 2):
        y = 60 + (x // 2) % 3
        line(d, 13, x, 58, x, y)
        line(d, 15, x, 58, x, y - 1)
    for x, y in [(49, 41), (53, 46), (70, 10), (72, 49)]:
        line(d, 7, x, y, x + 3, y - 2)
    return im


def throne_roof():
    im, d = surface(128)
    fill(im, vaults()[3], 0, 0, 128, 64)
    for x in (30, 94):
        bevel(d, x - 1, 0, x + 4, 63, 13, 14, 1)
    for y in (14, 46):
        bevel(d, 0, y, 127, y + 3, 13, 14, 1)
    for r, c in [
        (25, 1),
        (23, 4),
        (21, 2),
        (17, 14),
        (15, 13),
        (14, 1),
        (12, 7),
        (8, 8),
        (6, 9),
        (4, 10),
        (2, 11),
    ]:
        diamond(d, 64, 32, r, c)
    for x, y in [(32, 16), (96, 16), (32, 48), (96, 48), (64, 12), (64, 52), (44, 32), (84, 32)]:
        stud(d, x - 2, y - 2)
    return im


if __name__ == "__main__":
    sheet = Image.new("P", (256, 256))
    sheet.putpalette(PALETTE)
    for r, (floor, ceiling) in enumerate(
        [(court, roof), (stairs, hoist), (river, cinders), (throne, throne_roof)]
    ):
        for x, paint in [(0, floor), (128, ceiling)]:
            im = paint()
            assert im.size == (64 if r % 2 == 0 else 128, 64)
            assert 0 not in im.tobytes()
            sheet.paste(im, (x, r * 64))
    sheet.save(OUT / "flats.png", transparency=0, bits=4)
