"""Doorway lighting compiler. Inputs are the folded map and two reaches in world units."""


KNOTS = ((4,100),(8,94),(12,84),(18,71),(24,60),(32,50))
# A denser ladder for the dark steel in the twelve backdrop objects.
STEEL = [(1,1,2),(3,2,4),(4,4,6),(6,5,8),(8,7,10),
         (10,9,12),(13,12,15),(17,16,19),(25,24,27)]
PALETTE = [(0,0,0), *STEEL, (2,9,12),(5,19,22),(19,30,31),
           (12,3,8),(23,6,13),(31,18,22)]
# Output IDs per input ink, dark to light. Preserve separation at the toe.
STOPS = (8,12,15,17,20,22,24,26,28,31)
RAMPS = (
    (1,1,1,1,1,1,1,1,1,1), (1,1,1,2,2,2,2,2,2,2),
    (2,2,2,2,3,3,3,3,3,4), (2,2,3,3,3,4,4,5,5,5),
    (2,3,3,4,4,5,5,6,6,7), (3,3,4,4,5,6,6,7,8,8),
    (4,5,5,6,7,7,8,8,9,9),
    (10,)*10, (10,)*6+(11,)*4, (10,)*3+(11,)*6+(12,), (11,)*5+(12,)*5,
    (13,)*10, (13,)*6+(14,)*4, (13,)*3+(14,)*6+(15,), (14,)*5+(15,)*5,
)

def gain(d):
    for (a,x),(b,y) in zip(KNOTS,KNOTS[1:]):
        if d <= b:
            return (x+(y-x)*max(0,d-a)/(b-a))/100
    return .5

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
        self.cache = {}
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

    def emit(self,emit_array):
        lines = ['namespace rooms {']
        def table(name,values):
            lines.extend(emit_array(name,'uint8_t',list(values)))
        table('ambient',(4*v for v in self.levels))
        table('gain',(round(128*gain(d/2)) for d in range(65)))
        table('grade',(16*nearest(STOPS,k/4) for k in range(128)))
        lines.extend(['#ifdef SYS_GBA','__attribute__((section(".iwram")))','#endif'])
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

def tint(group,x,y,field,ramp,col):
    near,far = (field.grade(x,y,k) for k in (False,True))
    def tile(raw,level):
        key = raw,level,col
        if key in field.cache:
            return field.cache[key]
        def convert(i):
            # Use the unshaded, native artwork. Quantize to a static BG bank.
            target = [c*level*(1.26 if col else 1.55)/28 for c in ramp[i]]
            return min(ramp,key=lambda j:sum((u-v)**2 for u,v in zip(target,ramp[j])))
        lookup = {i:convert(i) for i in set(raw)}
        field.cache[key] = bytes(lookup[i] for i in raw)
        return field.cache[key]
    return tuple(tile(raw,near if b else far) for b,raw in enumerate(group))
