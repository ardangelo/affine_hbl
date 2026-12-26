"""Render aimed poses and their evaluated muzzle sockets with fixed framing."""
import json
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
    anchors = []
    for i, (kit, view, fire, yaw, pitch) in enumerate(aim_layout()):
        if view in ('standing', 'shoulder'):
            f = frame(kit, 16+fire)
            r.pose(kit, 16+fire)
            scene.frame_set(f)
            scene.camera.animation_data_clear()
            r.camera(22, view == 'shoulder')
            if view == 'shoulder' and kit != 1:
                scene.camera.location += scene.camera.rotation_euler.to_matrix() @ Vector((.080, .016, 0) if kit == 2 else (.045, .099, 0))
        else:
            column = dict(rail=13, lean=1, ground=8, rise=12)[view] + fire
            f = cover.pose(kit, column)
            for c in list(bones['Left glove'].constraints)[1:]:
                c.keyframe_insert('influence', frame=f)
            scene.frame_set(f)
        bpy.context.view_layer.update()
        # At the inward limit the gun turns across the body. Fold the
        # primary elbow and brace clear of the face. Keep the support
        # hand on the prop while the head tracks the target.
        head = bones['Head']
        grip = bones['Grip']
        pivot = head.head.copy()
        cross = max(0, -yaw*.25) if view == 'shoulder' else 0
        elevation = (.245 if pitch < 0 else .175) * pitch
        if fire and pitch > 0:
            elevation = .110
        vertical = Quaternion((1, 0, 0), elevation)
        turn = Quaternion((0, 0, 1), -.080*yaw + .60*cross)
        rot = turn @ vertical @ grip.rotation_quaternion
        hand = pivot + turn @ vertical @ (grip.head-pivot)
        if cross:
            hand += Vector((.56 if kit == 3 else .48, .105, -.03)) * cross
        head.rotation_quaternion = turn @ vertical @ head.rotation_quaternion
        grip.rotation_quaternion = rot
        left = (bones["Support"].head.copy() if view == 'ground'
                else hand + rot @ r.PROPS[kit].socket('Support'))
        for target in (head, grip):
            target.keyframe_insert('rotation_quaternion', frame=f)
        for name, point in [('Grip', hand), ('Support', left)]:
            bones[name].location = point
            bones[name].keyframe_insert('location', frame=f)
        for side, sign, target in (('.L', -1, left), ('.R', 1, hand)):
            joint = bones['Elbow'+side]
            if view == 'ground' and sign < 0:
                continue
            joint.location = r.elbow(bones['Shoulder'+side].head, target, sign)
            joint.keyframe_insert('location', frame=f)
        bpy.context.view_layer.update()
        muzzle = bones[r.KITS[kit]+'.Muzzle'].head
        pos = r.world_to_camera_view(scene, scene.camera, muzzle)
        anchors.append([int(64*pos.x), int(64*(1-pos.y))])
        print(i, kit, view, fire, yaw, pitch, anchors[-1], flush=True)
        scene.render.filepath = str(OUT/f'{i}.png')
        bpy.ops.render.render(write_still=True)
    (OUT/'muzzle.json').write_text(json.dumps(anchors))


if __name__ == '__main__':
    render()
