"""Author the L01 cast. +Y is downrange, +Z is up."""
from math import radians, cos, sin
from pathlib import Path
import sys

import bpy
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Vector, Quaternion

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))
from skin import MODELS, bind
from weapons import PROPS, append_prop, attach
from runner_poses import ACTIONS, CLOSE, GUARDS, KITS, action_id, frame, layout, source_id

OUT = HERE.parents[1] / 'build/runner'
Z = Vector((0, 0, 1))


def material(name, color):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = tuple((c / 255)**2.2 for c in bytes.fromhex(color)) + (1,)
    mat.use_nodes = True
    mat.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = mat.diffuse_color
    return mat


def setup():
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 16
    scene.cycles.seed = 0
    scene.cycles.use_animated_seed = False
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 1
    scene.cycles.transparent_max_bounces = 20
    scene.render.use_persistent_data = True
    scene.render.film_transparent = True
    scene.view_settings.view_transform = 'Standard'
    scene.render.resolution_percentage = 100
    scene.render.resolution_x = scene.render.resolution_y = 160
    scene.world = bpy.data.worlds.new('Fill')
    scene.world.color = (.76, .82, .93)
    scene.frame_end = GUARDS[-1][2]+1
    scene.render.fps = 8
    for loc, energy in [((-3, -5, 5), 4.0), ((4, 3, 4), 4.5), ((-4, 2, 2), 2.5)]:
        bpy.ops.object.light_add(type='SUN', location=loc)
        sun = bpy.context.object
        sun.data.energy = energy
        sun.rotation_euler = (-sun.location).to_track_quat('-Z', 'Y').to_euler()
    bpy.ops.object.camera_add()
    scene.camera = bpy.context.object
    scene.camera.data.type = 'ORTHO'
    camera(22, False)


def camera(angle, close):
    cam = bpy.context.scene.camera
    if close:
        # Open up the barrel silhouette and clear the rail behind the sight.
        angle = 34
    center = 1.625 if close else 1.09
    cam.data.ortho_scale = 1.25 if close else 2.395
    x, y = (4.1, -10) if angle == 22 else (10.81*sin(radians(angle)), -10.81*cos(radians(angle)))
    cam.location = (x, y, center + (3.7 if close else 1.35))
    cam.rotation_euler = (Vector((0, 0, center)) - cam.location).to_track_quat('-Z', 'Y').to_euler()
    if close:
        cam.location += cam.rotation_euler.to_matrix() @ Vector((.260, .055, 0))


def control(name, parent=None, point=(0, 0, 0), length=.1):
    bone = rig.data.edit_bones.new(name)
    if parent:
        bone.parent = rig.data.edit_bones[parent]
    bone.head = Vector(point) + (bone.parent.head if parent else Vector())
    bone.tail = bone.head + Vector((0, length, 0))
    return name


def constraint(name, kind, target):
    c = rig.pose.bones[name].constraints.new(kind)
    c.target, c.subtarget = rig, target
    return c


WEAPONS = KITS + ('SMG',)  # The compact fourth prop is guard-only.
# Right-eye centers relative to the head bone, from lashes and eye surfaces.
EYES = {'Lynch': (.055, .187, .194), 'Roof-01': (.051, .169, .191),
        'Electro-04': (.052, .155, .185)}


