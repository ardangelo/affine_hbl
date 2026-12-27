"""Key the remaining cover stills on the L01 rig and render transparent cells.

Author with blender -b -P tools/runner/recovery.py. To export rig edits, run
blender -b build/runner/recovery/recovery.blend -P tools/runner/recovery.py -- --edited.
"""
from pathlib import Path
import sys

import bpy
from mathutils import Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cover
import rig as r
from runner_poses import COVER_FLASH, COVER_NAMES, cover_available

OUT = r.OUT / 'recovery'
X = (1, 0, 0)
Y = (0, 1, 0)
# Group exposures by movement in the editable timeline.
ACTIONS = (0, 1, 2, 3, 13, 14, 10, 5, 6, 8, 9, 7)


def pose(frame, kit, action):
    scene = bpy.context.scene
    scene.timeline_markers.new(f'{r.KITS[kit]} {COVER_NAMES[action]}', frame=frame)
    bones = r.rig.pose.bones

    def key(name, point, rotation=None):
        bone = bones[name]
        bone.location = point
        bone.keyframe_insert('location', frame=frame)
        if rotation is not None:
            bone.rotation_quaternion = rotation
            bone.keyframe_insert('rotation_quaternion', frame=frame)

    fall = action == 10
    ground = 5 <= action <= 9
    lean = action in (1, 2)
    rail = action in (13, 14)
    fire = action in COVER_FLASH
    camera = 123 if action == 0 else 26 if lean else 52 if ground else 43 if fall else 38
    r.camera(camera, False)
    cam = scene.camera
    if rail or lean or action == 3:
        cam.location += cam.rotation_euler.to_matrix() @ Vector((.19, 0, 0))
    if ground:
        cam.location.z -= .10
    cam.keyframe_insert('location', frame=frame)
    cam.keyframe_insert('rotation_euler', frame=frame)

    # Key contacts independently of the shoulder and pelvis. In particular
    # the reaching hand may travel around the corner but the feet stay put.
    if fall:
        hips, chest = Vector((0, 0, .46)), Vector((-.04, -.47, .985))
        key('Foot.L', (-.225, .409, .124), Quaternion(X, .33))
        key('Knee.L', (-.304, .390, .513))
        key('Foot.R', (.305, .684, .362), Quaternion(X, .94))
        key('Knee.R', (.301, .342, .654))
    elif ground:
        # Draw the right heel in and get the weight over the palm before
        # coming through to Stride's right-foot-forward half-kneel.
        push = action == 7
        drag = action == 6
        hips = Vector((-.05, 0, .218) if push else (0, 0, .146))
        chest = Vector((-.100, -.379, .752) if push else
                       (-.045, -.618, .406) if drag else (0, -.570, .490))
        if push:
            key('Foot.L', (-.128, .806, .102), Quaternion(X, 1.26))
            key('Knee.L', (-.247, .398, .224))
            key('Foot.R', (.404, .204, .102), Quaternion(r.Z, -.31))
            key('Knee.R', (.433, .220, .520))
        else:
            key('Foot.L', (-.172, .625 if drag else .795, .122), Quaternion(X, 1.25))
            key('Knee.L', (-.239, .326, .377) if drag else (-.232, .389, .238))
            key('Foot.R', (.381, .582, .105), Quaternion(X, .14))
            key('Knee.R', (.384, .319, .421))
    else:
        hips = Vector((.095 if lean else 0, -.024, .794))
        chest = Vector((.39, .12, 1.41) if lean else (.04, .09, 1.47) if action == 3
                       else (0, .12, 1.49) if rail else (-.035, .072, 1.47))
        if fire:
            chest += Vector((-.018, -.029, -.016))
        for sign, side in ((-1, '.L'), (1, '.R')):
            lead = sign if rail else -sign
            key('Foot'+side, (sign*.315, .203*lead, .10), Quaternion(r.Z, -sign*.26))
            key('Knee'+side, (sign*.319+.052*lean, .189+.112*lead, .43))

    key('Pelvis', hips)
    key('Chest', chest-hips)
    neck = Vector((.08, 0, 0) if lean else (.074, 0, -.034) if rail and kit == 2 else (0, 0, 0))
    head = Quaternion(Y, .48 if lean else .31 if rail and kit == 2 else .11)
    head @= Quaternion(X, -.405 if ground else .225 if fall else -.253)
    key('Head', Vector(), head)
    key('Neck', neck)
    if lean or rail:
        eye = chest + neck + head @ Vector(r.EYES['Lynch'])
        hand, rot, _ = r.handling(kit, 16+int(fire), chest, eye)
        if kit == 3:
            # Keep the long pump grip within reach of the support arm.
            hand.y -= .125
        left = hand + rot @ r.PROPS[kit].socket('Support')
    elif action == 3:
        hand = chest + Vector((.617, .280, .036))
        rot = Quaternion(r.Z, .045) @ Quaternion(X, .03)
        left = chest + Vector((-.398, .427, -.19))
    elif ground:
        sight = action in (8, 9)
        hand = chest + Vector((.30, .548-.067*fire, .155+.037*fire) if sight else
                              (.32, .452, .061) if kit else (.407, .458, -.063))
        rot = Quaternion(X, .255 if fire else .02 if sight else .68)
        left = Vector((-.495, -.564, .055) if push else (-.515, -.776, .055))
    elif fall:
        hand = chest + Vector((.542, .23, .297))
        rot = Quaternion(X, .93)
        left = Vector((-.614, -.624, .460))
    elif kit:
        hand = chest + Vector((.162, .418, -.213))
        rot = Quaternion(r.Z, .37) @ Quaternion(X, .94)
        left = hand + rot @ r.PROPS[kit].socket('Support')
    else:
        hand = chest + Vector((.353, .29, -.325))
        rot = Quaternion()
        left = chest + Vector((-.338, .169, -.49))

    key('Grip', hand, rot)
    key('Support', left)
    for sign, side, target in ((-1, '.L', left), (1, '.R', hand)):
        shoulder = chest + Vector((sign*.265, 0, -.08))
        if action == 3 and sign > 0:
            key('Shoulder.R', Vector())
            key('Elbow.R', r.reach_elbow(side, shoulder, target, Vector((.33,-.63,-1))))
            continue
        delta = target-shoulder
        offset = delta.normalized()*max(0, delta.length-.677)
        if offset.length > .14:
            raise ValueError(f'Overextended reach at {kit}/{action}/{side}')
        key('Shoulder'+side, offset)
        shoulder += offset
        elbow = r.elbow(shoulder, target, sign)
        if sign < 0 and (ground or fall):
            # Swing the free arm out behind the falling torso. On the
            # floor the elbow folds back at impact and extends on push-off.
            axis = (target-shoulder).normalized()
            pole = Vector((-.35, -1., .04))
            bend = (pole - axis*axis.dot(pole)).normalized()
            elbow = (target+shoulder)*.5 + bend*(.35**2-(target-shoulder).length_squared*.25)**.5
        key('Elbow'+side, elbow)

    for name, group in r.groups.items():
        visible = name in ('Lynch', r.KITS[kit]) or fire and name == r.KITS[kit]+' fire'
        for obj in group.objects:
            obj.hide_render = obj.hide_viewport = not visible
            obj.keyframe_insert('hide_render', frame=frame)
            obj.keyframe_insert('hide_viewport', frame=frame)


