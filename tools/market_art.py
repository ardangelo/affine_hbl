"""Market elevations in half-width ink. Sight level is around rows 76–94."""
if __package__:
    from .stonework import conduit, notice, weather, wires
    from .side_art import panels as side_panels
    from .shopfront import Panel
else:
    from stonework import conduit, notice, weather, wires
    from side_art import panels as side_panels
    from shopfront import Panel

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


def fish_sign(p,x):
    p.rect(x,38,44,58,1)
    p.rect(x+1,40,42,54,10)
    p.rect(x+2,42,40,50,8)
    p.stamp(x+5,51,FISH,2,5,11)
    p.rect(x+28,65,3,4,1)


# These spans follow the two ends of each solid, in route order.
def sides():
    return side_panels([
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