def skeleton():
    bpy.ops.object.mode_set(mode='EDIT')
    control('Pelvis')
    control('Chest', 'Pelvis')
    control('Grip')
    control('Support')
    control('Plant')
    control('Left glove')
    links = [('Jacket', 'Pelvis', 'Chest', (0, 0, .91), (0, 0, 1.55))]
    control('Neck', 'Chest')
    control('Head', point=(0, 0, 1.55))
    for side in ('.L', '.R'):
        sign = 1 if side == '.R' else -1
        control('Hip'+side, 'Pelvis', (sign*.14, 0, 0))
        control('Shoulder'+side, 'Chest', (sign*.265, 0, -.08))
        for joint in ('Foot', 'Knee', 'Elbow'):
            control(joint+side)
        hip = (sign*.115, 0, .91)
        knee = (sign*.115, .018, .48)
        ankle = (sign*.115, 0, .10)
        shoulder = (sign*.255, 0, 1.47)
        elbow = (sign*.487, -.02, 1.20)
        palm = (sign*.69, .045, 1.02)
        control('Shoe'+side, point=ankle)
        links.extend([('Thigh'+side, 'Hip'+side, 'Knee'+side, hip, knee),
                      ('Shin'+side, 'Knee'+side, 'Foot'+side, knee, ankle),
                      ('Sleeve'+side, 'Shoulder'+side, 'Elbow'+side, shoulder, elbow),
                      ('Bracer'+side, 'Elbow'+side, 'Grip' if sign > 0 else 'Left glove', elbow, palm)])
    for name, _, _, a, b in links:
        bone = rig.data.edit_bones.new(name)
        bone.head, bone.tail = a, b
    control('Spare')
    for kit, prop in enumerate(PROPS[1:], 1):
        for name in ('Support', 'Muzzle', 'Port', 'Sight', 'Stock', 'Magazine'):
            if getattr(prop, name.lower()) is not None:
                control(WEAPONS[kit]+'.'+name, 'Grip', prop.socket(name))
    bpy.ops.object.mode_set(mode='OBJECT')
    constraint('Head', 'COPY_LOCATION', 'Neck')
    for name, target in [('Shoe.L', 'Foot.L'), ('Shoe.R', 'Foot.R')]:
        constraint(name, 'COPY_TRANSFORMS', target)
    for name, start, end, _, _ in links:
        constraint(name, 'COPY_LOCATION', start)
        stretch = constraint(name, 'STRETCH_TO', end)
        stretch.rest_length = rig.data.bones[name].length
        stretch.volume = 'NO_VOLUME'
    constraint('Left glove', 'COPY_LOCATION', 'Support')
    for target in ['Plant'] + [kit+'.Support' for kit in WEAPONS[1:]]:
        constraint('Left glove', 'COPY_LOCATION', target).name = target


