"""Build the Streetlife miniature set with Blender.
blender -t 4 --background --factory-startup -noaudio --python props.py
"""
from pathlib import Path
import json
import bpy
import numpy as np
from mathutils import Vector, Matrix
from math import pi, cos, sin, radians
from PIL import Image, ImageFilter

out = Path(__file__).resolve().parent
scene = bpy.context.scene
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.name = 'Streetlife'
pal = ['000000','10151c','262d33','40454a','626360','8f8a7d','c7bdab','f3e9d7','173337','285757','558b89','a2d7cf','532d24','965138','d58a50','ffcd89']
rgb = np.array([list(bytes.fromhex(p)) for p in pal],float)
mats = []
for i, col in enumerate(rgb):
    mat = bpy.data.materials.new(f'{i:02d} {pal[i]}')
    mat.diffuse_color = [*(col/255)**2.2, 1.]
    mats.append(mat)

def mesh(col, points, faces):
    start = len(verts)
    verts.extend(points)
    polygons.extend(tuple(start+j for j in f) for f in faces)
    colors.extend([col]*len(faces))

def prism(c, path, y, d):
    n = len(path)
    sides = [((i+1)%n,i,i+n,(i+1)%n+n) for i in range(n)]
    mesh(c,[(x,v,z) for v in (y-d/2,y+d/2) for x,z in path],
        [tuple(range(n)),tuple(reversed(range(n,2*n))),*sides])

def box(c,x,y,z,w,d,h):
    prism(c, [(x-w/2,z-h/2),(x+w/2,z-h/2),(x+w/2,z+h/2),(x-w/2,z+h/2)],y,d)

def rod(c,a,b,r,s=None,n=10):
    a,b=Vector(a),Vector(b)
    v=(b-a).normalized()
    u=v.orthogonal().normalized()
    w=v.cross(u)
    pts=[p+rad*(u*cos(i*2*pi/n)+w*sin(i*2*pi/n)) for p,rad in [(a,r),(b,s or r)] for i in range(n)]
    mesh(c,pts,[tuple(reversed(range(n))),tuple(range(n,2*n))]+[(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)])

def line(c,r,*ps):
    for a,b in zip(ps,ps[1:]): rod(c,a,b,r)

def oval(c,x,y,z,w,d,h,tilt=0):
    n,m=14,8
    pts=[]
    for j in range(m+1):
        v=pi*(j/m-.5)
        for i in range(n):
            u=2*pi*i/n
            a,b=cos(u)*cos(v)*w/2,sin(v)*h/2
            pts.append((x+a*cos(tilt)-b*sin(tilt),y+sin(u)*cos(v)*d/2,z+b*cos(tilt)+a*sin(tilt)))
    mesh(c,pts,[(j*n+i,j*n+(i+1)%n,(j+1)*n+(i+1)%n,(j+1)*n+i) for j in range(m) for i in range(n)])

def ring(c,x,y,z,r,t,start=0,end=360):
    line(c,t,*[(x+r*cos(a),y,z+r*sin(a)) for a in np.linspace(radians(start),radians(end),max(3,1+int((end-start)/10)))])

def disc(c,x,y,z,r,d):
    rod(c,(x,y+d/2,z),(x,y-d/2,z),r,n=24)

