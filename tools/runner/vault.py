"""Left-hand speed vault over the shop rails.

Run blender -b -P tools/runner/vault.py. Re-render edited keys with
blender -b build/runner/vault.blend -P tools/runner/vault.py -- --edited.
"""
from pathlib import Path
import sys

import bpy
from mathutils import Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cover
import rig as r
from crouch import fit_hem

OUT = r.OUT / 'vault'
X = Vector((1, 0, 0))
Y = Vector((0, 1, 0))
PHASES = ('Plant', 'Tuck', 'Swing', 'Land')


def pose(kit, phase):
    scene = bpy.context.scene
    frame = 1 + len(PHASES)*kit + phase
    scene.timeline_markers.new(r.KITS[kit]+' '+PHASES[phase], frame=frame)
    # The travel arc already lifts the player. Keep the palm down on
    # the near lip during the tuck by lowering the entire silhouette.
    r.camera(31, False)
    cam = scene.camera
    if phase == 1:
        cam.location += cam.rotation_euler.to_matrix() @ Vector((0, .246, 0))
    cam.keyframe_insert('location', frame=frame)
    bones = r.rig.pose.bones

    def move(name, point, rotation=None):
        bone = bones[name]
        bone.location = point
        bone.keyframe_insert('location', frame=frame)
        if rotation is not None:
            bone.rotation_quaternion = rotation
            bone.keyframe_insert('rotation_quaternion', frame=frame)

    # The travel arc supplies the lift. Tip the rib cage over the left
    # palm, then send the pelvis and tucked knees past it on the right.
    hip = Vector(((-.035, -.10, .738), (.159, -.06, .748),
                  (.123, .015, .814), (-.016, -.104, .692))[phase])
    chest = Vector(((-.184, .317, 1.212), (-.223, .340, 1.078),
                    (-.190, .308, 1.284), (.025, .360, 1.142))[phase])
    move('Pelvis', hip)
    move('Chest', chest-hip)
    move('Neck', (.018, .025, -.006))
    roll = (-.165, -.385, -.235, .09)[phase]
    nod = (-.30, -.125, -.155, -.34)[phase]
    move('Head', (0, 0, 0), Quaternion(Y, roll) @ Quaternion(X, nod))

    # Left toe pushes, right knee leads. The right sole takes the landing
    # before the trailing left leg catches up.
    left = (
        ((-.236, .022, .396), (-.238, -.306, .187), -.71),
        ((.199, .223, .458), (.084, -.149, .485), -1.13),
        ((.196, .350, .590), (.115, -.013, .428), -.96),
        ((-.255, -.226, .348), (-.355, -.607, .338), -1.12),
    )
    right = (
        ((.335, .295, .716), (.386, .005, .431), -.89),
        ((.637, .150, .793), (.722, -.169, .601), -1.01),
        ((.492, .383, .674), (.609, .653, .374), .066),
        ((.338, .274, .478), (.208, .302, .102), 0.),
    )
    for side, (knee, foot, pitch) in (('.L', left[phase]), ('.R', right[phase])):
        move('Knee'+side, knee)
        move('Foot'+side, foot, Quaternion(X, pitch))

    # Keep the left arm loaded on the near edge through the first half.
    # Open it behind the body to counterbalance the leg extension.
    support = Vector(((-.703, .274, .558), (-.643, .285, .266),
                      (-.888, .068, .803), (-.568, .038, .868))[phase])
    hand = Vector(((.395, .418, 1.298), (.412, .278, 1.594),
                   (.584, .152, 1.485), (.588, .377, 1.338))[phase])
    pitch = (.365, .707, .523, -.051)[phase]
    yaw = (-.284, -.363, -.304, .049)[phase]
    move('Grip', hand, Quaternion(r.Z, yaw) @ Quaternion(X, pitch))
    move('Support', support)
    for sign, side, target in ((-1, '.L', support), (1, '.R', hand)):
        # Follow the shoulder slope as the weight passes over the rail.
        slope = (.08, .161, .118, -.024)[phase]
        offset = Vector((0, -sign*.055, sign*slope))
        shoulder = chest + Vector((sign*.265, 0, -.08))
        if sign < 0:
            # Bring the palm onto the rail without pulling the shoulder
            # out of the jacket. Let the elbow break outward under load.
            pole = Vector((-.9, -.4, -.2)) if phase<2 else Vector((-.45, -.82, -.58))
            move('Shoulder.L', offset)
            move('Elbow.L', r.reach_elbow(side, shoulder+offset, target, pole))
            continue
        delta = target-shoulder-offset
        offset += delta.normalized()*max(0, delta.length-.69)
        move('Shoulder'+side, offset)
        move('Elbow'+side, r.elbow(shoulder+offset, target, sign))

    for name, group in r.groups.items():
        visible = name in ('Lynch', r.KITS[kit])
        for obj in group.objects:
            obj.hide_render = obj.hide_viewport = not visible
            obj.keyframe_insert('hide_render', frame=frame)
            obj.keyframe_insert('hide_viewport', frame=frame)


def check_clearance(scene, kit):
    # Lower half tiles are shared by every kit. Reject edits that would
    # allow a barrel, magazine or stock to cross the join.
    if kit:
        for obj in bpy.data.collections[r.KITS[kit]].objects:
            for vertex in obj.data.vertices:
                p = r.world_to_camera_view(scene, scene.camera, obj.matrix_world @ vertex.co)
                if not (0 < p.x < 1 and .5 < p.y < 1):
                    raise ValueError(f'{obj.name} outside upper half at frame {scene.frame_current}')


def export():
    OUT.mkdir(exist_ok=True, parents=True)
    if '--edited' not in sys.argv:
        cover.setup()
        fit_hem()
        scene = bpy.context.scene
        scene.frame_end = len(r.KITS)*len(PHASES)
        scene.render.resolution_x = scene.render.resolution_y = 240
        for c in list(r.rig.pose.bones['Left glove'].constraints)[1:]:
            c.influence = 0
        for kit in range(len(r.KITS)):
            for phase in range(len(PHASES)):
                pose(kit, phase)
        scene.frame_set(1+len(PHASES))
        bpy.ops.wm.save_as_mainfile(filepath=str(OUT.with_suffix('.blend')))
    scene = bpy.context.scene
    for kit in range(len(r.KITS)):
        for phase in range(len(PHASES)):
            scene.frame_set(1 + len(PHASES)*kit + phase)
            r.check_reach(scene, '.L')
            check_clearance(scene, kit)
            scene.render.filepath = str(OUT/f'{kit}_{phase}.png')
            bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    export()
