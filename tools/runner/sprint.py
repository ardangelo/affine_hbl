"""Key four full-body sprint exposures per carry on the packed L01 rig.

Run blender -b -P tools/runner/sprint.py to author sprint.blend and render.
To export pose edits, run blender -b build/runner/sprint.blend
-P tools/runner/sprint.py -- --edited.
"""
import sys
from pathlib import Path

import bpy
from mathutils import Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cover
import rig as r
from runner_poses import ANGLES, KITS, ACTIONS

OUT = r.OUT / 'sprint'
X = (1, 0, 0)


def pose(kit, phase):
    scene = bpy.context.scene
    frame = 1 + 4*kit + phase
    scene.timeline_markers.new(KITS[kit]+' '+ACTIONS[phase+5], frame=frame)
    bones = r.rig.pose.bones

    def move(name, point, rotation=None):
        bone = bones[name]
        bone.location = point
        bone.keyframe_insert('location', frame=frame)
        if rotation is not None:
            bone.rotation_quaternion = rotation
            bone.keyframe_insert('rotation_quaternion', frame=frame)

    # Strike on the right boot first. On the next exposure the body
    # compresses over the planted foot as the other heel recovers.
    lead = 1 if phase < 2 else -1
    passing = phase % 2
    hip = Vector((lead*(.055 if passing else .020), -.12, .68 if passing else .765))
    chest = Vector((lead*(.055 if passing else -.038), .31, 1.215 if passing else 1.32))
    move('Pelvis', hip)
    move('Chest', chest-hip)
    move('Neck', (0, .044, -.015))
    move('Head', (0, 0, 0), Quaternion(X, -.15 if passing else -.10))
    for side, sign in (('.L', -1), ('.R', 1)):
        front = lead == sign
        if passing:
            if front:
                knee, foot, toe = (.24, .19, .405), (.155, -.055, .10), -.025
            else:
                knee, foot, toe = (.22, .245, .51), (.285, -.165, .60), -1.13
        elif front:
            knee, foot, toe = (.22, .344, .568), (.182, .525, .112), .10
        else:
            knee, foot, toe = (.21, -.492, .444), (.30, -.90, .544), -1.19
        move('Hip'+side, (0, (0 if passing else .065)*lead*sign, 0))
        move('Knee'+side, (sign*knee[0], *knee[1:]))
        move('Foot'+side, (sign*foot[0], *foot[1:]), Quaternion(X, toe))

        # The shoulders counter the hips. Sweep the elbow back over the
        # coat, then drive the fist up past the cheek on the next strike.
        carry = kit if sign > 0 else 0
        long = carry in (2, 3)
        if passing:
            swing = .065 if front else -.065
            shoulder = (0, -.05+swing, 0)
            elbow = (.47, .005+swing, .875 if front else .955)
            fist = (.44 if carry else .39, .305+swing, .735 if front else 1.045)
            pitch = (-.78 if front else -.39) if long else (-.87 if front else -.27)
        elif front:
            shoulder = (0, -.15, .036)
            elbow = (.465, -.18, 1.26)
            fist = (.565, -.462, 1.02)
            pitch = -.53 if long else -1.05
        else:
            shoulder = (-sign*.02, .085, -.035)
            elbow = (.46, .57, .963)
            fist = (.365 if carry else .21, .735, 1.23)
            pitch = .965 if long else .72
        move('Shoulder'+side, shoulder)
        move('Elbow'+side, (sign*elbow[0], *elbow[1:]))
        if sign > 0:
            yaw = (.0, -.12, -.07, -.22)[kit]
            move('Grip', fist, Quaternion(r.Z, yaw) @ Quaternion(X, pitch))
        else:
            move('Support', (-fist[0], *fist[1:]))

    for c in list(bones['Left glove'].constraints)[1:]:
        c.influence = 0
    for name, group in r.groups.items():
        visible = name in ('Lynch', KITS[kit])
        for ob in group.objects:
            ob.hide_render = ob.hide_viewport = not visible
            ob.keyframe_insert('hide_render', frame=frame)
            ob.keyframe_insert('hide_viewport', frame=frame)


def export():
    OUT.mkdir(exist_ok=True, parents=True)
    if '--edited' not in sys.argv:
        cover.setup()
        scene = bpy.context.scene
        scene.frame_end = 4*len(KITS)
        scene.render.resolution_x = scene.render.resolution_y = 240
        for k in range(len(KITS)):
            for p in range(4):
                pose(k, p)
        scene.frame_set(1)
        r.camera(62, False)
        bpy.ops.wm.save_as_mainfile(filepath=str(r.OUT/'sprint.blend'))
    scene = bpy.context.scene
    for angle in ANGLES:
        r.camera(angle, False)
        for k in range(len(KITS)):
            for p in range(4):
                scene.frame_set(1+4*k+p)
                scene.render.filepath = str(OUT/f'{angle}_{k}_{p}.png')
                bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    export()