def bicycle():
    for x in (-13,13):
        ring(2,x,0,7.6,7,.79)
        ring(6,x,-.28,7.6,6.24,.4)
        for a in np.arange(0,pi,.7854):
            dx,dz=cos(a)*6.25,sin(a)*6.25
            line(5,.12,(x-dx,0,7.6-dz),(x+dx,0,7.6+dz))
        disc(6,x,0,7.6,.91,2.6)
        ring(9,x,0,7.6,8,.7,35 if x>0 else 15,176 if x>0 else 163)
        ring(11,x,-.5,7.6,8,.31,48,125)
    rear=(-13,-.78,7.6)
    seat=(-5,0,17.9)
    crank=(-2,-.8,6.8)
    line(10,.66,rear,seat,crank,rear)
    line(9,.88,crank,(8,0,16.5))
    line(10,.58,seat,(-3,0,14),(8,0,18.6))
    line(5,.66,(13,-1,7.6),(9,-1,14),(7,0,22),(5,-3,23))
    line(2,.64,(3,-3,23),(6,-3,23))
    line(3,.63,seat,(-6,0,20))
    oval(2,-5.3,0,20.5,6,3.8,1.9)
    ring(4,-2,-1.25,6.8,2.3,.55)
    line(6,.45,(-2,-1.6,6.8),(0,-2,4.8))
    box(2,0,-2,4.6,2.9,2,.82)
    box(4,-14,0,16.5,10,4,.8)
    line(4,.44,rear,(-17,-1,16.5))
    box(13,-19,0,15.7,1.6,2,1.6)
    prism(12,[(10,17),(16,17),(18,23),(9,23)],0,6)
    for z in (17,20,23): box(14,13.5,-.12,z,z-13,6.45,.72)
    for x in (11,13.5,16): box(13,x,-3.2,20,.7,.5,6)
    box(15,13.5,0,23.6,9,6,.52)
    oval(7,18,0,17,2,2,2)

def ac():
    line(4,1.2,(10,0,16),(16,0,16),(18,0,14),(18,0,2),(19,-2,1))
    for z in (4,12): box(2,18,0,z,3.2,3,1.2)
    line(2,.48,(8,0,14),(11,0,6),(15,0,3),(16,0,2))
    for x in (-9,9):
        box(3,x,0,9,2,10,2)
        box(3,x,3,12,2,1.5,15)
    box(5,0,0,19,27,8,18)
    box(6,0,-4,19,26,.5,17)
    box(7,0,0,28.2,27.5,8.4,.65)
    disc(3,-4,-4.42,19,7.8,.5)
    disc(1,-4,-4.71,19,6.8,.35)
    for a in range(5):
        u=a*2*pi/5
        oval(4,-4+3.75*cos(u),-5,19+3.75*sin(u),6,.44,3,u+.4)
    for r in (3.5,5.6,7.22): ring(5,-4,-5.4,19,r,.29)
    disc(6,-4,-5.69,19,1.7,.6)
    for z in range(13,23,2): box(3,8,-4.4,z,6,.47,.75)
    box(13,8,-4.4,25,6,.55,2.6)
    box(7,9,-4.72,25,2,.3,.8)
    for z in (12,26):
        for x in (-12,12): box(4,x,-4.42,z,.72,.43,.72)
    for y in (-2,0,2): box(3,13.6,y,19,.32,.64,13)

def boxes():
    for x,y,z,w,d,h,c in [(-6,0,0,16,13,12,13),(8,-1,0,12,12,9,5),(-5,1,12,13,11,11,5),(9,0,9,10,9,8,13),(-7,1,23,11,8,6,13)]:
        f=y-d/2
        box(c,x,y,z+h/2,w,d,h-.5)
        box(14,x,y,z+h-.28,w+.28,d+.3,.66)
        box(15,x-1,y,z+h+.12,2.55,d+.56,.4)
        box(14,x-1,f-.2,z+h*.52,2.55,.62,h-.5)
        box(12,x,f-.35,z+.72,w,.31,.68)
        box(7,x+w*.25,f-.3,z+h*.61,3.8,.53,2.64)
        box(3,x+w*.25,f-.6,z+h*.61,2.45,.25,.75)
        for j in (0,1):box(12,x-w*.38+j*1.45,f-.2,z+h*.62,.64,.42,2.35)
        box(12,x+w/2,y,z+h*.53,.44,d*.44,1.2)

