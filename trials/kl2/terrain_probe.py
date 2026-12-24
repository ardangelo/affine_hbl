"""Check the compiled YZ geometry at the terrain turn anchors."""
import json
from fractions import Fraction
from variant import mode, out

assert mode == 'terrain'
world = json.loads((out/'profile/game/generated/doorway.json').read_text())
route = json.loads((out/'route.json').read_text())


def point(vertex):
    v = world['vertices'][vertex]
    return v['z'], v['y']


def edges(room):
    for line in world['linedefs']:
        if room in (line['front_sector'],line['back_sector']):
            yield point(line['v0']), point(line['v1'])


def cross(a,b):
    return a[0]*b[1] - a[1]*b[0]


def sub(a,b):
    return a[0]-b[0], a[1]-b[1]


def visible(room,eye,target):
    # Open ray segment, including the ends of any occluding edge.
    # Check only targets on the local profile before the far portal.
    ray = sub(target,eye)
    for a,b in edges(room):
        edge = sub(b,a)
        det = cross(ray,edge)
        if det:
            t = Fraction(cross(sub(a,eye),edge),det)
            u = Fraction(cross(sub(a,eye),ray),det)
            if 0 < t < 1 and 0 <= u <= 1:
                return False
    return True


def check():
    # Each straight uses the same Z speed as Route. Verify vertical
    # clearance at every step including the two sides of vertical faces.
    starts, anchors = route['starts'],route['anchors']
    lo = anchors[0][0] - starts[0]*64
    zlegs = list(zip([lo]+[b for a,b in anchors],
                     [a for a,b in anchors]+[anchors[-1][1]+24*64]))
    for room,(start,stop) in enumerate(zlegs):
        clearance = []
        for z in range(start,stop+1,64):
            for (za,ya),(zb,yb) in edges(room):
                if za != zb and min(za,zb) <= z <= max(za,zb):
                    y = ya + Fraction((yb-ya)*(z-za),zb-za)
                    clearance.append(abs(y)-384)
        margin = min(clearance)/256
        assert margin > 0, (room,margin)
        print(world['sectors'][room]['id'], 'minimum eye clearance',round(float(margin),3))

    # Samples along the floor beyond the stairs and the face of the
    # second lintel. Use the central vertical slice, with no actor masks.
    for room,a,b,dy in [(0,(13,-3),(22,-3),384),(1,(45,2),(45,7),-384)]:
        a,b = (tuple(v*256 for v in p) for p in (a,b))
        assert (a,b) in edges(room) or (b,a) in edges(room)
        z = anchors[0][room]
        exposed = []
        for i in range(1,256):
            p = tuple(x+(y-x)*i//256 for x,y in zip(a,b))
            # Within the level 78 degree view and blocked in the 80 degree
            # source by real geometry, independently of the warp or lighting.
            if p[0] > z and abs(p[1]-dy)*99 <= 79*(p[0]-z):
                if visible(room,(z,dy),p) and not visible(room,(z,0),p):
                    exposed.append(p)
        if starts[1]-starts[0] == 32:
            assert exposed, (room,'lost disocclusion case')
        if exposed:
            print(world['sectors'][room]['id'], 'newly visible at Y',dy/256,
                  'from',tuple(v/256 for v in exposed[0]),'to',tuple(v/256 for v in exposed[-1]))


def draw_sightlines():
    """Plot two real sightlines through the compiled profile in the default trial."""
    from PIL import Image, ImageDraw, ImageFont

    image = Image.new('RGB',(1504,636),'#0d1525')
    draw = ImageDraw.Draw(image)
    title = ImageFont.truetype('NotoSans-Bold.ttf',32)
    label = ImageFont.truetype('NotoSans-Regular.ttf',23)
    text, grey = '#eef2ff','#acb9ce'
    live, cached = '#5ce2d3','#f490b3'
    draw.text((30,20),'Terrain    /    What the prepared camera misses',font=title,fill=text)
    for i,(name,color) in enumerate([('Prepared eye',cached),('Live eye',live)]):
        x = 1070+222*i
        draw.line((x,45,x+34,45),fill=color,width=4)
        draw.text((x+44,28),name,font=label,fill=color)

    for room,z0,dy,heading in [(0,1,384,'Stair landing'),(1,31,-384,'Low doorway')]:
        left = 30+737*room
        z = route['anchors'][0][room]
        eye = (z,dy)
        base = (z,0)
        def xy(p):
            return left+round((p[0]/256-z0)*35), round(417-p[1]/256*35)
        draw.text((left,89),heading,font=title,fill=text)
        draw.text((left+700,98),f'Y {dy/256:+.2f}',font=label,fill=live,anchor='ra')
        draw.rectangle((left,160,left+700,531),fill='#17243b')
        for k in range(0,21,5):
            x = left+35*k
            draw.line((x,160,x,531),fill='#283750')
            draw.text((x,541),f'{z0+k}',font=label,fill=grey,anchor='ma')
        draw.line((left,417,left+700,417),fill='#44546d',width=2)
        for a,b in edges(room):
            if max(a[0],b[0]) < z0*256 or min(a[0],b[0]) > (z0+20)*256:
                continue
            (x,y),(u,v) = xy(a),xy(b)
            draw.line((max(left,min(x,left+700)),y,max(left,min(u,left+700)),v),fill=grey,width=5)
        target = (15*256,-3*256) if not room else (45*256,1345)
        assert visible(room,eye,target) and not visible(room,base,target)
        for point,color in [(base,cached),(eye,live)]:
            x,y = xy(point)
            draw.line((x,y,*xy(target)),fill=color,width=4)
            draw.ellipse((x-7,y-7,x+7,y+7),fill=color)
        x,y = xy(target)
        draw.ellipse((x-7,y-7,x+7,y+7),fill='#ffda85')
        caption = 'Raising the eye reveals floor beyond the drop.' if not room else 'Lowering the eye reveals more of the far lintel.'
        draw.text((left,584),caption,font=label,fill=text)
    image.save(out/'Sightlines.png')


if __name__ == '__main__':
    import sys
    check()
    if '--plot' in sys.argv and route['starts']==[26,58,90]:
        draw_sightlines()
