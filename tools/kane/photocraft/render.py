"""Render Kane on the existing Lynch rifle rig, from the eight walking views."""
from pathlib import Path
import sys

import bpy
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / 'build/kane'
sys.path.insert(0, str(ROOT / 'tools/runner'))
import cover
import rig
import skin
from runner_poses import WALK_ANGLES, frame


def prepare():
    scene = bpy.context.scene
    rig.rig = scene.objects['Runner controls']
    rig.groups = {name: bpy.data.collections[name] for name in
                  ('Lynch', 'Rifle', 'Rifle load', 'Rifle fire')}
    for name in rig.MODELS:
        bpy.data.collections[name].hide_render = True

    skin.SOURCE = OUT
    group = bpy.data.collections.new('Kane')
    scene.collection.children.link(group)
    skin.bind(rig.rig, 'Kane', group)
    # Use the same gun, socket constraints and keyed holds as Lynch.
    rig.groups['Lynch'] = group
    down = cover.pose(2, 5)
    # The pose lives between the rifle and shotgun blocks on the shared
    # timeline. Suppress the other kits, including their loose magazines.
    for name in ('Pistol', 'Shotgun', 'SMG'):
        for suffix in ('', ' load', ' fire'):
            other = bpy.data.collections.get(name + suffix)
            if other:
                other.hide_render = True
    scene.camera.animation_data_clear()
    scene.frame_set(frame(2, 0))
    scene.render.resolution_x = scene.render.resolution_y = 240
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.cycles.samples = 16
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT / 'Kane-rifle.blend'))
    return down


def frame_camera(scene, angle, down):
    rig.camera(angle, False)
    cam = scene.camera
    if down:
        cam.location.z += 2.4
        cam.rotation_euler = (Vector((0, 0, .95)) - cam.location).to_track_quat('-Z', 'Y').to_euler()
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    points = []
    for group in rig.groups.values():
        for ob in group.objects:
            if ob.hide_render or ob.type != 'MESH':
                continue
            mesh = ob.evaluated_get(deps)
            points.extend(world_to_camera_view(scene, cam, mesh.matrix_world @ v.co)
                          for v in mesh.data.vertices)
    for axis in (0, 1):
        low, high = min(p[axis] for p in points), max(p[axis] for p in points)
        if high - low > .94:
            raise ValueError(f'Pose exceeds frame at {angle}°, axis {axis}: {low}–{high}')
        shift = max(.03 - low, 0) + min(.97 - high, 0)
        cam.location -= cam.rotation_euler.to_matrix().col[axis] * (shift * cam.data.ortho_scale)


def render():
    down = prepare()
    scene = bpy.context.scene
    renders = OUT / 'render'
    renders.mkdir(exist_ok=True)
    for row, pose in enumerate((frame(2, 0), frame(2, 16), frame(2, 17), frame(2, 18), down)):
        scene.frame_set(pose)
        for col, angle in enumerate(WALK_ANGLES):
            frame_camera(scene, angle, pose == down)
            scene.render.filepath = str(renders / f'{row}_{col}.png')
            bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    render()
