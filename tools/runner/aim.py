"""Render the aiming hands separately from the screen-aligned weapon."""
import json
from math import asin, atan2, cos, radians, sin
from pathlib import Path
import sys

import bpy
from mathutils import Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cover
import rig as r
from runner_poses import aim_layout, frame

OUT = r.OUT / 'aim'


def render():
    OUT.mkdir(exist_ok=True, parents=True)
    cover.setup()
    scene = bpy.context.scene
    bones = r.rig.pose.bones
    for name, collection in r.groups.items():
        collection.hide_render = name != 'Lynch'
    anchors = []
    for i, (kit, view, fire, angle) in enumerate(aim_layout()):
        if view in ('standing', 'shoulder'):
            f = frame(kit, 16+fire)
            r.pose(kit, 16+fire)
            scene.frame_set(f)
            scene.camera.animation_data_clear()
            r.camera(22, view == 'shoulder')
            if view == 'shoulder':
                scene.camera.location += scene.camera.rotation_euler.to_matrix() @ Vector((.052, 0, 0))
        else:
            column = dict(rail=13, lean=1, ground=8, rise=12)[view] + fire
            f = cover.pose(kit, column)
            scene.frame_set(f)
        # The barrel is drawn in screen space. Pose the support hand
        # independently from the hidden prop's support constraint.
        for c in list(bones['Left glove'].constraints)[1:]:
            c.influence = 0
            c.keyframe_insert('influence', frame=f)
        bpy.context.view_layer.update()
        head = bones['Head']
        grip = bones['Grip']
        close = view == 'shoulder'
        ground = view == 'ground'
        cam = scene.camera
        axes = cam.rotation_euler.to_matrix()
        # Decompose the sight line in the camera plane plus downrange.
        # Turn towards the vanishing point for steep projected directions.
        theta = radians(angle)
        steep = sin(theta)**2
        reach = (.30 if kit == 1 else .27) - .085*steep - .015*fire
        depth = (.24 if kit == 1 else .18) + .12*steep - .032*fire
        if ground:
            depth *= .56
        if view in ('lean', 'standing'):
            reach *= .89
        ray = axes @ Vector((reach*cos(theta), reach*sin(theta), -depth))
        axis = ray.normalized()
        turn = Quaternion(r.Z, atan2(-axis.x, axis.y))
        tilt = Quaternion((1, 0, 0), asin(axis.z))
        rot = turn @ tilt
        roll = Quaternion((0, 1, 0), .285 if kit == 2 else .18)
        head.rotation_quaternion = turn @ Quaternion((1, 0, 0), asin(axis.z)*.65-.15) @ roll
        neck = bones['Neck']
        if not ground:
            cheek = .055*steep - (.050 if kit == 2 and view != 'lean' else 0)
            neck.location += Vector((cheek, .018*steep, -.025*fire))
        neck.keyframe_insert('location', frame=f)
        head.keyframe_insert('rotation_quaternion', frame=f)
        bpy.context.view_layer.update()
        # Right eyelash center relative to the Head rest pivot. This
        # includes the mesh scale, glasses level and current cheek roll.
        eye = head.matrix @ Vector(r.EYES['Lynch'])
        if close:
            # Center the eye on texel (32,26). Blender's Y origin is below.
            pos = r.world_to_camera_view(scene, cam, eye)
            offset = Vector((pos.x-32.5/64, pos.y-(1-26.5/64), 0))
            cam.location += axes @ offset * cam.data.ortho_scale
        hand = eye + ray - r.Z*.045
        grip.rotation_quaternion = rot
        grip.keyframe_insert('rotation_quaternion', frame=f)
        if ground:
            left = bones['Support'].head.copy()
        else:
            advance = .025 if kit == 1 else .07
            left = hand + rot @ Vector((-.060, advance, .008))
        for name, point in [('Grip', hand), ('Support', left)]:
            bones[name].location = point
            bones[name].keyframe_insert('location', frame=f)
        # Let the scapula follow the reach. The jacket shoulder rolls
        # forward when bracing and relaxes when the elbow comes inward.
        for side in ('.L', '.R'):
            bones['Shoulder'+side].location = (0, 0, 0)
            bones['Shoulder'+side].keyframe_insert('location', frame=f)
        bpy.context.view_layer.update()
        for side, sign, target in (('.L', -1, left), ('.R', 1, hand)):
            joint = bones['Elbow'+side]
            if view == 'ground' and sign < 0:
                continue
            shoulder = bones['Shoulder'+side]
            root = shoulder.head.copy()
            delta = target - root
            advance = min(.110, max(0, delta.length-.68))
            offset = delta.normalized()*advance
            shoulder.location = offset
            shoulder.keyframe_insert('location', frame=f)
            if delta.length-advance > .73:
                raise ValueError(f'Overextended arm {side} at {kit}/{view}/{fire}/{angle}')
            joint.location = r.elbow(root+offset, target, sign)
            joint.keyframe_insert('location', frame=f)
        bpy.context.view_layer.update()
        def project(point):
            pos = r.world_to_camera_view(scene, cam, point)
            return [int(64*pos.x), int(64*(1-pos.y))]

        # The sight rests on the top of the fist. Check the evaluated
        # controls after the elbow and shoulder constraints have settled.
        sight = grip.head + r.Z*.045
        if (sight-eye-ray).length > .001 or (bones['Left glove'].head-left).length > .001:
            raise ValueError(f'Disconnected sight or brace at {kit}/{view}/{fire}/{angle}')
        anchors.append(project(sight) + project(eye))
        scene.render.filepath = str(OUT/f'{i}.png')
        bpy.ops.render.render(write_still=True)
    (OUT/'grip.json').write_text(json.dumps(anchors))


if __name__ == '__main__':
    render()
