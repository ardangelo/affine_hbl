"""Indexed shop elevation. Work in 384×128 panel coordinates, ceiling first."""
from math import isqrt


def shopfront():
    columns = [bytearray([2]*128) for _ in range(384)]

    def rect(x, y, w, h, ink):
        if not (0 <= x < x+w <= 384 and 0 <= y < y+h <= 128):
            raise ValueError((x, y, w, h))
        # Align the runs of small cases with the two-texel step at the
        # player stop. Preserve the one-texel contours on the display art.
        if (68 <= x < 172 or 240 <= x < 324) and w <= 100:
            x, w = x & ~1, ((x+w) & ~1) - (x & ~1)
        run = bytes([ink])*h
        for col in columns[x:x+w]:
            col[y:y+h] = run

    def lip(x, y, w):
        rect(x, y, w, 6, 2)
        rect(x, y, w, 3, 4)
        rect(x, y, w, 1, 5)
        rect(x, y+3, w, 1, 3)

    def stock(x, y, books):
        # Aligned feet, irregular heights. Group neighboring cases by hue.
        for width, height, spine, label in books:
            rect(x, y-height, width, height, spine)
            rect(x, y-height, 2, height, 4 if spine != 4 else 3)
            rect(x+1, y-height+3, width-2, 3, label)
            if width >= 8:
                rect(x+2, y-5, width-4, 2, label)
            x += width+1

    def stack(x, y, w):
        for i, (dx, ink) in enumerate(((0, 4), (3, 5), (1, 8))):
            rect(x+dx, y-5*(i+1), w, 4, ink)
            rect(x+dx+3, y-5*(i+1), 4, 4, 3)

    # Suspended canopy and two separate pools of light.
    rect(0, 0, 384, 8, 1)
    rect(0, 10, 384, 6, 3)
    for x,w in ((66,102), (244,72)):
        rect(x, 14, w, 6, 8)
        rect(x+4, 14, w-8, 3, 9)
    rect(0, 96, 384, 32, 1)
    rect(0, 98, 384, 24, 3)

    # Left bay. A deep-set CRT showing sea and headlands, with a deck below.
    rect(6, 28, 58, 55, 3)
    rect(8, 28, 54, 3, 5)
    rect(10, 33, 50, 41, 1)
    rect(13, 37, 44, 33, 8)
    rect(15, 35, 40, 36, 8)
    rect(16, 38, 38, 13, 9)
    rect(16, 50, 38, 4, 6)
    rect(24, 45, 7, 7, 7)
    for i, h in enumerate((7, 5, 3, 3, 2, 3, 6, 10, 8, 12)):
        rect(15+4*i, 56-h, 4, h, 3)
    rect(22, 59, 14, 2, 9)
    rect(26, 64, 6, 2, 9)
    rect(12, 77, 24, 2, 2)
    rect(52, 77, 4, 2, 13)
    rect(10, 84, 50, 10, 4)
    rect(14, 86, 30, 5, 1)
    rect(49, 87, 7, 3, 8)
    lip(0, 94, 66)

    # Left rack. A shallow upper row, stacks, and a gap in the bottom row.
    for y in (42, 68, 94):
        lip(70, y, 98)
    stock(73, 42, [(7,17,3,5),(6,17,4,5),(8,19,8,9),(5,18,8,5),(6,14,3,4)])
    stack(122, 42, 25)
    stock(74, 68, [(10,18,12,5),(6,17,3,4),(6,17,3,5),(9,18,4,6)])
    stock(120, 68, [(6,14,4,5),(7,16,8,5),(8,16,8,9),(6,18,3,4),(6,16,4,5)])
    stack(78, 94, 23)
    stock(109, 94, [(8,16,3,4),(7,16,4,5),(8,14,3,5),(7,18,12,13),(6,18,12,5)])
    rect(134, 68, 17, 4, 8)
    rect(137, 69, 10, 2, 9)

    rect(80, 94, 26, 3, 8)
    rect(84, 94, 16, 2, 9)

    # A framed sunset print. A warm disc behind a stepped skyline, with
    # dark foreground towers and two long reflections across the water.
    rect(172, 13, 68, 87, 1)
    rect(175, 16, 62, 81, 4)
    rect(178, 19, 56, 75, 2)
    rect(178, 40, 56, 25, 12)
    for dy in range(-17, 18):
        dx = isqrt(18*18-dy*dy)
        rect(205-dx, 54+dy, 2*dx+1, 1, 13 if dy<4 else 12)
    rect(178, 46, 27, 2, 12)
    rect(189, 42, 14, 2, 2)
    rect(198, 50, 17, 2, 14)
    for i,h in enumerate((12, 8, 6, 9, 4, 6, 3, 7, 5, 8, 13, 7, 12, 19)):
        rect(178+4*i, 66-h, 4, h, 3)
    for x,w,h in ((178,9,22),(187,6,14),(193,9,7),(202,7,5),(209,9,9),(218,6,19),(224,10,12)):
        rect(x, 71-h, w, h, 1)
    rect(182, 42, 2, 9, 1)
    rect(220, 46, 2, 10, 1)
    rect(198, 72, 18, 3, 12)
    rect(202, 73, 9, 2, 13)
    rect(185, 60, 3, 3, 8)
    rect(221, 55, 2, 6, 8)
    rect(203, 78, 12, 2, 12)
    rect(185, 86, 26, 3, 5)
    rect(215, 86, 8, 3, 8)

    # Right display. Face-out box art above the long shelf of rentals.
    rect(244, 23, 76, 40, 3)
    for x,y,base,accent in ((249,31,8,9),(272,27,12,13),(295,32,4,6)):
        rect(x, y, 20, 61-y, 2)
        rect(x+2, y+2, 16, 58-y, base)
        rect(x+4, y+5, 12, 4, accent)
        rect(x+6, y+12, 8, 7, 3)
        rect(x+3, 55, 14, 4, 2)
    lip(244, 61, 76)
    stock(247, 94, [(7,22,3,4),(9,22,4,6),(6,19,3,5),(7,20,8,9),(6,20,8,5)])
    stack(292, 94, 20)
    lip(244, 94, 76)

    # Different lower cabinets and a freestanding return kiosk.
    for x,w in ((8,52),(74,90),(176,60),(248,68)):
        rect(x, 101, w, 19, 4)
        rect(x, 101, w, 2, 5)
        rect(x+w//2-7, 106, 14, 4, 2)
    rect(177, 102, 58, 18, 3)
    for y in (105,110,115):
        rect(186, y, 40, 2, 2)
    rect(250, 101, 64, 16, 3)
    rect(254, 104, 56, 11, 2)
    rect(256, 104, 52, 3, 8)
    rect(258, 104, 32, 2, 9)
    rect(258, 109, 34, 4, 1)
    rect(300, 109, 6, 3, 13)
    rect(326, 25, 53, 97, 3)
    rect(329, 26, 47, 94, 4)
    rect(331, 30, 43, 34, 1)
    rect(334, 33, 37, 28, 8)
    rect(338, 37, 22, 3, 9)
    rect(338, 44, 14, 3, 9)
    rect(347, 53, 20, 4, 3)
    rect(330, 71, 45, 19, 3)
    rect(333, 74, 39, 10, 1)
    rect(334, 74, 37, 3, 9)
    rect(335, 86, 7, 3, 13)
    rect(333, 98, 39, 20, 3)
    rect(335, 99, 35, 3, 5)
    # Modular bays have different widths. Rearrange them to give each end
    # wall its own silhouette, without duplicating their near texels.
    front = list(map(bytes, columns))
    tv, rack = front[:68], front[68:172]
    cases, kiosk = front[240:324], front[324:]
    return {
        'terminal': front,
        'arcade': kiosk + cases + tv + rack + cases[:68],
        'gallery': kiosk + tv + rack + cases + tv,
    }