def stools():
    for x,y,h,c in [(-6,1,13,13),(6,-1,10,9)]:
        for i in (-1,1):
            for j in (-1,1):
                line(c,.94,(x+4.5*i,y+3.6*j,.4),(x+3.3*i,y+2.5*j,h))
            box(c,x,y+i*3.4,4,8,.88,1.2)
            box(c,x+4*i,y,4,1,7,1.2)
        rod(c,(x,y,h-1.6),(x,y,h+.5),6,5.6,16)
        rod(c+1,(x,y,h+.5),(x,y,h+1.2),5.6,5.4,16)
        box(2,x,y,h+1.2,2.8,1,.3)

def van():
    box(1,0,0,5,56,21,4)
    prism(6,[(-29,5),(29,5),(29,15),(27,16),(22,17),(15,28),(12,29),(-26,29),(-29,27)],0,24)
    box(7,-7,0,29,40,24,1)
    box(4,0,-12,6,57,.6,3)
    box(9,0,-12,10,58,.6,5)
    box(10,0,-12.2,13,58,.4,1.15)
    box(8,0,-12.2,8,58,.54,1.2)
    for x,w in ((-19,14),(-3,14)):
        box(2,x,-12,21,15.6,.6,10.9)
        box(8,x,-12.5,21,w,.6,9.1)
        box(9,x,-12.85,23.5,w,.25,3.8)
        box(10,x,-12.95,25.3,w,.27,.85)
        prism(9,[(x-6,17),(x-3,17),(x+1,25),(x-2,25)],-13,.26)
    prism(2,[(6,16),(21,16),(14.5,27),(6,27)],-12.3,.7)
    prism(8,[(7,17),(19,17),(14,26),(7,26)],-12.84,.47)
    prism(10,[(8,22),(16,21),(14,25.6),(8,25.6)],-13.15,.35)
    prism(8,[(15.5,27.5),(21.9,17.4),(22.5,17.45),(16,27.5)],0,21.2)
    prism(9,[(15.6,27.5),(19,22.4),(19.6,22.45),(16.4,27.5)],0,21)
    for y in (-8,1):line(1,.48,(22.5,y,17.55),(21,y+7,20))
    box(3,29,0,11,1.5,24,8)
    box(2,29.98,0,12,.7,14,4)
    for z in (11,13):box(5,30.4,0,z,.55,14,.7)
    for sign in (-1,1):
        y=sign*9.5
        box(15,29.9,y,12,1,4.8,4)
        box(7,30.5,y,12.5,.33,4.55,1.75)
    box(1,29,0,6,4.5,25,3.5)
    box(6,31,0,6,1,7,2.8)
    box(4,31.6,0,6,.35,4,.86)
    box(13,-27.7,-12.6,11,2,.5,6)
    box(14,28.5,-12.6,12,2,.5,3)
    for x in (-11,5,21):
        box(3,x,-12.9,12,.54,.44,10.5)
    for x in (-8,8):
        box(2,x,-13,15,3,.55,.78)
    box(3,19,-14,17,2,4,1.5)
    box(2,19,-16,18,3,2.8,3.1)
    box(5,19,-16,19.64,2.7,2.5,.65)
    for x,z,w in ((-25,6,6),(-19,11,2),(-8,7,4),(6,6,1.6),(12,8,3),(26,7,6),(-26,27,2)):
        box(12,x,-13.2,z,w,.42,1)
        box(13,x-w*.3,-13.5,z+.75,w*.45,.33,.81)
    for x in (-19,18.5):
        for y in (10,-11.65):
            disc(1,x,y,5.2,5.35,4)
        ring(3,x,-13.5,5.2,5.7,.7,0,180)
        disc(2,x,-13.9,5.2,4.6,.51)
        disc(5,x,-14.3,5.2,3.25,.46)
        disc(3,x,-14.6,5.2,2.45,.42)
        disc(6,x,-14.96,5.2,1.3,.4)
    for x in (-24,-9,7):box(2,x,0,30.4,1,23,1.7)
    for y in (-10,10):box(3,-8,y,31.6,35,1,1.1)

