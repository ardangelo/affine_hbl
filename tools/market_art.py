"""Market elevations in half-width ink. Sight level is around rows 76–94."""
from functools import lru_cache
from pathlib import Path
from PIL import Image

if __package__:
    from . import street_props
else:
    import street_props

if __package__:
    from .stonework import conduit, notice, weather, wires
    from .side_art import panels as side_panels
    from .shopfront import Panel, cases, sign
else:
    from stonework import conduit, notice, weather, wires
    from side_art import panels as side_panels
    from shopfront import Panel, cases, sign

FISH = "####.....##/..##########/....###########/..#########.####/....############/..###########/####.....##"
TUBE = "#####/#...#/#####/..#../#####/.#.#./#...#"
ICE = ".##.##./###.###/..###../#######/..###../###.###/.##.##."
EXIT = "####.#...#.###.#####/#.....#.#...#....#../###....#....#....#../#.....#.#...#....#../####.#...#.###...#.."


def blinds(p,x,w):
    r=p.rect
    r(x,0,w,128,2)
    for y in range(16,118,6):
        r(x+2,y,w-4,4,4)
        r(x+2,y,w-4,1,6)
    r(x+2,118,w-4,3,6)
    r(x+w//2-4,106,8,4,2)
    r(x+w//2-3,106,6,1,7)
    conduit(p,x+1,0,128)
    wires(p,x,4,w,21)
    notice(p,x+w-21,56,14,23)
    weather(p.image,x,w,62)


def light(p,x,y,w,ink=11):
    p.rect(x,y,w,7,1)
    p.rect(x+1,y+1,w-2,5,ink-2)
    p.rect(x+3,y+2,w-6,2,ink)


def screens(p,x,w):
    r=p.rect
    r(x,0,w,128,2)
    for a in range(x+1,x+w-21,22):
        for j,y in enumerate((25,50,75)):
            r(a,y-1,21,24,4)
            r(a+1,y,19,19,1)
            c=(8,3,4,12,5,3,3)[(a//22+2*j)%7]
            r(a+2,y+2,17,15,c)
            r(a+2,y+3,17,7,c+1)
            r(a+5,y+5,5,2,c+2)
            r(a+13,y+19,2,2,10)
    r(x,97,w,31,3)
    light(p,x,95,w)
    for a in range(x+2,x+w-9,10):
        r(a,102,8,15,1)
        r(a+1,104,6,12,6)
        r(a+1,107,6,3,12 if a%4 else 8)
    weather(p.image,x,w,27)
    light(p,x,20,w,15)


def bill(p,x,w,ink):
    r=p.rect
    r(x,0,w,128,2)
    for a in range(x,x+w,12):
        r(a,12,1,99,5)
    r(x,45,w,60,ink-3)
    r(x+1,48,w-2,54,1)
    for a in range(x+3,x+w-10,13):
        p.stamp(a,59,TUBE,2,4,ink)
        r(a,92,10,3,ink-1)
    cases(p,x,w)
    light(p,x,43,w,ink)


def canopy(p,x,w,ink):
    r=p.rect
    for j in range(0,w,6):
        c=(12 if ink==13 else 8) if j%12 else 5
        r(x+j,9,min(6,w-j),51,c)
        r(x+j,15,min(6,w-j),5,c-1)
        r(x+j,50,min(6,w-j),6,c-1)
        r(x+j,60,min(6,w-j),5,1)
        r(x+j,60,min(5,w-j),3,c)
    weather(p.image,x,w,49)
    r(x,64,2,62,6)
    r(x+w-2,64,2,62,6)


def lanterns(p,x,w):
    r=p.rect
    r(x,0,w,128,1)
    for i in range(x+4,x+w-9,14):
        r(i+4,0,1,58,6)
        r(i+2,47,6,34,12)
        r(i,51,10,26,13)
        r(i+2,51,5,26,14)
        r(i+3,52,2,21,15)
        r(i,58,10,2,12)
        r(i,70,10,2,12)
        r(i+4,81,2,9,14)
    r(x,92,w,36,3)
    light(p,x,90,w,15)
    for j in range(x+1,x+w-6,7):
        r(j,101,6,21,1)
        r(j+1,103,4,14,(5,9,12)[j%3])
    canopy(p,x,w,13)


def tubs(p,x,w):
    r=p.rect
    r(x,0,w,128,3)
    for a in range(x+1,x+w-21,21):
        for j,y in enumerate((42,69,96)):
            r(a,y,20,26,6)
            r(a,y,20,5,7)
            r(a+1,y+6,18,2,5)
            r(a+6,y+10,8,4,2)
            if (a+j)%2:
                r(a+2,y+17,6,7,9)
    r(x,123,w,5,1)
    weather(p.image,x,w,23)
    for a in range(x+2,x+w-20,21):
        paste(p,4,a,122)


def catch(p,x,w):
    r=p.rect
    r(x,0,w,128,1)
    for a in range(x+2,x+w-12,12):
        r(a,0,2,100,3)
    canopy(p,x,w,9)
    for a in range(x+5,x+w-14,18):
        p.stamp(a,76,FISH,1,2,9)
        r(a+10,79,2,2,11)
    r(x,96,w,32,8)
    light(p,x,94,w)
    for a in range(x+2,x+w-11,12):
        r(a,103,10,18,3)
        r(a,105,10,5,10)
        r(a+1,111,8,4,9)


# Each cell holds a bottom-aligned, 4-bit Blender elevation.
@lru_cache(None)
def elevations():
    with Image.open(Path(__file__).resolve().parents[1]/'gfx/lava-castle/market/lamps.png') as sheet:
        if sheet.mode!='P' or sheet.size!=(320,96) or sheet.getextrema()[1]>15:
            raise ValueError('invalid shop elevations')
        result=Image.new('L',sheet.size)
        result.frombytes(sheet.tobytes())
        return result


def paste(p,slot,x,y):
    source=elevations().crop((64*slot,0,64*slot+64,96))
    p.image.paste(source,(x,y-96),source.point(lambda k:255 if k else 0))


def truck(p,x,w,view=0):
    blinds(p,x,w)
    light(p,x,14,w,12)
    p.rect(x,92,w,36,1)
    paste(p,view,x+(w-54)//2,125)
    # Keep the amber lamps readable even at the distant mip.
    for a in (x+6,x+w-13):
        p.rect(a,96,7,5,14)
        p.rect(a,96,6,2,15)
    p.rect(x+w//2-5,107,10,4,9)


def shelves(p,x,w):
    blinds(p,x,w)
    for i in range(x+1,x+w-29,31):
        paste(p,2,i,121)
    light(p,x,26,w,12)


def fish_sign(p,x):
    p.rect(x,38,44,58,1)
    p.rect(x+1,40,42,54,10)
    p.rect(x+2,42,40,50,8)
    p.stamp(x+5,51,FISH,2,5,11)
    p.rect(x+28,65,3,4,1)


# These spans follow the two ends of each solid, in route order.
def facades():
    front=[]
    back=[]
    for x,w,paint,reverse,arrow in [
        (0,112,screens,blinds,1), (48,48,shelves,blinds,0),
        (104,88,blinds,screens,-1), (0,72,lanterns,blinds,1),
        (72,56,truck,lambda p,x,w:truck(p,x,w,1),0), (104,88,catch,tubs,-1), (0,80,tubs,catch,1)
    ]:
        p=Panel()
        paint(p,x,w)
        if len(front)==0:
            bill(p,0,42,15)
        if len(front)==1:
            paste(p,3,x+3,126)
        if len(front)==2:
            lanterns(p,141,51)
        if len(front)==5:
            fish_sign(p,141)
        if arrow:
            sign(p,x+w-25 if arrow>0 else x+3,77,arrow<0,11 if len(front)%2==0 else 15)
        street_props.place(p,*street_props.placements().faces["market"].get(len(front),()))
        front.append(p.columns())
        q=Panel()
        reverse(q,x,w)
        if arrow:
            sign(q,x+w-25 if arrow>0 else x+3,77,arrow<0,11)
        back.append(q.columns()[::-1])
    return front, back, side_panels([
        ('screen','shutter'), ('lockup','produce'), ('lanterns','shutter'),
        ('lockup','lanterns'), ('shutter','ice'), ('crate','ice'), ('ice','cold'),
    ])


def terminal():
    p=Panel()
    for i in (0,128):
        catch(p,i,64)
        fish_sign(p,i+10)
    blinds(p,64,64)
    p.rect(71,50,50,45,1)
    p.rect(72,52,48,41,8)
    p.stamp(76,59,EXIT,2,5,11)
    light(p,71,90,50)
    return p.columns()
