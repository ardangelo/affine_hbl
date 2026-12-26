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
    center = 1.625 if close else 1.09
    cam.data.ortho_scale = 1.25 if close else 2.395
    x, y = (4.1, -10) if angle == 22 else (10.81*sin(radians(angle)), -10.81*cos(radians(angle)))
    cam.location = (x, y, center + 1.35)
    cam.rotation_euler = (Vector((0, 0, center)) - cam.location).to_track_quat('-Z', 'Y').to_euler()
    if close:
        cam.location += cam.rotation_euler.to_matrix() @ Vector((.121, .036, 0))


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


# Local +Y of the grip points toward the muzzle. All weapon parts share that transform.
LENGTH = (0, .36, .74, .78)
SUPPORT = (None, (-.11, .06, -.02), (-.03, .39, -.035), (-.03, .44, -.035))
PORT = (None, (0, 0, -.16), (0, .15, -.13), (0, .16, -.055))


def skeleton():
    bpy.ops.object.mode_set(mode='EDIT')
    control('Pelvis')
    control('Chest', 'Pelvis')
    control('Grip')
    control('Support')
    control('Plant')
    control('Left glove')
    links = [('Jacket', 'Pelvis', 'Chest', (0, 0, .91), (0, 0, 1.55))]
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
    for kit in range(1, 4):
        for name, pos in [('Support', SUPPORT[kit]), ('Stock', (0, -.32 if kit > 1 else 0, .06)),
                          ('Muzzle', (0, LENGTH[kit], .075)), ('Port', PORT[kit])]:
            control(KITS[kit]+'.'+name, 'Grip', pos)
    bpy.ops.object.mode_set(mode='OBJECT')
    constraint('Head', 'COPY_LOCATION', 'Chest')
    for name, target in [('Shoe.L', 'Foot.L'), ('Shoe.R', 'Foot.R')]:
        constraint(name, 'COPY_TRANSFORMS', target)
    for name, start, end, _, _ in links:
        constraint(name, 'COPY_LOCATION', start)
        stretch = constraint(name, 'STRETCH_TO', end)
        stretch.rest_length = rig.data.bones[name].length
        stretch.volume = 'NO_VOLUME'
    constraint('Left glove', 'COPY_LOCATION', 'Support')
    for target in ['Plant'] + [kit+'.Support' for kit in KITS[1:]]:
        constraint('Left glove', 'COPY_LOCATION', target).name = target