def person(hide):
    if hide:
        ankles=[(-4,1,2),(1,-2,2)]
        knees=[(6,2,5),(4,-2,12)]
        hips=(-4,0,9)
        shoulder=(1,0,17)
        head=(4,0,20)
        elbows=[(10,1,15),(8,-4,15)]
        wrists=[(6,1,23),(3,-4,22)]
    else:
        ankles=[(4,1,2),(-5,-1,2)]
        knees=[(3,2,11),(-3,-1,11)]
        hips=(0,0,20)
        shoulder=(1,0,31)
        head=(3,0,37)
        elbows=[(5,3,24),(-1,-4,24)]
        wrists=[(10,2,22),(6,-5,21)]
    for i,(x,y,z) in enumerate(ankles):
        line(2,2.45,(hips[0],y,hips[2]),knees[i],(x,y,z))
        rod(8,(x,y,z),(x,y,z+4),2.1)
        oval(1,x+1,y,1.45,7,4.8,3)
        box(4,x+1,y,.65,6,4.5,.8)
    x,y,z=hips
    s,t,u=shoulder
    rod(5,hips,shoulder,4.25,5)
    oval(6,s,0,u,9,10,5.3)
    prism(9,[(x-3,z-4),(x+6,z-5),(s+4,u),(s+1,u)],0,8.4)
    box(8,x+1,0,z,9.5,9,1.64)
    box(10,x+3,-4.25,z-1,4,.6,2.6)
    a,b,h=head
    rod(12,shoulder,head,2.46)
    oval(14,a,0,h,7.8,7.6,9)
    oval(12,a-1,0,h+1.5,7.8,8,6.8)
    oval(14,a+2,-1,h-.55,4,6,5)
    oval(15,a+3.65,-.7,h-.6,2.5,2.7,2.5)
    oval(14,a-.3,-3.65,h-.8,1.9,1.25,2.5)
    box(1,a+2.48,-3.82,h+.25,1.77,.63,1.14)
    box(12,a+3.4,-1.7,h-2,1.65,2.9,.84)
    oval(7,a-.34,0,h+3.1,8,8.37,4.6)
    box(6,a+1.35,0,h+2.38,10,8,1.62)
    box(9,a+2,-4.22,h+2.56,3,.42,1.35)
    for i,(elbow,hand) in enumerate(zip(elbows,wrists)):
        arm=(s,3.9 if i==0 else -3.9,u)
        oval(6,*arm,4.9,5,5.2)
        rod(6,arm,elbow,2.55,1.86)
        rod(14,elbow,hand,1.74,1.25)
        rod(7,elbow,Vector(elbow).lerp(Vector(arm),.22),2.28)
        oval(14,*hand,3.9,3.4,3.9)

def fish():
    for x,y,z,w,d in [(-7,0,0,17,13),(8,-1,0,13,13),(-7,1,7,15,12)]:
        f=y-d/2
        box(6,x,y,z+3.2,w,d,6.1)
        box(5,x,y,z+.75,w+.48,d+.48,1.1)
        box(7,x,y,z+5.4,w+.57,d+.61,1.48)
        box(3,x,y,z+6.25,w-1.6,d-1.6,.46)
        box(3,x,f-.35,z+3.85,4,.63,1.37)
        box(10,x-4,f-.33,z+2.85,2,.73,3.19)
        box(13,x+3,f-.33,z+2,3,.64,1.25)
        if z==0 and x<0: continue
        for i in range(3):
            p,q,r=x+(i%2-1)*1.3,y+3-i*3,z+7.15
            oval(10,p,q,r,10,3,3,.15)
            oval(7,p,q-.54,r-.46,9,2.4,1.93,.12)
            prism(9,[(p-6,r-2),(p-3,r-.6),(p-6,r+1.6)],q,1.64)
            oval(1,p+3,q-1.39,r+.64,1.2,.73,1.2)
            line(11,.66,(p-2,q,r+1.11),(p+2,q,r+1.59))

