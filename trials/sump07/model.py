"""Blender source for the pump station warden. One shared suit, two arm poses."""
from pathlib import Path
from math import pi
import bpy
from mathutils import Vector

out = Path(__file__).resolve().parents[2] / "build/sump07"
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = 'CYCLES'
scene.cycles.samples = 6
scene.cycles.use_denoising = False
scene.cycles.max_bounces = 2
scene.render.film_transparent = True
scene.render.resolution_percentage = 100
scene.view_settings.view_transform = 'Standard'
scene.world = bpy.data.worlds.new('Night fill')
scene.world.color = (.42, .48, .66)

def material(name, rgb, glow=0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    shader = m.node_tree.nodes.get('Principled BSDF')
    color = tuple((v/255)**2.2 for v in bytes.fromhex(rgb)) + (1,)
    m.diffuse_color = color
    shader.inputs['Base Color'].default_value = color
    shader.inputs['Roughness'].default_value = .54
    if glow:
        shader.inputs['Emission Color'].default_value = color
        shader.inputs['Emission Strength'].default_value = glow
    return m

rubber = material('Gasket', '121422')
denim = material('Ballistic nylon', '425272')
steel = material('Gunmetal', '8399b8')
paint = material('Rescue vermilion', 'f74713')
tape = material('Signal yellow', 'ffad24')
light = material('Reflective piping', 'ffedbb', .28)
cyan = material('Arc glass', '37fafa', 1.6)
red = material('Pulse diode', 'ff1355', 1.5)

def group(name):
    return bpy.data.collections.new(name)

suit = group('01 / Shell and boots')
ready = group('02 / Rifle ready')
swap = group('03 / Magazine change')
parts = suit

def solid(name, center, size, mat, bevel=.03, axis=None, tube=False):
    if tube:
        bpy.ops.mesh.primitive_cylinder_add(vertices=12, radius=.5, depth=1)
    else:
        bpy.ops.mesh.primitive_cube_add(size=1)
    obj = bpy.context.object
    obj.name = name
    obj.location = center
    obj.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if axis is not None:
        obj.rotation_euler = Vector(axis).to_track_quat('Z','Y').to_euler()
    obj.data.materials.append(mat)
    if bevel:
        edge = obj.modifiers.new('Edge breaks','BEVEL')
        edge.width = min(bevel, min(size)*.44)
        edge.segments = 2
        edge.harden_normals = True
    scene.collection.objects.unlink(obj)
    parts.objects.link(obj)
    return obj

def link(name, a, b, w, mat, d=None, tube=False):
    axis = Vector(b)-Vector(a)
    return solid(name, Vector(a)+axis*.5, (w, d or w, axis.length), mat, w*.21, axis, tube)

solid('Pelvis',(0,0,.89),(.61,.42,.33),denim,.105)
solid('Jacket',(0,0,1.28),(.66,.44,.65),paint,.115)
solid('Flak vest',(0,.17,1.29),(.55,.21,.51),rubber,.09)
solid('Overplate',(0,.262,1.39),(.40,.055,.19),steel)
solid('Callsign',(0,.299,1.4),(.22,.02,.055),light)
solid('Harness',(0,0,1.0),(.70,.51,.145),rubber)
solid('Buckle',(0,.26,1.0),(.15,.035,.10),steel)
solid('Breathing unit',(0,-.286,1.36),(.50,.23,.60),rubber,.075)
solid('Battery',(0,-.41,1.37),(.4,.07,.35),paint)
for i in range(3):
    solid('Pack vent',(0,-.45,1.30+i*.065),(.29,.02,.032),rubber)
solid('Battery indicator',(0,-.45,1.48),(.20,.02,.04),cyan)
link('Antenna',(.22,-.34,1.55),(.24,-.37,1.98),.027,rubber,tube=True)
for s in (-1,1):
    x=s*.283
    f=.117*s
    hip=(s*.168,0,.91)
    knee=(x,.097+f,.52)
    heel=(s*.34,f-.08,.16)
    link('Thigh',hip,knee,.29,denim,.32)
    link('Shin',knee,heel,.22,rubber,.25)
    solid('Boot',(heel[0],f+.016,.136),(.263,.43,.214),denim,.06)
    solid('Sole',(heel[0],f+.016,.046),(.285,.455,.089),rubber)
    solid('Shin guard',(heel[0],f+.073,.326),(.20,.111,.23),steel)
    solid('Ankle tape',(heel[0],f+.11,.302),(.224,.054,.053),tape)
    solid('Knee cup',(x,.212+f,.538),(.25,.158,.238),rubber,.06)
    solid('Knee insert',(x,.282+f,.538),(.16,.064,.136),paint)
    solid('Cargo',(s*.341,.01+f*.6,.732),(.146,.26,.24),steel)
    solid('Pocket',(s*.246,.258,1.033),(.16,.11,.205),denim)
    link('Vest strap',(s*.213,.22,1.35),(s*.297,.158,1.571),.109,tape)
    solid('Pauldron',(s*.406,-.005,1.49),(.33,.52,.33),paint,.112)
    solid('Epaulette',(s*.42,.01,1.608),(.31,.43,.125),tape,.047)
    solid('Shoulder stripe',(s*.445,.005,1.47),(.286,.533,.068),light)
    link('Oxygen tank',(s*.28,-.28,1.12),(s*.28,-.28,1.63),.14,steel,tube=True)
solid('Collar',(0,0,1.649),(.56,.47,.198),rubber,.08)
solid('Helmet shell',(0,.018,1.906),(.566,.56,.492),paint,.166)
solid('Crown stripe',(0,.024,2.125),(.133,.419,.059),tape)
solid('Face seal',(0,.232,1.867),(.54,.236,.363),rubber,.103)
solid('Shield',(0,.348,1.941),(.481,.102,.134),cyan,.036)
solid('Brow',(0,.272,2.043),(.588,.252,.081),tape)
solid('Filter',(0,.354,1.775),(.197,.133,.16),steel)
for i in range(3):
    solid('Gill',(0,.423,1.725+.047*i),(.145,.01,.019),rubber)
for s in (-1,1):
    solid('Ear seal',(s*.282,0,1.888),(.093,.219,.259),rubber)
    solid('Ear stripe',(s*.33,0,1.896),(.028,.14,.101),tape)
    link('Respirator',(s*.174,.26,1.78),(s*.198,.376,1.78),.143,paint,tube=True)

def arm(s, elbow, hand):
    link('Sleeve',(s*.418,.052,1.48),elbow,.25,paint)
    solid('Elbow',elbow,(.253,.23,.23),denim,.069)
    link('Cuff',elbow,hand,.20,paint)
    link('Cuff stripe',Vector(elbow).lerp(Vector(hand),.57),
         Vector(elbow).lerp(Vector(hand),.78),.213,tape)
    solid('Glove',hand,(.186,.205,.20),rubber,.057)

for changing, parts in enumerate((ready,swap)):
    grip = Vector((.18,.414,1.27))
    aim = Vector((-.86,.12,.5) if changing else (-.72,.68,.075)).normalized()
    barrel = grip+Vector((0,0,.127))
    arm(1,(.541,.24,1.21),grip)
    if changing:
        arm(-1,(-.61,.098,1.118),(-.51,.37,.967))
        link('Fresh clip',(-.51,.37,.88),(-.558,.37,1.196),.139,tape)
        solid('Clip cap',(-.558,.37,1.196),(.14,.118,.056),light)
    else:
        arm(-1,(-.438,.276,1.055),barrel+aim*.497-Vector((0,0,.077)))
    def rail(name, start, end, size, mat, dz=0, tube=False):
        a=barrel+Vector((0,0,dz))
        link(name,a+aim*start,a+aim*end,size,mat,tube=tube)
    rail('Stock',-.432,-.059,.135,denim)
    rail('Receiver',-.095,.34,.196,rubber)
    rail('Fore-end',.34,.621,.151,steel)
    rail('Barrel',.605,.829,.084,rubber,tube=True)
    rail('Brake',.789,.924,.132,steel,tube=True)
    rail('Hot ring',.824,.898,.144,red,tube=True)
    rail('Top rail',-.032,.54,.064,light,.111)
    rail('Sight',.046,.162,.073,red,.173)
    if not changing:
        top = barrel+aim*.21
        link('Magazine',top,top+Vector((-.038,0,-.32)),.119,denim)

def instance(name, collection, location, angle):
    obj=bpy.data.objects.new(name,None)
    obj.instance_type='COLLECTION'
    obj.instance_collection=collection
    obj.location=location
    obj.rotation_euler.z=angle
    scene.collection.objects.link(obj)
    return obj

step=2.4
for row, pose in enumerate((ready,swap)):
    for index in range(8):
        pos=((3.5-index)*step,0,(1-row)*step)
        for part in (suit,pose):
            instance(f'{row} / {index} / {part.name}',part,pos,index*pi/4)

def look(obj, target):
    obj.rotation_euler=(Vector(target)-obj.location).to_track_quat('-Z','Y').to_euler()

for loc,power,color in [((4,5,8),3.3,(1,.89,.8)),((-4,-3,3),5.0,(.35,.89,1))]:
    bpy.ops.object.light_add(type='SUN',location=loc)
    sun=bpy.context.object
    sun.data.energy=power
    sun.data.color=color
    sun.data.angle=.17
    look(sun,(0,0,0))
bpy.ops.object.camera_add(location=(0,12,2.25))
cam=scene.camera=bpy.context.object
cam.data.type='ORTHO'
cam.data.ortho_scale=8*step
look(cam,(0,0,2.25))
scene.render.resolution_x=2048
scene.render.resolution_y=512
scene.render.filepath='//reference.png'
# Collection instances on the sheet reference these editable source objects.
for name, pose in [('Workshop / Watch',ready), ('Workshop / Reload',swap)]:
    workshop = bpy.data.scenes.new(name)
    workshop.collection.children.link(suit)
    workshop.collection.children.link(pose)
    workshop.world = scene.world
    for lamp in scene.objects:
        if lamp.type == 'LIGHT':
            workshop.collection.objects.link(lamp)
    closeup = cam.copy()
    closeup.data = cam.data.copy()
    closeup.location = (3,8,2.1)
    look(closeup,(0,0,1.05))
    closeup.data.ortho_scale = 2.75
    workshop.collection.objects.link(closeup)
    workshop.camera = closeup
    workshop.render.engine = 'CYCLES'
    workshop.cycles.samples = 16
    workshop.render.resolution_x = workshop.render.resolution_y = 640
    workshop.render.film_transparent = True
    workshop.view_settings.view_transform = 'Standard'
scene.name = 'Turntable sheet'
for area in bpy.context.screen.areas:
    if area.type=='VIEW_3D':
        area.spaces.active.shading.color_type = 'MATERIAL'
        area.spaces.active.overlay.show_overlays = False
        area.spaces.active.region_3d.view_perspective='CAMERA'
bpy.ops.wm.save_as_mainfile(filepath=str(out/'Warden.blend'),compress=True)
bpy.ops.render.render(write_still=True)
