"""Market End glasshouse, tram street and tenement court, in Doorway inks."""

if __package__:
    from . import street_props
else:
    import street_props

if __package__:
    from .stonework import conduit, notice, weather, wires
    from .side_art import panels as side_panels
    from .market_art import blinds, light, EXIT
    from .shopfront import Panel, plaster, fan, sign
else:
    from stonework import conduit, notice, weather, wires
    from side_art import panels as side_panels
    from market_art import blinds, light, EXIT
    from shopfront import Panel, plaster, fan, sign

TRAM = '###.##...#..#...#/.#..#.#.#.#.##.##/.#..##..###.#.#.#/.#..#.#.#.#.#...#/.#..#.#.#.#.#...#'
HOTEL = ['#.#/#.#/###/#.#/#.#','###/#.#/#.#/#.#/###','###/.#./.#./.#./.#.','###/#../##./#../###','#../#../#../#../###']


def glazing(p,x,w):
    r=p.rect
    r(x,0,w,128,4)
    for i in range(x,x+w-15,16):
        r(i+1,0,14,108,1)
        for y in (1,31,61):
            r(i+2,y,12,28,8)
            r(i+2,y,12,10,5 if (i//16+y)%4 else 9)
            r(i+5,y,2,28,9)
            p.line([(i+2,y+23),(i+12,y+8)],5,2)
            p.line([(i+2,y+27),(i+12,y+12)],7)
        r(i+1,91,14,15,6)
        r(i+2,93,12,11,3)
    for y in (28,58,105):
        r(x,y,w,5,2)
        r(x,y,w,1,7)
    r(x,120,w,8,2)
    notice(p,x+7,86,18,29)
    weather(p.image,x,w,36)
    light(p,x,54,w)


def tickets(p,x,w):
    glazing(p,x,w)
    r=p.rect
    for u in range(x+2,x+w-21,22):
        r(u,61,20,61,1)
        r(u+1,62,18,58,13)
        r(u+2,64,16,8,15)
        r(u+2,73,16,21,2)
        r(u+3,74,14,17,8)
        r(u+6,76,3,10,10)
        r(u+12,80,3,11,9)
        for j in range(3):
            r(u+3+5*j,96,4,4,15)
        r(u+4,105,12,9,1)
        r(u+5,106,10,2,7)
    r(x,32,w,20,1)
    for u in range(x+3,x+w-34,39):
        p.stamp(u,35,TRAM,2,3,15)


def flats(p,x,w):
    r=p.rect
    plaster(p,x,0,w,128)
    for y in (1,42,83):
        for k,i in enumerate(range(x+2,x+w-18,20)):
            r(i,y,17,31,1)
            for j in (i+1,i+9):
                c=(9,14,4,5,4,3,3)[(k*2+y+j)%7]
                r(j,y+2,7,25,c-1)
                r(j,y+2,7,8,c)
                r(j+1,y+2,1,24,c)
                r(j,y+11,7,2,1)
            for dx in range(0,17,3):
                r(i+dx,y+20,1,12,2)
        r(x,y+19,w,3,2)
        r(x,y+19,w,1,7)
        r(x,y+32,w,7,2)
        r(x,y+32,w,1,6)
    r(x,122,w,6,1)
    conduit(p,x+w-7,0,128)
    wires(p,x,2,w,19)
    weather(p.image,x,w,11)


def hotel(p,x,w):
    flats(p,x,w)
    r=p.rect
    r(x+6,5,22,94,1)
    r(x+7,7,20,89,15)
    r(x+8,9,18,85,12)
    for i,char in enumerate(HOTEL):
        p.stamp(x+11,10+i*17,char,4,3,15)
    r(x,98,w,30,2)
    for i in range(x+6,x+w-12,14):
        r(i,100,12,20,8)
        r(i,100,5,20,9)
        r(i,101,12,3,11)
    light(p,x,93,w,15)


def tram(p,x,w):
    r=p.rect
    r(x,0,w,128,2)
    p.line([(x,14),(x+w-1,14)],6,2)
    p.line([(x+10,42),(x+w-8,27),(x+12,14)],7,2)
    r(x+5,39,w-10,9,6)
    r(x,48,w,64,12)
    r(x,51,w,4,15)
    r(x+2,56,w-4,17,1)
    # High-contrast line number survives the long sight line.
    for i in range(x+5,x+w-30,35):
        p.stamp(i,59,"###.###/#.#...#/#.#..#./#.#..#./###..#.",4,2,15)
    for i in range(x+1,x+w-18,19):
        r(i,74,18,25,1)
        r(i+1,75,16,22,8)
        r(i+1,75,16,8,9)
        r(i+3,75,3,21,10)
        p.line([(i+6,97),(i+14,82)],2,2)
    r(x,99,w,3,14)
    for i in (x+3,x+w-9):
        r(i,104,6,7,15)
        r(i,105,6,4,11)
        r(i,117,7,9,1)
    r(x,112,w,5,6)
    r(x+w//2-4,109,8,13,1)
    weather(p.image,x,w,18)


def washing(p,x,w):
    flats(p,x,w)
    for y in (25,69):
        for j in range(w):
            dy=y+8-(8*(2*j-w)**2//(w*w))
            p.rect(x+j,dy,1,2,1)
            if j%16==7 and j+6<w:
                ink=(11,14,7,9)[(j//16+y//64)%4]
                p.rect(x+j-5,dy,11,9,ink)
                p.rect(x+j-3,dy,7,17,ink)
                p.rect(x+j-3,dy+6,7,2,ink-1)


def meters(p,x,w):
    blinds(p,x,w)
    for i in range(x+3,x+w-26,29):
        p.rect(i+5,0,3,95,2)
        p.rect(i+5,0,1,95,6)
        fan(p,i,22)
        fan(p,i,71)
    light(p,x,58,w,15)


def facades():
    front,back=[],[]
    for x,w,f,b,d in [(120,72,glazing,tickets,-1),(0,72,tickets,glazing,1),
                      (112,80,hotel,flats,-1),(48,40,tram,tram,0),
                      (0,120,washing,flats,1),(88,104,meters,washing,-1),
                      (0,72,flats,meters,1)]:
        for dest,draw in ((front,f),(back,b)):
            p=Panel()
            draw(p,x,w)
            if d:
                sign(p,x+2 if d<0 else x+w-24,77,d<0,11)
            if dest is front:
                street_props.place(p,*street_props.placements().faces["street"].get(len(front),()))
            dest.append(p.columns()[::1 if dest is front else -1])

    return front, back, side_panels([
        ('glass','glass'), ('ticket','glass'), ('flats','hotel'), ('tram','hotel'),
        ('drying','flats'), ('meters','drying'), ('flats','meters'),
    ])


def terminal():
    p=Panel()
    washing(p,0,192)
    street_props.place(p, *street_props.placements().special["terminal/exit"])
    p.rect(60,52,72,76,2)
    p.rect(66,56,60,72,12)
    p.rect(70,86,52,42,1)
    p.rect(74,89,44,39,3)
    p.rect(95,89,2,39,1)
    p.stamp(76,59,EXIT,2,5,15)
    light(p,69,82,54,15)
    return p.columns()
