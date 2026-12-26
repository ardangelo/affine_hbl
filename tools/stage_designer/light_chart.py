"""Generate an authoring reference for the two baked transfers and depth response."""
from pathlib import Path
import json
import sys
from PIL import Image,ImageDraw,ImageFont

def reference(folder):
    sys.path.insert(0,str(folder/'tools'))
    import shop_lighting as l
    world=json.loads((folder/'game/generated/doorway.json').read_text())
    field=l.Field(world)
    cfg=world['render_plan']['lighting']
    peak=min(31,field.levels[1]+cfg['nearBoost']+cfg['horizontalBoost'])
    entry,exit=(p['side_opening'] for p in world['camera_paths'])
    end=entry['end_wall']/256
    south=field.center-exit['south_pocket']/256-6
    rail=next(line for line in world['linedefs'] if line['id']=='Gallery-bed1')
    recess=field.wall+(world['vertices'][rail['v1']]['z']-world['openings'][0]['z'])/256
    stock_end=field.north+(max(v['z'] for v in world['vertices'])-world['openings'][1]['z'])/256
    out=Image.new('RGB',(810,488),'#10151e')
    draw=ImageDraw.Draw(out)
    def label(x,y,s,n=15,color='#dbebf5'):
        draw.text((x,y),s,fill=color,font=ImageFont.load_default(size=n))
    label(22,15,'Doorway     /     Room light',21)
    label(472,20,'   ·   '.join(f'{k} {v}' for k,v in zip(('Arcade','Gallery','Stock'),field.levels)))
    for col,title in enumerate(('Ambient target','Near plane grades','Far plane grades')):
        x0=22+col*262
        label(x0,58,title,16,'#5be3ce')
        for i in range(240):
            x=i/5-12
            for j in range(232):
                z=stock_end-j/5
                if x<field.wall:
                    if not 0<=z<=end: continue
                elif x>field.shutter+12 or (z>=field.north and x<field.shutter-12) or z<(south if x>=recess else field.center-12):
                    continue
                k=2 if col==1 else 4
                pad=8 if col==2 else 0
                v=field.at(x,z) if not col else field.grade(int((x+16+pad)//k),int((z+2+pad)//k),col==2)
                t=max(0,min(1,(v-14)/16))
                out.putpixel((x0+i,85+j),tuple(round(v) for v in (38+193*t,49+166*t,86+81*t)))
        for a,b,c,d in [(field.wall,0,field.wall,field.center-6),(field.wall,field.center+6,field.wall,end),
                        (field.shutter-12,field.north,field.shutter-2,field.north),
                        (field.shutter+2,field.north,field.shutter+12,field.north)]:
            draw.line((x0+(a+12)*5,85+(stock_end-b)*5,x0+(c+12)*5,85+(stock_end-d)*5),'#0e1118',2)
    label(22,335,'Arcade depth',15,'#5be3ce')
    for j,s in enumerate(('Wall ink 6','Rail top','Actor bank','BG darkening')):
        label(22,367+26*j,s,14)
    for i,d in enumerate([4,8,12,18,24,32]):
        x=166+105*i
        label(x,335,str(d)+' u')
        g=round(128*l.gain(d))
        key=(4*field.levels[0]*g+64)>>7
        wall=l.chromatic(6,l.STOPS[l.nearest(l.STOPS,key/4)])
        top=32+3*(max(1,((field.levels[0]*4+4)*g+128)>>11)-1)
        for j,id in enumerate((wall,top)):
            tone,frac=divmod(id-32,3)
            rgb=[(a*(3-frac)+b*frac+1)//3 for a,b in zip(l.STEEL[tone],l.STEEL[min(8,tone+1)])]
            draw.rectangle((x,370+26*j,x+72,388+26*j),tuple(c*255//31 for c in rgb))
            label(x+77,368+26*j,str(id),12)
        label(x,419,str(11+sum(key>k for k in (56,72,90,104))))
        loss=max(0,peak-((31*g+64)>>7))
        label(x,445,str((loss*16+peak//2)//max(1,peak))+'/16')
    out.save(folder/'room-light.png')
if __name__=='__main__':
    reference(Path(sys.argv[1]).resolve())
