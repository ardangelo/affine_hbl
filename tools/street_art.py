"""Market End glasshouse, tram street and tenement court, in Doorway inks."""

if __package__:
    from . import street_props
else:
    import street_props

if __package__:
    from .stonework import conduit, weather, wires
    from .side_art import panels as side_panels
    from .market_art import light, EXIT
    from .shopfront import Panel, plaster
else:
    from stonework import conduit, weather, wires
    from side_art import panels as side_panels
    from market_art import light, EXIT
    from shopfront import Panel, plaster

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


def sides():
    return side_panels([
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
