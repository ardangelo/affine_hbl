"""Dusk panorama. One 512-texel turn with overscan at each half-turn."""
from PIL import Image, ImageDraw

# Unused leading slot of each static BG ramp. All ten receive damage wash.
PALETTE = [(6,8,10),(8,10,12),(11,13,15),(14,16,17),(17,18,19),
           (19,20,20),(22,22,21),(24,23,21),(27,25,22),(9,13,14)]


def panorama():
    img = Image.new('L', (512, 56), 32)
    pen = ImageDraw.Draw(img)
    def rect(x,y,w,h,c):
        pen.rectangle((x,y,x+w-1,y+h-1), c)
    def line(c,*p):
        pen.line(p,c)

    for i,y in enumerate((0,17,26,32,35,38,40,42,45)):
        rect(0,y,512,56-y,32+16*i)
    for x,y,c in ((12,27,48),(113,33,64),(62,31,64),(157,26,48),
                  (206,35,80),(251,28,48),(307,32,64),(370,29,48),
                  (444,34,64),(478,25,48)):
        rect(x,y,34,1,c)
        rect(x+11,y-1,15,1,c)
        rect(x+19,y-2,5,1,c)
        rect(x+25,y+2,17,1,c+32)
    # Hazy rear silhouettes and regularly spaced office lights.
    for i,x in enumerate(range(0,512,8)):
        y = (40,42,39,41,43,43,41,44,42)[i%9]
        rect(x,y,8,16,96)
        rect(x,y,2,16,80)
        if i%3:
            rect(x+1,y-1,4,1,96)
            for u in (3,5):
                rect(x+u,y+1,1,1,128)
                rect(x+u,y+3,1,1,128)
    def tower(x,y):
        for u in (x+2,x+8):
            rect(u,y-5,1,6,115)
            rect(u,y-5,1,1,78)
        rect(x+1,y,9,20,114)
        rect(x+2,y+1,7,1,73)
        rect(x+2,y+2,7,1,176)
        rect(x,y+4,11,21,113)
        for u in range(y+4,52,3):
            rect(x,u,11,1,176)
            rect(x+1,u,7,1,74)
            rect(x+2,u,3,1,75)
            rect(x+5,u,1,1,73)
            rect(x+1,u+1,7,1,72)
            rect(x+9,u,1,1,73)
        rect(x+4,y+3,1,20,176)
    def crane(x,y):
        rect(x,y-5,1,18,115)
        rect(x+3,y,1,16,115)
        for u in range(y+2,y+17,4):
            line(115,(x,u),(x+3,u+2),(x,u+4))
        line(116,(x-20,y),(x,y-6),(x+10,y))
        rect(x-22,y,34,2,115)
        for u in range(x-22,x+12,3):
            rect(u,y,2,1,71)
        rect(x+7,y+2,5,2,114)
        rect(x-16,y+2,1,7,116)
        rect(x-17,y+8,2,2,114)
        rect(x-2,y+2,3,3,114)
        rect(x-2,y+2,2,2,79)
        rect(x,y-6,1,1,78)
    def tank(x,y):
        # Pressed steel drum supported by an open truss.
        rect(x+1,y,13,11,114)
        rect(x+3,y-1,9,1,117)
        for u,c in enumerate((114,115,116,117,118,118,117,117,116,115,115,114,113)):
            rect(x+u+1,y+1,1,9,c)
        for v in (y,y+4,y+9):
            rect(x+1,v,13,1,114)
            rect(x+2,v,6,1,116)
        rect(x,y+11,15,1,113)
        for u in (x+2,x+12):
            rect(u,y+11,1,14,114)
        line(114,(x+2,y+12),(x+12,y+18))
        line(114,(x+12,y+12),(x+2,y+18))
        rect(x+8,y-4,1,3,115)
        rect(x+8,y-4,1,1,78)
    def flats(x,y,w):
        rect(x,y,w,24,115)
        rect(x+3,y-2,6,2,115)
        rect(x+w-5,y,5,24,114)
        for j in range(y+1,50,3):
            rect(x,j,w-3,1,116)
            for u in range(x+1,x+w-3,3):
                rect(u,j,2,1,(118,119,79,116,113,117)[(u+5*j//3)%6])
            rect(x+w-3,j,1,1,117)
        rect(x+4,y-5,1,3,114)
        rect(x+4,y-5,1,1,78)
    tower(33,34)
    tower(47,33)
    crane(93,38)
    crane(192,36)
    crane(415,36)
    for x,y,w in ((7,37,14),(114,33,22),(137,31,13),(161,37,16),
                  (239,33,20),(280,30,19),(299,34,14),(343,36,22),
                  (366,34,17),(471,35,16),(489,29,17)):
        flats(x,y,w)
    tank(213,31)
    tank(429,34)
    for x,y in ((318,29),(326,32),(454,30)):
        rect(x,y,4,20,114)
        rect(x+1,y,1,20,116)
        for v in (y,y+4,y+8):
            rect(x,v,4,2,117)
        rect(x+1,y-1,1,1,78)
    for x,y in ((65,37),(151,35),(203,39),(261,36),(391,38),(448,36)):
        rect(x,y,1,13,113)
        rect(x-3,y+2,7,1,114)
        line(114,(x-14,y+3),(x-7,y+4),(x,y+2),(x+9,y+5),(x+16,y+5))
    for i,x in enumerate(range(0,512,16)):
        y=(43,45,47,46,47,46,45,41,42,46,43)[i%11]
        rect(x,y,16,18,114)
        rect(x+2,y-1,7,1,115)
        rect(x,y,16,1,116)
        rect(x+11,y,5,16,113)
        for v in range(y+2,55,3):
            for u in range(1,15,3):
                rect(x+u,v,2,1,(116,117,79,116,176,114,118)[(u+v)%7])
        if i%3==0:
            rect(x+6,y-4,1,5,114)
            rect(x+5,y-3,4,1,114)
    return img


def install(banks, tilemap, limit):
    sky = panorama()
    for b, (lo,hi) in enumerate(((0,4),(4,7)),1):
        tiles={}
        for half in range(2):
            for y in range(lo,hi):
                for x in range(56):
                    u=(x*8+half*256-32)%512
                    tile=sky.crop((u,y*8,u+8,y*8+8)).tobytes()
                    dest=(24+y+half*7)*64+x
                    if tilemap[dest] or 0 in tile:
                        raise ValueError('sky overlaps atlas or contains transparency')
                    index=tiles.setdefault(tile,len(banks[b]))
                    if index==len(banks[b]):
                        banks[b].append(tile)
                    tilemap[dest]=index
        if len(banks[b])>limit:
            raise ValueError(f'panorama exceeds block {b} by {len(banks[b])-limit} tiles')
