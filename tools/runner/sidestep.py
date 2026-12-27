"""Four lateral walk beats per direction and carry on the packed L01 rig.

Author with blender -b -P tools/runner/sidestep.py. To re-render an edited
rig use blender -b build/runner/sidestep.blend -P tools/runner/sidestep.py
-- --edited.
"""
from pathlib import Path
import sys

import bpy
from mathutils import Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cover
import rig as r

OUT = r.OUT / 'sidestep'
X = (1, 0, 0)
Y = (0, 1, 0)

# Coordinates along travel, downrange and up. From the wide plant to
# the gather the lead sole travels back at the speed of the floor.
# The trailing boot then pushes off while the front knee opens out.
BEATS = (
    # name, seated weight, leading knee and boot, following knee and boot
    ('Reach', -.05, (.37,.23,.61), (.42,.14,.32), (-.38,.08,.46), (-.34,-.10,.10)),
    ('Land',  -.01, (.47,.22,.48), (.60,.12,.10), (-.40,.04,.47), (-.60,-.10,.12)),
    ('Draw',   .07, (.33,.25,.45), (.34,.12,.10), (-.13,.18,.49), (-.44,-.15,.32)),
    ('Close',  .02, (.20,.30,.46), (.08,.12,.10), (-.23,.14,.43), (-.08,-.10,.10)),
)


def pose(frame, sign, kit, phase):
    scene = bpy.context.scene
    side = 'Right' if sign > 0 else 'Left'
    name, shift, lead, plant, follow, recover = BEATS[phase]
    scene.timeline_markers.new(f'{side} {r.KITS[kit]} {name}', frame=frame)
    bones = r.rig.pose.bones

    def key(name, position, rotation=None):
        bone = bones[name]
        bone.location = position
        bone.keyframe_insert('location', frame=frame)
        if rotation is not None:
            bone.rotation_quaternion = rotation
            bone.keyframe_insert('rotation_quaternion', frame=frame)

    # Keep the coat still across the waist seam. Transfer weight underneath
    # the hem with the two hip sockets, then roll over the supporting foot.
    hips = Vector((-.055*sign, -.04, .83))
    chest = Vector((.105*sign, .15, 1.50))
    key('Pelvis', hips)
    key('Chest', chest-hips)
    key('Neck', (.028*sign, .022, 0))
    key('Head', (0, 0, 0), Quaternion(r.Z, -.52*sign) @ Quaternion(Y, -.08*sign)
        @ Quaternion(X, -.16))
    for limb, direction in (('.L', -1), ('.R', 1)):
        front = direction == sign
        knee, boot = (lead, plant) if front else (follow, recover)
        key('Hip'+limb, (sign*shift, .04 if front else -.04, -.025 if phase == 1 else 0))
        key('Knee'+limb, (sign*knee[0], *knee[1:]))
        toe = (-.29, 0, 0, 0)[phase] if front else (0, -.14, -.68, 0)[phase]
        turn = -.78 if front else .11
        key('Foot'+limb, (sign*boot[0], *boot[1:]), Quaternion(r.Z, turn*sign) @ Quaternion(X, toe))

    # Keep the firing hand on the right. Turn the support hand with the
    # fore-end so the left step never requires a reflected weapon.
    if kit:
        pistol = kit == 1
        reach = .135 if sign > 0 else -.112 if pistol else -.014
        grip = chest + Vector((reach, .505 if pistol else .30, -.090))
        yaw = -.34 if sign > 0 else .93 if pistol else 1.13
        rot = Quaternion(r.Z, yaw) @ Quaternion(X, .18 if pistol else .39)
        support = grip + rot @ r.PROPS[kit].socket('Support')
    else:
        grip = chest + Vector((.52, .34, -.115))
        support = chest + Vector((-.52, .34, -.115))
        rot = Quaternion()
    key('Grip', grip, rot)
    key('Support', support)
    for limb, direction, wrist in (('.L', -1, support), ('.R', 1, grip)):
        root = chest + Vector((direction*.265, 0, -.08))
        offset = Vector((0, -.055*sign*direction, -.025*sign*direction))
        distance = wrist-root-offset
        offset += distance.normalized()*max(0, distance.length-.66)
        key('Shoulder'+limb, offset)
        key('Elbow'+limb, r.elbow(root+offset, wrist, direction))

    for label, group in r.groups.items():
        visible = label in ('Lynch', r.KITS[kit])
        for obj in group.objects:
            obj.hide_render = obj.hide_viewport = not visible
            obj.keyframe_insert('hide_render', frame=frame)
            obj.keyframe_insert('hide_viewport', frame=frame)
    r.camera(22 if sign > 0 else -26, False)
    scene.camera.keyframe_insert('location', frame=frame)
    scene.camera.keyframe_insert('rotation_euler', frame=frame)


def export():
    OUT.mkdir(exist_ok=True, parents=True)
    jobs = [(sign, kit, phase) for sign in (-1, 1) for kit in range(len(r.KITS))
            for phase in range(len(BEATS))]
    if '--edited' not in sys.argv:
        cover.setup()
        for constraint in list(r.rig.pose.bones['Left glove'].constraints)[1:]:
            constraint.influence = 0
        scene = bpy.context.scene
        scene.render.resolution_x = scene.render.resolution_y = 240
        scene.frame_end = len(jobs)
        for frame, args in enumerate(jobs, 1):
            pose(frame, *args)
        scene.frame_set(1)
        bpy.ops.wm.save_as_mainfile(filepath=str(OUT.with_suffix('.blend')))
    scene = bpy.context.scene
    for frame, (sign, kit, phase) in enumerate(jobs, 1):
        scene.frame_set(frame)
        scene.render.filepath = str(OUT/f'{sign}_{kit}_{phase}.png')
        bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    export()
