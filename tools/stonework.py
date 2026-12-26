"""Groundwork's material layers, drawn in the wall sampler's ink space."""
from random import Random


def weather(image, x, w, seed, period=None):
    """Patchy damp, narrow runnels and a grime line at the foot of the wall.

    Limit small-scale variation in repeated bays to reuse their packed stripes.
    Paint signs after this pass to keep their contours clean.
    """
    h = image.height
    span = period or w
    rng = Random(seed)
    field = [[0]*h for _ in range(span)]
    for wide, tall, count in ((11, 15, 1), (3, 22, 2), (4, 3, 4), (1, 2, 9)):
        for _ in range(span*count*h//256):
            u, v = rng.randrange(span), rng.randrange(h)
            strength = rng.choice((-1, -1, 1))
            for i in range(1+rng.randrange(wide)):
                line = field[(u+i) % span]
                for j in range(v, min(h, v+1+rng.randrange(tall))):
                    line[j] += strength

    pixels = image.load()
    for i in range(w):
        line = field[i % span]
        for j, delta in enumerate(line):
            c = pixels[x+i, j]
            if 2 <= c <= 7:
                if j >= h-3:
                    delta -= 2
                elif j >= h-9:
                    delta -= 1
                pixels[x+i, j] = max(1, min(7, c+max(-2, min(1, delta))))


def conduit(p, x, y, h):
    r = p.rect
    r(x+1, y, 6, h, 1)
    r(x, y, 4, h, 3)
    r(x+1, y, 2, h, 5)
    for j in range(y+8, y+h-5, 39):
        r(x-1, j, 6, 5, 2)
        r(x-1, j, 5, 2, 5)
        r(x+2, j+2, 1, 7, 12)


def wires(p, x, y, w, sag):
    for dy, drop, ink in ((3, sag+5, 2), (0, sag, 1), (-3, sag//2, 2)):
        p.line([(x+i, y+dy+4*drop*i*(w-i)//(w*w)) for i in range(w)], ink)


def notice(p, x, y, w, h):
    r = p.rect
    r(x+1, y+2, w, h, 2)
    r(x, y, w, h, 6)
    r(x+1, y+2, w-2, 4, 12)
    for j in range(y+9, y+h-2, 3):
        r(x+2, j, w-4-(j%3), 1, 3)
    r(x, y+h-2, 3, 2, 4)


def crt(p, x, y):
    r = p.rect
    r(x+1, y+1, 13, 12, 1)
    r(x+4, y+10, 6, 3, 4)
    r(x, y, 12, 10, 5)
    r(x+1, y+1, 10, 7, 1)
    r(x+2, y+2, 8, 5, 8)
    r(x+2, y+2, 4, 1, 9)
    r(x+9, y+8, 1, 1, 14)
    r(x-1, y+12, 14, 1, 6)
