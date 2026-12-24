"""Blender master for the runner. +Y is downrange, one Blender unit is two map units."""
from pathlib import Path
from mathutils import Vector
import bpy

out = Path(__file__).resolve().parents[2]/'build/sump07'
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = 'CYCLES'
scene.cycles.samples = 4
scene.cycles.use_denoising = False
scene.cycles.max_bounces = 1
scene.render.film_transparent = True
scene.view_settings.view_transform = 'Standard'
scene.render.resolution_percentage = 100
scene.world = bpy.data.worlds.new('Fill')
scene.world.color = (.53, .65, .8)


def material(name, color):
    m = bpy.data.materials.new(name)
    m.diffuse_color = tuple((c/255)**2.2 for c in bytes.fromhex(color)) + (1,)
    m.use_nodes = True
    m.node_tree.nodes.get("Principled BSDF").inputs["Base Color"].default_value = m.diffuse_color
    return m


ink = material('Kevlar', '12172b')
slate = material('Fatigues', '526985')
steel = material('Steel', 'bfd2ef')
blue = material('Marine', '168aa7')
ice = material('Reflector', '4bffff')
red = material('Scarf', 'ff1749')
gold = material('Brass', 'ffb034')
light = material('Flash', 'fffee1')


def box(name, center, size, mat, axis=None):
    bpy.ops.mesh.primitive_cube_add(size=1)
    ob = bpy.context.object
    ob.name, ob.location, ob.scale = name, center, size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    ob.data.materials.append(mat)
    bevel = ob.modifiers.new('Welt', 'BEVEL')
    bevel.width = min(size)*.29
    bevel.segments = 2
    if axis is not None:
        ob.rotation_euler = axis.to_track_quat('Z','Y').to_euler()
    return ob


def bone(name, a, b, width, mat):
    a, b = Vector(a), Vector(b)
    box(name, (a+b)/2, (width,width,(a-b).length+.05), mat, b-a)


# Each pose has a planted root, a bent leg on the swing side and an opposing arm.
def pose(index):
    near = index >= 14
    sight = index in (13,14,15)
    kick = index == 15
    swap = index == 16
    gait = [0,1,0,-1,0,1,-1,-1,1,0,0,0,0,0,0,0,0][index]
    side = index in (7,8)
    race = index in (5,6)
    plant, tuck = index == 11, index == 12
    low = index == 9
    bend = .60 if low else .34 if index == 10 or plant or tuck else .09 if race else 0
    lean = .52 if low else .26 if plant or tuck or index == 10 else .1 if race else 0
    hip = .94-bend
    neck = 1.67-bend-lean
    dx = -.07 if sight else gait*.05
    reach = .32 if low or race or plant or tuck else .1
    box('Belt',(0,0,hip),(.55,.36,.21),ink)
    bone('Jacket',(0,0,hip+.1),(dx,reach,neck-.17),.5,blue)
    box('Back plate',(dx,reach-.26,neck-.29),(.42,.18,.45),ink)
    box('Battery',(dx,reach-.36,neck-.28),(.28,.05,.25),slate)
    for j in range(2):
        box('Charge',(dx,reach-.4,neck-.3+j*.1),(.20,.04,.047),ice)
    for s in (-1,1):
        stride = gait*s
        lift = .25 if index == (2 if s == 1 else 4) else .44 if race and stride < 0 else 0
        x = s*(.18 + (.24 if side and stride>0 else .08 if race or low else 0))
        y = (.46 if race else .28)*stride if not side else 0
        if low or plant or tuck:
            y = .22*s
            lift = .26 if tuck or (plant and s==1) else 0
        foot = (x,y,.10+lift)
        knee = (s*(.34 if low or tuck else .20),y*.6+.17+bend*.5,(hip+lift)*.53)
        bone('Thigh', (s*.14,0,hip),knee,.235,slate)
        bone('Shin',knee,foot,.18,ink)
        box('Boot',foot,(.215,.37,.18),ink)
        box('Heel',(x,y-.18,.12+lift),(.17,.055,.065),steel)
        box('Pouch',(s*.265,0,hip),(.125,.35,.22),slate)
        shoulder = (dx+s*.30,reach,neck-.13)
        elbow = (dx+s*.395,reach-.12*stride,neck-.45)
        hand = (s*.34,reach+.25-.28*stride,neck-.73)
        if low or tuck:
            hand = (s*.33,reach+.31,neck-.32)
        if plant and s<0:
            hand = (-.42,.46,.15)
        if sight or swap:
            elbow = (s*.43,reach+.13,neck-(.27 if sight else .40))
            hand = (.43 if s>0 else .29,reach+.65,neck+(.14 if kick else -.04))
            if swap:
                hand = (.43,.37,neck-.23) if s>0 else (-.32,-.23,neck-.61)
        bone('Sleeve',shoulder,elbow,.205,blue)
        bone('Bracer',elbow,hand,.175,ink)
        box('Guard',shoulder,(.245,.34,.235),slate)
        box('Tape',(shoulder[0],reach-.17,neck-.11),(.19,.04,.062),ice)
        box('Glove',hand,(.18,.21,.20),steel)
        if s>0:
            gun = Vector(hand)
            axis = Vector((.13,.44,.10 if kick else 0)) if sight else Vector((.1,.2,.38 if swap else -.34))
            bone('Slide',gun,gun+axis,.14,ink)
            bone('Sight',gun+Vector((0,0,.07)),gun+axis+Vector((0,0,.07)),.09,ice)
            if kick:
                box('Flare',gun+axis,(.31,.24,.32),gold)
                box('Core',gun+axis,(.16,.24,.47),light)
        if s<0 and swap:
            box('Magazine',hand,(.105,.12,.39),gold)
    head = (dx+.055,reach,neck+.19)
    box('Helmet',head,(.455,.47,.45),ink)
    box('Crown',(head[0],reach,neck+.31),(.44,.46,.21),slate)
    box('Headband',(head[0],reach-.015,neck+.18),(.48,.5,.102),red)
    box('Receiver',(head[0]+.22,reach-.06,neck+.13),(.116,.25,.246),steel)
    box('Comms',(head[0]+.22,reach-.19,neck+.17),(.07,.05,.096),ice)
    box('Scarf',(dx,reach-.04,neck-.02),(.51,.50,.135),red)
    bone('Tail',(dx-.13,reach-.29,neck),(dx-.36,reach-.42,neck-.32),.115,red)
    bone('Tail',(dx-.36,reach-.42,neck-.32),(dx-.40+.16*gait,reach-.47,neck-.56),.105,red)
    # Preserve crown height when the camera changes lenses.
    return 1.625 if near else 1.125


def point(obj, target):
    obj.rotation_euler = (Vector(target)-obj.location).to_track_quat('-Z','Y').to_euler()


for loc, energy in [((-3,-5,8),3.0), ((4,3,5),4.5)]:
    bpy.ops.object.light_add(type='SUN',location=loc)
    bpy.context.object.data.energy = energy
    point(bpy.context.object,(0,0,0))
bpy.ops.object.camera_add()
cam = scene.camera = bpy.context.object
cam.data.type = 'ORTHO'
scene.render.resolution_x = scene.render.resolution_y = 160
for index in range(17):
    for obj in list(scene.objects):
        if obj.type=='MESH':
            bpy.data.objects.remove(obj,do_unlink=True)
    center = pose(index)
    cam.data.ortho_scale = 1.25 if index>=14 else 2.25
    cam.location = (4.1,-10,center+1.35)
    point(cam,(0,0,center))
    scene.render.filepath = str(out/f'runner{index}.png')
    bpy.ops.render.render(write_still=True)