def scooter():
    for x in (-12,12):
        disc(1,x,0,5.3,5.35,4)
        disc(4,x,-2,5.3,3.37,1)
        disc(2,x,-2.68,5.3,2.5,.48)
        disc(6,x,-3,5.3,1.36,1)
        ring(13,x,0,5.3,6.25,1.3,20,155)
    rod(4,(12,-2.8,5),(10,-2.8,16),.96)
    prism(13,[(-18,8),(-12,6),(6,5),(12,16),(9,21),(4,8),(-3,8),(-4,14),(-14,15)],0,8)
    box(3,0,0,5.66,14,9,1.31)
    oval(14,-11,-3,11,16,4,7)
    oval(13,-11,-4.1,10,15,2.73,5.6)
    oval(2,-10,0,15.55,18,10,4)
    line(5,.52,(-18,-4,15),(-5,-4,15))
    oval(3,-11,-4,5,13,3,3)
    box(5,-11,-5.43,5,9,.61,1.75)
    line(14,1,(6,-4,9),(10,-4,19))
    oval(13,10,0,21,8,8,6)
    oval(15,13,0,21,3.5,6,5)
    oval(7,14,-1,21,1.6,4,3)
    line(3,.9,(10,-2,21),(6,-6,22),(4,-7,22))
    line(4,.41,(7,-6,22),(6,-6,27))
    oval(2,5,-6,27,4,2,3)
    box(3,-16,0,18,9,9,1.2)
    box(8,-16,0,21.4,9,8,6.4)
    box(9,-16,0,24.5,10,9,1.26)
    box(11,-16,-4,21,6,.5,1.7)
    line(3,.6,(-3,-3,6),(-6,-4,.7))

from mathutils.bvhtree import BVHTree
def raster(obj,name,angle,tilt):
    m=obj.data
    turn=Matrix.Rotation(radians(tilt),3,'X') @ Matrix.Rotation(radians(-angle),3,'Z')
    points=[turn @ v.co for v in m.vertices]
    v=np.array(points)
    offset=(v.max(axis=0)+v.min(axis=0))*.5
    factor=min(62/np.ptp(v[:,0]),46/np.ptp(v[:,2]),1.0)
    if name=='vendor': factor=min(1.,factor)
    tree=BVHTree.FromPolygons(points,polygons)
    light=Vector((-.27,-.68,.85)).normalized()
    def shade(f):
        c=colors[f.index]
        if c==1:return c
        normal=turn @ f.normal
        score=normal.dot(light)
        i= -2 if score<-.63 else -1 if score<.04 else 0 if score<.66 else 1
        if c>7:
            lo=8 if c<12 else 12
            if c==lo and i<0:return 2
            return min(lo+3,max(lo,c+i))
        return min(7,max(1,c+i))
    lookup=np.array([shade(f) for f in m.polygons],np.uint8)
    aa=6
    h,w=48*aa,64*aa
    raster=np.zeros((h,w),np.uint8)
    for j in range(h):
        z=offset[2]+(h/2-j-.5)/(aa*factor)
        for i in range(w):
            x=offset[0]+(i+.5-w/2)/(aa*factor)
            hit=tree.ray_cast((x,-100,z),(0,1,0))[2]
            if hit is not None:raster[j,i]=lookup[hit]
    blocks=raster.reshape(48,aa,64,aa).transpose(0,2,1,3)
    coverage=(blocks>0).mean(axis=(2,3))
    mean=rgb[blocks].mean(axis=(2,3))/np.maximum(.01,coverage[:,:,None])
    costs=((mean[:,:,None,:]-rgb[None,None,:,:])**2).sum(axis=3)
    costs[:,:,0]=1e7
    for k in range(1,16):costs[:,:,k]+=680*(1-(blocks==k).mean(axis=(2,3)))
    img=costs.argmin(axis=2).astype(np.uint8)
    solid=coverage>.32
    img[~solid]=0
    adjacent=np.logical_or.reduce([np.roll(solid,d,axis=ax) for d in (-1,1) for ax in (0,1)])
    if name=='bicycle':
        neighbor_count=sum(np.roll(solid.astype(int),d,axis=ax) for d in (-1,1) for ax in (0,1))
        adjacent &= (coverage>.03) | (neighbor_count>1) | (np.indices(adjacent.shape)[0]<21)
    img[adjacent & ~solid]=1
    im=Image.fromarray(img)
    im=im.crop(im.getbbox())
    # Preserve the fish tail, silver belly and eye at the final pixel scale.
    if name=='fish':
        for x,y in ((4,2),(19,10)):
            for j,row in enumerate(('9....899998.', 'a88aabbbb1aa', '9.9ab77777b8', '8..899aaaa8.')):
                for i,val in enumerate(row):
                    if val!='.': im.putpixel((x+i,y+j),int(val,16))
    return im, turn, offset, factor

