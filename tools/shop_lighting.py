"""Doorway lighting compiler. Inputs are the folded map and two reaches in world units."""


# Protect the chase camera's bob through 5.5 units before the steeper aisle fade.
KNOTS = ((4,100),(5.5,95),(8,79),(12,61),(18,50),(24,43),(32,38))
# A denser ladder for the dark steel in the twelve backdrop objects.
STEEL = [(1,1,2),(3,4,4),(5,6,6),(8,9,9),(11,12,12),
         (14,15,14),(18,18,17),(22,22,20),(28,27,24)]
PALETTE = [(0,0,0), *STEEL, (4,9,10),(10,18,19),(19,29,29),
           (12,6,3),(22,12,7),(31,23,13)]
# Output IDs per input ink, dark to light. Preserve separation at the toe.
STOPS = (8,12,15,17,20,22,24,26,28,31)

# Each bank spans 25 steel shades and two 11-step neon ramps.
# Quarter-steps across eight steel intervals would overrun the page,
# so retain three substeps per steel tone and five per lamp interval.
RAMPS = (
    (1,1,1,1,1,1,1,1,1,1), (1,1,1,2,2,2,2,2,2,2),
    (2,2,2,2,3,3,3,3,3,4), (2,2,3,3,3,4,4,5,5,5),
    (3,3,3,4,4,5,5,6,6,7), (3,3,4,4,5,6,6,7,8,8),
    (4,5,5,6,7,7,8,8,9,9),
    # Keep the arrow and lamp highlights bright through the 17 stop.
    (10,)*10, (10,)*4+(11,)*6, (10,)*2+(11,)*6+(12,)*2, (11,)*3+(12,)*7,
    (13,)*10, (13,)*4+(14,)*6, (13,)*2+(14,)*6+(15,)*2, (14,)*3+(15,)*7,
)

def chromatic(source, stop):
    if source == 0:
        return 0
    if source <= 7:
        # Interpolate the authored steel values through ten depth grades.
        return 32 + round((source-1)*4*(0.20+0.80*stop/31))
    # Preserve ink identities. Cyan is 8..11 and warm neon is 12..15.
    first = 8 if source < 12 else 12
    tone = source-first
    if tone == 0:
        value = 0
    elif tone == 1:
        value = round(5*max(0, min(1, (stop-12)/12)))
    elif tone == 2:
        value = min(10, round(2 + 8*(stop-8)/20))
    else:
        value = min(10, 5+round(5*(stop-8)/9))
    return (57 if first == 8 else 68) + value


def gain(d):
    for (a,x),(b,y) in zip(KNOTS,KNOTS[1:]):
        if d <= b:
            return (x+(y-x)*max(0,d-a)/(b-a))/100
    return KNOTS[-1][1]/100

def smooth(d,r):
    t = min(1,max(0,d/r))
    return 1-t*t*(3-2*t)

def nearest(values,v):
    return min(range(len(values)),key=lambda i:abs(values[i]-v))

class Field:
    def __init__(self,world):
        self.reach = world['render_plan']['lighting'].get('doorwayReach')
        if self.reach is None:
            raise ValueError("Doorway requires doorwayReach in the lighting settings")
        self.levels = tuple(s['light_level'] for s in world['sectors'])
        a,b = world['camera_paths']
        g,h = world['openings']
        step = -a['left'][0][1]
        self.wall = (g['z']-a['end']+step)/256
        self.center = (a['start']+step)/256
        self.shutter = self.wall+(b['start']-g['z']+step)/256
        self.north = self.center+(step+h['z']-b['end'])/256
        self.widths = (g['right']/256,h['right']/256)
        if self.widths != (2,2) or g['left']!=-g['right'] or h['left']!=-h['right']:
            raise ValueError('Expected the two centered Doorway apertures')
        self.grades = sorted(set([*self.levels,*[(x+y)/2 for x,y in zip(self.levels,self.levels[1:])]]))

    def transfer(self,i,d,u):
        reach = self.reach[i]
        if not reach:
            return 0
        r = reach if d>=0 else 2
        # Clamp the footprint at the solid jamb on the partition.
        w = smooth(abs(d),r)*smooth(abs(u)-self.widths[i]+.5,.5+.35*abs(d))
        return (self.levels[i]-self.levels[i+1])*.5*w

    def at(self,x,z):
        room = 0 if x<self.wall else 1 if z<self.north else 2
        a = self.transfer(0,x-self.wall,z-self.center)
        b = self.transfer(1,z-self.north,x-self.shutter)
        return self.levels[room]+(-a,a-b,b)[room]

    def grade(self,x,y,far):
        k = 4 if far else 2
        # The far bank has a 16-texel margin on each axis (8 world units).
        pad = 8 if far else 0
        v = self.at((x+.5)*k-16-pad,(y+.5)*k-2-pad)
        return self.grades[nearest(self.grades,v)]

    def emit(self,emit_array, *, spectrum=True):
        lines = ['namespace rooms {']
        def table(name,values):
            lines.extend(emit_array(name,'uint8_t',list(values)))
        table('ambient',(4*v for v in self.levels))
        table('gain',(round(128*gain(d/2)) for d in range(65)))
        table('grade',(16*nearest(STOPS,k/4) for k in range(128)))
        lines.extend(['#ifdef SYS_GBA','__attribute__((section(".iwram")))','#endif'])
        if spectrum:
            inks = [chromatic(i, level) for level in STOPS for i in range(16)]
            table('ink',inks)
            lines.extend(['#ifdef SYS_GBA','__attribute__((section(".ewram")))','#endif'])
            table('sideInk',(v+shift if v else 0 for shift in (48,96) for v in inks))
            # One spare per 48-entry orientation. Only the marquee and
            # the two stair cheeks route source paint 12 to these slots.
            rose = inks.copy()
            for i, stop in enumerate(STOPS):
                rose[16*i+12] = 79 if stop <= 12 else 127 if stop < 20 else 175
            lines.extend(['#ifdef SYS_GBA','__attribute__((section(".ewram")))','#endif'])
            table('rentalInk', rose)
        else:
            table('ink',(v for row in zip((0,)*10,*RAMPS) for v in row))
        for i,name in enumerate(('archLight','doorLight')):
            # One-unit longitudinal bins and mirrored half-widths. Zero is
            # sampled separately on both sides to keep the center continuous.
            def value(side,d,u):
                delta = self.transfer(i,d if side else -d,u)
                return round(4*(self.levels[i+side]+(delta if side else -delta)))
            table(name,(value(side,d,u) for side in (0,1)
                        for d in range(8 if side else 2) for u in range(8)))
        return lines+['}']

def pack(colors):
    return [r+32*g+1024*b for r,g,b in colors]