def box(parent, name, center, size, mat, *, group):
    # Mesh local origin is the head of its bone, Blender bone parents use the tail.
    mesh = bpy.data.meshes.new(name)
    verts = [(x*size[0]/2, y*size[1]/2, z*size[2]/2)
             for z in (-1, 1) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    mesh.from_pydata(verts, [], [(3, 2, 1, 0), (4, 5, 6, 7)] +
                     [(i, (i+1)%4, (i+1)%4+4, i+4) for i in range(4)])
    ob = bpy.data.objects.new(name, mesh)
    groups[group].objects.link(ob)
    ob.parent, ob.parent_type, ob.parent_bone = rig, 'BONE', parent
    ob.location = Vector(center) - Vector((0, rig.data.bones[parent].length, 0))
    mesh.materials.append(mat)
    bevel = ob.modifiers.new('Welt', 'BEVEL')
    bevel.width = min(size)*.29
    bevel.segments = 2
    return ob


def weapon(kit):
    group = KITS[kit]
    def part(name, pos, size, mat):
        return box('Grip', name, pos, size, mat, group=group)
    long = kit > 1
    length = LENGTH[kit]
    part('Trigger', (0, 0, -.025), (.105, .11, .23), ink)
    part('Slide', (0, .15, .075), (.14, .43, .14), ink)
    part('Rail', (0, .15, .15), (.08, .4, .055), ice)
    if long:
        part('Stock', (0, -.18, .055), (.17, .35, .17), slate if kit == 2 else gold)
        part('Butt', (0, -.33, .045), (.19, .09, .24), ink if kit == 2 else gold)
        part('Barrel', (0, (length+.3)/2, .075),
             (.08, length-.3, .09) if kit == 2 else (.14, length-.3, .14), steel)
        if kit == 2:
            part('Scope', (0, -.075, .205), (.125, .34, .125), ink)
            part('Reticle', (0, -.24, .205), (.08, .026, .08), ice)
            part('Magazine', (0, .15, -.075), (.12, .16, .2), ink)
        else:
            part('Pump', (0, .44, .018), (.165, .26, .13), gold)
    for name, size, mat in [('Flare', (.29, .23, .28), gold), ('Core', (.13, .25, .44), light)]:
        box(group+'.Muzzle', name, (0, .04, 0), size, mat, group=group+' fire')
    box('Left glove', 'Shell' if kit == 3 else 'Spare', (0, 0, .065),
        (.10, .12, .19 if kit == 3 else .32), gold, group=group+' load')


def pose(kit, action, guard=None):
    f = guard[2]+int(action == 18) if guard else frame(kit, action)
    label = guard[0] if guard else KITS[kit]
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
    dx = -.07 if sight else 0
    head = rig.pose.bones['Head']
    head.rotation_quaternion = Quaternion((1, 0, 0), -.04 if guard else -.18 if cover or load else -.05)
    head.keyframe_insert('rotation_quaternion', frame=f)
    move('Pelvis', (0, 0, hip))
    move('Chest', (dx, reach, neck-hip))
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
        elbow = (dx+sign*.395, reach-.06, neck-.37)
        if sight:
            elbow = (sign*.39, reach+.16, neck-.25)
        elif load:
            elbow = (sign*.40, reach-.32 if action in (18, 22) and sign < 0 else reach+.07, neck-.38)
        elif plant and sign < 0:
            elbow = (-.45, .34, .58)
        elif not kit:
            elbow = (sign*.40, reach-.18, neck-.27)
        move('Elbow'+side, elbow)
    hand = (.33, reach+.33, neck-.30)
    support = (-.31, reach+.26, neck-.32)
    direction = (-.94, .34, -.04) if kit > 1 else (.17, .97, -.13)
    if not kit:
        hand = (.34, reach+.13, neck-.52)
        support = (-.34, reach+.17, neck-.50)
        direction = (0, 1, 0)
    elif sight:
        hand = (.31, .53, neck+(.035 if fire else -.06)) if kit > 1 else (.295, .61, neck+(.055 if fire else -.04))
        direction = (-.26 if kit > 1 else -.24, 1, .112 if fire else 0)
    elif load:
        hand = {18: (.43, .36, neck-.21), 22: (.37, .35, neck-.12), 23: (.31, .40, neck-.11)}[action]
        direction = (-.21 if kit > 1 else -.04, .72, (.26 if action == 18 else .37) if kit > 1 else (.52 if action == 18 else .78))
        support = (-.31, -.23, neck-.51) if action == 18 else (-.05, -.39, neck-.24)
    elif plant:
        direction = (.1, .93, -.34)
    if guard:
        hand = (.23, .38, neck-.19)
        direction = (-.38, 1, .055)
        if kit == 1:
            hand = (.15, .65, neck-.13)
            direction = (-.12, 1, 0)
        if load:
            hand = (.34, .31, neck-.37)
            direction = (.22, .66, .66)
            support = (.14, .42, neck-.48)
        for side, sign in (('.R', 1), ('.L', -1)):
            move('Foot'+side, (sign*.25, -sign*.15, .10))
            move('Knee'+side, (sign*.24, .14-sign*.1, .48))
            move('Elbow'+side, (sign*.37, .08 if load else .22, neck-.41 if load else neck-.32))
    rot = Vector(direction).to_track_quat('Y', 'Z')
    if action == 23:
        support = Vector(hand) + rot @ Vector(PORT[kit]) - Z*.07
    move('Grip', hand)
    move('Support', support)
    move('Plant', (-.42, .46, .15))
    grip = rig.pose.bones['Grip']
    grip.rotation_quaternion = rot
    grip.keyframe_insert('rotation_quaternion', frame=f)
    for c in list(rig.pose.bones['Left glove'].constraints)[1:]:
        c.influence = float(c.name == ('Plant' if plant else KITS[kit]+'.Support' if kit and not load else ''))
        c.keyframe_insert('influence', frame=f)
    for name, group in groups.items():
        if name in MODELS:
            continue
        visible = name == KITS[kit] or (fire and name == KITS[kit]+' fire') or (load and name == KITS[kit]+' load')
        for ob in group.objects:
            removed = ob.name == 'Magazine' and load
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
    for k, name in enumerate(KITS[1:], start=1):
        visible = any(not o.hide_render for o in bpy.data.collections[name].objects)
        if visible != (kit == k):
            raise ValueError(f'Incorrect binding for {name} at frame {scene.frame_current}')
    target = 'Plant' if action == 13 else 'Support'
    if kit and action not in (13, 18, 22, 23):
        target = KITS[kit]+'.Support'
    if (bones['Left glove'].head-bones[target].head).length > .001:
        raise ValueError(f'Left glove disconnected from {target} at frame {scene.frame_current}')
    if kit:
        muzzle = controls.matrix_world @ bones[KITS[kit]+'.Muzzle'].head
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
                camera(180-45*view, False)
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
        for name in list(MODELS) + [kit+suffix for kit in KITS[1:] for suffix in ('', ' fire', ' load')]:
            groups[name] = bpy.data.collections.new(name)
            bpy.context.scene.collection.children.link(groups[name])
        bpy.ops.object.add(type='ARMATURE')
        rig = bpy.context.object
        rig.name = 'Runner controls'
        rig.data.display_type = 'STICK'
        rig.show_in_front = True
        skeleton()
        ink = material('Kevlar', '12172b')
        slate = material('Fatigues', '526985')
        steel = material('Steel', 'bfd2ef')
        ice = material('Reflector', '4bffff')
        gold = material('Brass', 'ffb034')
        light = material('Flash', 'fffee1')
        leather = material('Chestnut leather', 'b26932')
        for model in MODELS:
            bind(rig, model, groups[model])
        for ob in groups['Lynch'].objects:
            if ob['PRM mesh'] == 1660:
                ob.data.materials[0] = leather
        key_models()
        for k in range(1, 4):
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