scene.render.resolution_x=1152
scene.render.resolution_y=864
scene.render.resolution_percentage=100
scene.render.film_transparent=True
scene.render.engine='CYCLES'
scene.cycles.samples=4
scene.view_settings.view_transform='Standard'
bpy.ops.object.camera_add(location=(0,-300,0),rotation=(pi/2,0,0))
cam=scene.camera=bpy.context.object
cam.data.type='ORTHO'
cam.data.ortho_scale=192
cam.data.clip_end=500
bpy.ops.object.light_add(type='SUN',location=(0,-120,140))
sun=bpy.context.object
sun.rotation_euler=Vector((.27,.68,-.85)).to_track_quat('-Z','Y').to_euler()
sun.data.energy=3
scene.world=bpy.data.worlds.new('Diffuse sky')
scene.world.color=(.38,.39,.41)
scene.render.filepath='//miniatures.png'
sheet=Image.new('P',(192,144))
sheet.putpalette(rgb.astype('uint8').tobytes())
rects={}
for i,(name,build,angle,tilt) in enumerate([
    ('bicycle',bicycle,10,8),('ac',ac,18,12),('boxes',boxes,20,14),
    ('stools',stools,-21,16),('van',van,23,10),('vendor',lambda:person(False),22,8),
    ('hiding',lambda:person(True),18,8),('fish',fish,18,18),('scooter',scooter,14,10)
]):
    verts,polygons,colors=[],[],[]
    build()
    model=bpy.data.meshes.new(name)
    model.from_pydata(verts,[],polygons)
    obj=bpy.data.objects.new(name,model)
    scene.collection.objects.link(obj)
    for mat in mats:model.materials.append(mat)
    for p,c in zip(model.polygons,colors):p.material_index=c
    model.update()
    im,turn,off,scale=raster(obj,name,angle,tilt)
    x,y=i%3*64,i//3*48
    obj.matrix_world=Matrix.Translation((x-64-off[0]*scale,0,48-y-off[2]*scale)) @ turn.to_4x4() @ Matrix.Scale(scale,4)
    x+=(64-im.width)//2
    y+=(48-im.height)//2
    sheet.paste(im,(x,y))
    rects[name]=[x,y,im.width,im.height]
    print(name,rects[name],flush=True)
sheet.save(out/'props.png',transparency=0,bits=4)
(out/'props.json').write_text(json.dumps(rects,indent=2)+'\n')
bg=Image.new('RGB',sheet.size,'#686a68')
bg.paste(sheet.convert('RGB'),mask=sheet.point(lambda i:255 if i else 0,'L'))
bg.resize((1152,864),Image.Resampling.NEAREST).save(out/'preview.png')
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(out/'Streetlife.blend'),compress=True)