def box(parent, name, center, size, mat, *, group):
    mesh = bpy.data.meshes.new(name)
    verts = [(x*size[0]/2, y*size[1]/2, z*size[2]/2)
             for z in (-1, 1) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    mesh.from_pydata(verts, [], [(3, 2, 1, 0), (4, 5, 6, 7)] +
                     [(i, (i+1)%4, (i+1)%4+4, i+4) for i in range(4)])
    ob = bpy.data.objects.new(name, mesh)
    attach(ob, rig, parent, groups[group], center)
    mesh.materials.append(mat)
    bevel = ob.modifiers.new('Welt', 'BEVEL')
    bevel.width = min(size)*.29
    bevel.segments = 2


def flash(name, size):
    """A tapered burst with an incandescent center, anchored to the muzzle."""
    mesh = bpy.data.meshes.new(name+' flash')
    verts = [(0, 0, 0), (0, size*.68, 0)]
    faces = []
    for i in range(16):
        length = size * (.24 if i%2 else .67 if i%4 else .86)
        a = radians(22.5*i + 8)
        verts.append((length*cos(a), size*.26, length*sin(a)))
        j, k = 2+i, 2+(i+1)%16
        faces.extend([(0, j, k), (1, k, j)])
    mesh.from_pydata(verts, [], faces)
    mesh.materials.append(gold)
    ob = bpy.data.objects.new(name+' flash', mesh)
    attach(ob, rig, name+'.Muzzle', groups[name+' fire'], (0, 0, 0))
    box(name+'.Muzzle', 'Core', (0, size*.26, 0),
        (size*.54, size*.68, size*.61), light, group=name+' fire')


def weapon(kit):
    name, prop = WEAPONS[kit], PROPS[kit]
    append_prop(prop, rig, groups[name], groups[name+' load'])
    if kit == 1:
        # The pistol's magazine base is part of the grip mesh.
        box('Spare', 'M9 spare', (0, 0, 0), (.042, .055, .17), steel, group=name+' load')
    if kit < len(KITS):
        flash(name, (.18, .18, .22)[kit-1])


def reach_elbow(side, shoulder, wrist, pole):
    """Solve the supported reach with the actual sleeve and forearm lengths."""
    upper = rig.data.bones['Sleeve'+side].length
    lower = rig.data.bones['Bracer'+side].length
    delta = wrist-shoulder
    d = delta.length
    if not abs(upper-lower) < d < upper+lower:
        raise ValueError(f'Unreachable wrist on {side} at {d}')
    axis = delta/d
    along = (upper*upper-lower*lower+d*d)/(2*d)
    bend = (pole-axis*pole.dot(axis)).normalized()
    return shoulder + axis*along + bend*(upper*upper-along*along)**.5


def check_reach(scene, side):
    """Measure the evaluated arm, including edits to the saved Blender scene."""
    bones = scene.objects['Runner controls'].pose.bones
    arm, forearm = bones['Sleeve'+side], bones['Bracer'+side]
    for segment in (arm, forearm):
        if abs(segment.length-segment.bone.length) > .002:
            raise ValueError(f'Stretched {segment.name} at frame {scene.frame_current}')
    if arm.vector.normalized().dot(forearm.vector.normalized()) > .90:
        raise ValueError(f'Locked elbow on {side} at frame {scene.frame_current}')


def elbow(shoulder, wrist, sign):
    # Place the elbow on the bend plane of the two arm segments.
    delta = wrist - shoulder
    axis = delta.normalized()
    pole = Vector((sign*.62, -.38, -1))
    bend = (pole - axis*axis.dot(pole)).normalized()
    return shoulder + delta*.5 + bend*max(.0064, .355**2 - delta.length_squared*.25)**.5


def handling(kit, action, chest, eye):
    """Return grip, orientation and free hand when it leaves the support socket."""
    _, y, z = chest
    load = action in (18, 22, 23)
    prop = PROPS[kit]
    support = Vector((-.34, y+.17, z-.50))
    if not kit:
        return Vector((.34, y+.13, z-.52)), Quaternion(), support
    if action in (15, 16, 17):
        # Position the sight axis through the posed right eye. Only the AK
        # braces at the shoulder. The Hawk has a short, stockless receiver.
        depth = (0, .66, .315, .44, .48)[kit]
        hand = eye - prop.socket('Sight')
        hand.y = y + depth
        pitch = 0
        if action == 15:
            pitch = -.27
            hand += Vector((.09, -.07, -.16))
        if action == 17:
            pitch = (0, .25, .08, .20)[kit]
            hand += Vector((0, -.034, .025)) if kit == 2 else Vector((0, -.063, .032))
        rot = Quaternion((1, 0, 0), pitch)
    elif load:
        # Cant the receiver inwards. Bring the spare from the belt to
        # just below the well and seat it on the last exposure.
        tilt = (0, .66, .26, .38, .40)[kit] - (.18 if action == 23 else 0)
        hand = Vector((.28 if action == 22 else .24, y+.27, z-(.22 if action == 18 else .105)))
        rot = Quaternion(Z, .13 if action == 23 else .035) @ Quaternion((1, 0, 0), tilt) @ Quaternion((0, 1, 0), -.31)
        if action == 18:
            support = Vector((-.29, y-.09, z-.58))
        else:
            support = hand + rot @ (prop.socket('Magazine') - Z*(.16 if action == 22 else 0))
    elif action in (11, 12, 13, 14):
        hand = Vector((.28, y+.23, z-.22))
        rot = Quaternion(Z, -.12 if action == 13 else .23) @ Quaternion((1, 0, 0), -.18)
    elif kit == 1:
        hand = Vector((.195, y+.48, z-.20))
        rot = Quaternion(Z, -.09) @ Quaternion((1, 0, 0), -.27)
    else:
        hand = Vector((.225, y+.295, z-.20))
        rot = Quaternion(Z, .018 if kit == 2 else .05) @ Quaternion((1, 0, 0), -.30 if kit == 2 else -.21)
    return hand, rot, support


def pose(kit, action, guard=None):
    f = guard[2]+int(action == 18) if guard else frame(kit, action)
    label = guard[0] if guard else WEAPONS[kit]
    bpy.context.scene.timeline_markers.new(label+' '+ACTIONS[action], frame=f)
    def move(name, pos):
        b = rig.pose.bones[name]
        b.location = pos
        b.keyframe_insert('location', frame=f)
    cover, plant, tuck = action == 11, action == 13, action == 14
    sight, fire = action in (15, 16, 17), action == 17
    load = action in (18, 22, 23)
    race = 5 <= action <= 8
    bend = .60 if cover else .34 if 12 <= action <= 14 else 0
    lean = .43 if cover else .19 if 12 <= action <= 14 else 0
    hip, neck = .94-bend, 1.67-bend-lean
    reach = .49 if cover else .36 if plant or tuck else .1
    model = guard[0] if guard else 'Lynch'
    if sight:
        reach, neck = .09, 1.59
    head = rig.pose.bones['Head']
    pitch = -.26 if sight else -.18 if cover or load else -.05
    roll = .31 if sight and kit == 2 else .12 if sight else 0
    head.rotation_quaternion = Quaternion((0, 1, 0), roll) @ Quaternion((1, 0, 0), pitch)
    head.keyframe_insert('rotation_quaternion', frame=f)
    move('Pelvis', (0, 0, hip))
    move('Chest', (0, reach, neck-hip))
    gait = {1: 1, 3: -1, 5: 1, 7: -1, 9: -1, 10: 1}.get(action, 0)
    # Lift the trailing leg while the leading foot carries the weight.
    passing = {2: -1, 4: 1, 6: -1, 8: 1}.get(action, 0)
    for side, sign in (('.L', -1), ('.R', 1)):
        stride = gait*sign
        lift = (.42 if race else .25) if passing == sign else .32 if race and stride < 0 else 0
        lateral = action in (9, 10)
        x = sign*(.18 + (.24 if lateral and stride > 0 else .08 if race or cover else 0))
        y = 0 if lateral else (.46 if race else .28)*stride
        if not action or action >= 15:
            # A staggered stance keeps the feet separate in profile.
            y = -.29 if sign > 0 else .14
        if passing == sign:
            y = -.16 if race else -.065
        if cover or plant or tuck:
            y = .22*sign
            lift = .26 if tuck or (plant and sign == 1) else 0
        move('Foot'+side, (x, y, .10+lift))
        boot = rig.pose.bones['Foot'+side]
        toe = -.67 if race and lift else -.27 if lift else 0
        boot.rotation_quaternion = Quaternion((1, 0, 0), toe)
        boot.keyframe_insert('rotation_quaternion', frame=f)
        swing = .20 if passing == sign else 0
        move('Knee'+side, (sign*(.34 if cover or tuck else .20), y*.6+.17+bend*.5+swing, (hip+lift)*.53))
    if guard:
        for side, sign in (('.R', 1), ('.L', -1)):
            move('Foot'+side, (sign*.25, -sign*.15, .10))
            move('Knee'+side, (sign*.24, .14-sign*.1, .48))
    chest = Vector((0, reach, neck))
    offset = Vector((.074, 0, -.034)) if sight and kit == 2 else Vector()
    move('Neck', offset)
    eye = chest + offset + head.rotation_quaternion @ Vector(EYES[model])
    hand, rot, support = handling(kit, action, chest, eye)
    if guard and load:
        # A single reload cell must show both the magazine and its destination.
        hand = Vector((.19, reach+.29, neck-.29))
        rot = Quaternion(Z, .49) @ Quaternion((1, 0, 0), .41)
        support = hand + rot @ (PROPS[kit].socket('Magazine') - Z*.08)
    left = Vector((-.42, .46, .15)) if plant else support
    if kit and not plant and not load:
        left = hand + rot @ PROPS[kit].socket('Support')
    for side, sign, target in (('.L', -1, left), ('.R', 1, hand)):
        shoulder = chest + Vector((sign*.265, 0, -.08))
        if kit:
            joint = elbow(shoulder, target, sign)
        else:
            joint = (-.45, .34, .58) if plant and sign < 0 else (sign*.40, reach-.18, neck-.27)
        move('Elbow'+side, joint)
    move('Spare', support)
    spare = rig.pose.bones['Spare']
    spare.rotation_quaternion = rot if guard or action != 18 else Quaternion()
    spare.keyframe_insert('rotation_quaternion', frame=f)
    move('Grip', hand)
    move('Support', support)
    move('Plant', (-.42, .46, .15))
    grip = rig.pose.bones['Grip']
    grip.rotation_quaternion = rot
    grip.keyframe_insert('rotation_quaternion', frame=f)
    for c in list(rig.pose.bones['Left glove'].constraints)[1:]:
        c.influence = float(c.name == ('Plant' if plant else WEAPONS[kit]+'.Support' if kit and not load else ''))
        c.keyframe_insert('influence', frame=f)
    for name, group in groups.items():
        if name in MODELS:
            continue
        visible = name == WEAPONS[kit] or (fire and name == WEAPONS[kit]+' fire') or (load and name == WEAPONS[kit]+' load')
        for ob in group.objects:
            removed = ob.get('detachable', False) and name == WEAPONS[kit] and load
            ob.hide_render = ob.hide_viewport = not visible or removed
            ob.keyframe_insert('hide_render', frame=f)
            ob.keyframe_insert('hide_viewport', frame=f)


def check_binding(scene, kit, action, model):
    """Check the evaluated rig, including when rendering an edited .blend."""
    controls = scene.objects['Runner controls']
    bones = controls.pose.bones

    def visible_model(name):
        collection = bpy.data.collections[name]
        return not collection.hide_render and any(not ob.hide_render for ob in collection.objects)

    visible_models = [name for name in MODELS if visible_model(name)]
    if visible_models != [model]:
        raise ValueError(f'Expected {model} at frame {scene.frame_current}, got {visible_models}')
    reloading = action in (18, 22, 23)
    for k, name in enumerate(WEAPONS[1:], start=1):
        if (visible_model(name) != (kit == k) or
                visible_model(name+' load') != (kit == k and reloading) or
                visible_model(name+' fire') != (kit == k and action == 17)):
            raise ValueError(f'Incorrect binding for {name} at frame {scene.frame_current}')
    target = 'Plant' if action == 13 else 'Support'
    if kit and action not in (13, 18, 22, 23):
        target = WEAPONS[kit]+'.Support'
    if (bones['Left glove'].head-bones[target].head).length > .001:
        raise ValueError(f'Left glove disconnected from {target} at frame {scene.frame_current}')
    if kit:
        prop = PROPS[kit]
        for ob in bpy.data.collections[WEAPONS[kit]].objects:
            if ob.hide_render != (reloading and bool(ob.get('detachable'))):
                raise ValueError(f'Incorrect {ob.name} visibility at frame {scene.frame_current}')
        grip = bones['Grip'].matrix
        if action == 16:
            eye = bones['Head'].matrix @ Vector(EYES[model])
            line = bones[WEAPONS[kit]+'.Sight'].head - eye
            axis = grip.to_3x3() @ Vector((0, 1, 0))
            if line.dot(axis) <= 0 or line.cross(axis).length > .005:
                raise ValueError(f'{prop.model} sight misses the right eye')
            if kit == 2:
                stock = bones['Rifle.Stock'].head
                if (stock - bones['Shoulder.R'].head).length > .18:
                    raise ValueError('Unseated rifle stock')
        if action in (18, 22, 23) and (bones['Spare'].head-bones['Left glove'].head).length > .001:
            raise ValueError(f'Disconnected magazine on {prop.model}')
        if action == 23 and (bones['Spare'].head-bones[WEAPONS[kit]+'.Magazine'].head).length > .001:
            raise ValueError(f'Unseated magazine on {prop.model}')
        muzzle = controls.matrix_world @ bones[WEAPONS[kit]+'.Muzzle'].head
        p = world_to_camera_view(scene, scene.camera, muzzle)
        if not (0 <= p.x < 1 and 0 <= p.y < 1 and p.z > 0):
            raise ValueError(f'Muzzle outside cell at frame {scene.frame_current}')


def key_models():
    # Show the same meshes in Pose Mode that the exporter will render.
    for name, first in [('Lynch', 1)] + [(model, start) for model, _, start in GUARDS]:
        for model in MODELS:
            for ob in groups[model].objects:
                ob.hide_render = ob.hide_viewport = model != name
                ob.keyframe_insert('hide_render', frame=first)
                ob.keyframe_insert('hide_viewport', frame=first)


def render():
    scene = bpy.context.scene
    for model, kit, start in GUARDS:
        for act, count in [(16, 5), (18, 3)]:
            scene.frame_set(start+int(act == 18))
            for view in range(count):
                camera(166 if view == 0 else 180-45*view, False)
                bpy.context.view_layer.update()
                check_binding(scene, kit, act, model)
                scene.render.filepath = str(OUT/f'{model}_{act}_{view}.png')
                bpy.ops.render.render(write_still=True)
    for angle, kit, index in layout():
        act = action_id(angle, index)
        if index != source_id(angle, index):
            continue
        scene.frame_set(frame(kit, act))
        camera(angle, index in CLOSE)
        bpy.context.view_layer.update()
        check_binding(scene, kit, act, 'Lynch')
        scene.render.filepath = str(OUT/f'{angle}_{kit}_{index}.png')
        bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    if not bpy.app.background:
        raise RuntimeError('This exporter requires a background job')
    OUT.mkdir(parents=True, exist_ok=True)
    if '--edited' not in sys.argv:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        setup()
        groups = {}
        for name in list(MODELS) + [kit+suffix for kit in WEAPONS[1:] for suffix in ('', ' fire', ' load')]:
            groups[name] = bpy.data.collections.new(name)
            bpy.context.scene.collection.children.link(groups[name])
        bpy.ops.object.add(type='ARMATURE')
        rig = bpy.context.object
        rig.name = 'Runner controls'
        rig.data.display_type = 'STICK'
        rig.show_in_front = True
        skeleton()
        steel = material('Steel', 'bfd2ef')
        gold = material('Brass', 'ffb034')
        light = material('Flash', 'fffee1')
        leather = material('Chestnut leather', 'b26932')
        for model in MODELS:
            bind(rig, model, groups[model])
        for ob in groups['Lynch'].objects:
            if ob['PRM mesh'] == 1660:
                ob.data.materials[0] = leather
        key_models()
        for k in range(1, len(WEAPONS)):
            weapon(k)
        for k in range(4):
            for i in ACTIONS:
                if k or i < 15:
                    pose(k, i)
        for guard in GUARDS:
            for act in (16, 18):
                pose(guard[1], act, guard)
        bpy.context.scene.frame_set(frame(2, 0))
        bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'runner.blend'))
    if '--render' in sys.argv:
        render()
