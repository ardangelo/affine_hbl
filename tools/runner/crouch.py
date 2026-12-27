"""Half-kneel, rail shot and recovery poses for the shop character.

Author with blender -b -P tools/runner/crouch.py. After editing the keyed rig,
run blender -b build/runner/crouch.blend -P tools/runner/crouch.py -- --edited.
"""
import json
from math import asin, atan2, cos, radians, sin
from pathlib import Path
import sys

import bpy
from mathutils import Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cover
import rig as r
from runner_poses import aim_layout

OUT = r.OUT / 'crouch'
X = Vector((1, 0, 0))
Y = Vector((0, 1, 0))


def pose(frame, kit, action, rail, aim=False):
    scene = bpy.context.scene
    bones = r.rig.pose.bones
    rise = action == 12
    shot = action == 4
    label = 'Aim' if aim else 'Rail' if rail else 'Open'
    scene.timeline_markers.new(f'{r.KITS[kit]} {label} {cover.NAMES[action]}', frame=frame)

    def key(name, position, rotation=None):
        bone = bones[name]
        bone.location = position
        bone.keyframe_insert('location', frame=frame)
        if rotation is not None:
            bone.rotation_quaternion = rotation
            bone.keyframe_insert('rotation_quaternion', frame=frame)

    r.camera(38 if rail and rise else 43 if rail else 22, False)
    cam = scene.camera
    axes = cam.rotation_euler.to_matrix()
    if rail:
        cam.location += axes @ Vector((.19, 0, 0))
    cam.keyframe_insert('location', frame=frame)
    cam.keyframe_insert('rotation_euler', frame=frame)

    # Push from the ball of the trailing foot. Leave the front foot flat.
    # Both views use the same floor contacts throughout the transition.
    hips = Vector((0, -.035, .56) if rise else (-.1, -.114, .322))
    chest = Vector((0, .26, 1.06) if rise else (-.018, .404, .610))
    key('Pelvis', hips)
    key('Chest', chest-hips)
    key('Foot.L', (-.408, -.216, .205), Quaternion(r.Z, -.29) @ Quaternion(X, -.82))
    key('Foot.R', (.355, .191, .10), Quaternion(r.Z, -.23))
    key('Knee.L', (-.423, .12, .351) if rise else (-.245, .128, .023))
    key('Knee.R', (.364, .341, .445) if rise else (.276, .306, .447))

    head = Quaternion(Y, .14) @ Quaternion(X, -.26 if rise else -.33)
    neck = Vector((.074, 0, -.034)) if rise and kit == 2 else Vector()
    if aim:
        # Equivalent to the single 33 degree rise in aim.py. Preserve the
        # camera and sockets for the separate screen-space weapon.
        theta = radians(33)
        steep = sin(theta)**2
        reach = (.30 if kit == 1 else .27) - .085*steep
        depth = (.24 if kit == 1 else .18) + .12*steep
        ray = axes @ Vector((reach*cos(theta), reach*sin(theta), -depth))
        direction = ray.normalized()
        turn = Quaternion(r.Z, atan2(-direction.x, direction.y))
        rot = turn @ Quaternion(X, asin(direction.z))
        head = turn @ Quaternion(X, asin(direction.z)*.65-.15) @ Quaternion(Y, .285 if kit == 2 else .18)
        neck += Vector((.055*steep-(.050 if kit == 2 else 0), .018*steep, 0))
        hand = chest + neck + head @ Vector(r.EYES['Lynch']) + ray - r.Z*.045
        left = hand + rot @ Vector((-.060, .025 if kit == 1 else .07, .008))
    elif shot:
        hand = chest + Vector((.386, .208, .432))
        rot = Quaternion(X, .13)
        left = Vector((-.375, .568, .138))
    elif kit:
        hand = chest + Vector((.277, .458 if kit == 1 else .319, -.130 if rise else -.056))
        rot = Quaternion(r.Z, .140) @ Quaternion(X, -.31 if rise else -.180)
        left = hand + rot @ r.PROPS[kit].socket('Support')
    else:
        hand = chest + Vector((.340, .355, -.407 if rise else -.29))
        left = chest + Vector((-.352, .350, -.536 if rise else -.41))
        rot = Quaternion()
    key('Neck', neck)
    key('Head', Vector(), head)
    key('Grip', hand, rot)
    key('Support', left)
    for sign, side, target in [(-1, '.L', left), (1, '.R', hand)]:
        shoulder = chest + Vector((sign*.265, 0, -.08))
        if shot and sign > 0:
            # Lift the shoulder with the shot and fold the forearm back
            # above a flared elbow. Keep the muzzle clear of the rail.
            lift = Vector((.012, .030, .074))
            key('Shoulder.R', lift)
            key('Elbow.R', r.reach_elbow(side, shoulder+lift, target, Vector((.92, .11, -.33))))
            continue
        delta = target - shoulder
        offset = delta.normalized()*max(0, delta.length-.65)
        key('Shoulder'+side, offset)
        shoulder += offset
        if aim or not kit:
            key('Elbow'+side, r.elbow(shoulder, target, sign))
            continue
        delta = target-shoulder
        axis = delta.normalized()
        pole = Vector((sign*.58, -1.07, -.46))
        bend = (pole - axis*axis.dot(pole)).normalized()
        key('Elbow'+side, shoulder+delta*.5+bend*(.335**2-delta.length_squared*.25)**.5)

    # The tight forward fold of the sleeves on these poses otherwise
    # collapses the cuffs, exposing triangular seams at the wrist.
    jacket = next(o for o in r.groups['Lynch'].objects if o['PRM mesh'] == 1619)
    modifier = jacket.modifiers['Pose']
    modifier.use_deform_preserve_volume = aim or not kit
    modifier.keyframe_insert('use_deform_preserve_volume', frame=frame)
    for name, group in r.groups.items():
        visible = name == 'Lynch' or (not aim and (name == r.KITS[kit] or shot and name == r.KITS[kit]+' fire'))
        for obj in group.objects:
            obj.hide_render = obj.hide_viewport = not visible
            obj.keyframe_insert('hide_render', frame=frame)
            obj.keyframe_insert('hide_viewport', frame=frame)