def check_pose(scene, kit, action):
    """Check evaluated contacts and arm lengths after any artist edits."""
    bones = scene.objects['Runner controls'].pose.bones
    if action == 3:
        r.check_reach(scene, '.R')
    if kit and action in (0, 1, 2, 13, 14):
        socket = bones[r.KITS[kit]+'.Support']
        if (bones['Left glove'].head-socket.head).length > .001:
            raise ValueError(f'Detached support hand at {kit}/{action}')
    for side, wrist in (('.L', 'Left glove'), ('.R', 'Grip')):
        forearm = bones['Bracer'+side]
        if (forearm.tail-bones[wrist].head).length > .001:
            raise ValueError(f'Detached wrist at {kit}/{action}/{side}')
        if max(forearm.length, bones['Sleeve'+side].length) > .38:
            raise ValueError(f'Stretched elbow at {kit}/{action}/{side}')
    for index, name in enumerate(r.KITS[1:], 1):
        for suffix in ('', ' fire'):
            visible = kit == index and (not suffix or action in COVER_FLASH)
            if any(obj.hide_render == visible for obj in bpy.data.collections[name+suffix].objects):
                raise ValueError(f'Incorrect equipment at {kit}/{action}')


def export():
    OUT.mkdir(exist_ok=True, parents=True)
    jobs = [(k, i) for k in (2, 1, 3, 0) for i in ACTIONS if cover_available(k, i)]
    if '--edited' not in sys.argv:
        cover.setup()
        scene = bpy.context.scene
        scene.render.resolution_x = scene.render.resolution_y = 240
        scene.frame_end = len(jobs)
        for constraint in list(r.rig.pose.bones['Left glove'].constraints)[1:]:
            constraint.influence = 0
        for frame, (kit, action) in enumerate(jobs, 1):
            pose(frame, kit, action)
        scene.frame_set(1)
        bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'recovery.blend'))
    scene = bpy.context.scene
    for frame, (kit, action) in enumerate(jobs, 1):
        scene.frame_set(frame)
        check_pose(scene, kit, action)
        scene.render.filepath = str(OUT/f'{kit}_{action}.png')
        bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    export()