def fit_hem():
    # Let the open tails follow the seat, not the pitched shoulder line.
    bpy.context.view_layer.objects.active = r.rig
    bpy.ops.object.mode_set(mode='EDIT')
    r.control('Belt', point=(0, 0, .91))
    bpy.ops.object.mode_set(mode='OBJECT')
    r.constraint('Belt', 'COPY_LOCATION', 'Pelvis')
    for obj in r.groups['Lynch'].objects:
        if obj['PRM mesh'] != 1619:
            continue
        belt = obj.vertex_groups.new(name='Belt')
        jacket = obj.vertex_groups['Jacket']
        for v in obj.data.vertices:
            fraction = max(0., min(.93, (1.076-v.co.z)*4.4))
            if fraction and abs(v.co.x) < .37:
                belt.add([v.index], fraction, 'REPLACE')
                jacket.add([v.index], 1-fraction, 'REPLACE')


def poses():
    indices = {kit: i for i, (kit, view, _, _) in enumerate(aim_layout()) if view == 'rise'}
    for kit in (2, 1, 3, 0):
        for rail in (True, False):
            for action in (11, 12, 4):
                if action == 4 and not (kit and rail):
                    continue
                name = ('' if rail else '22_') + f'{kit}_{action}'
                yield name, (kit, action, rail)
        if kit:
            yield f'aim_{indices[kit]}', (kit, 12, True, True)


def check_sockets(scene, index):
    def project(point):
        pos = r.world_to_camera_view(scene, scene.camera, point)
        return [int(64*pos.x), int(64*(1-pos.y))]

    bones = scene.objects['Runner controls'].pose.bones
    eye = project(bones['Head'].matrix @ Vector(r.EYES['Lynch']))
    grip = project(bones['Grip'].head + r.Z*.045)
    original = json.loads((r.OUT.parents[1]/'gfx/lava-castle/aim.json').read_text())[index]
    # bake_aim snaps the fist to a nearby skin texel. The eye is exact.
    error = sum((a-b)**2 for a, b in zip(grip, original[4:6]))
    if eye != original[6:] or error > 5:
        raise ValueError(f'Aim {index} moved away from its weapon socket: {grip}, {eye}')


def export():
    OUT.mkdir(exist_ok=True, parents=True)
    jobs = list(poses())
    if '--edited' not in sys.argv:
        cover.setup()
        fit_hem()
        scene = bpy.context.scene
        scene.render.resolution_x = scene.render.resolution_y = 240
        for c in list(r.rig.pose.bones['Left glove'].constraints)[1:]:
            c.influence = 0
        for frame, (_, args) in enumerate(jobs, 1):
            pose(frame, *args)
        scene.frame_end = len(jobs)
        scene.frame_set(1)
        bpy.ops.wm.save_as_mainfile(filepath=str(OUT.with_suffix('.blend')))
    scene = bpy.context.scene
    for frame, (name, args) in enumerate(jobs, 1):
        scene.frame_set(frame)
        if args[1] == 4:
            r.check_reach(scene, '.R')
        if name.startswith('aim_'):
            check_sockets(scene, int(name.split('_')[1]))
        scene.render.filepath = str(OUT/f'{name}.png')
        bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    export()
