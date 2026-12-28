"""Capture the player sheets from Kane on the existing player controls."""
from pathlib import Path
import sys

import bpy

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / 'build/kane/player'
sys.path.insert(0, str(ROOT / 'tools/runner'))
import cover
import crouch
import recovery
import rig
import skin
import sprint
import vault
from runner_poses import ANGLES, CLOSE, COVER_STILLS, action_id, frame, layout


def bind(controls, model, group):
    skin.SOURCE = OUT.parent
    skin.bind(controls, 'Kane', group)
    if '--motion' in sys.argv:
        # The motion tools index the coat by Lynch's mesh ID for the hem fit.
        jacket = next(o for o in group.objects if o['PRM mesh'] == 1463)
        jacket['PRM mesh'] = 1619


def holds():
    scene = bpy.context.scene
    rig.rig = scene.objects['Runner controls']
    for name in rig.MODELS:
        bpy.data.collections[name].hide_render = True
    group = bpy.data.collections.new('Kane')
    scene.collection.children.link(group)
    bind(rig.rig, 'Kane', group)
    scene.render.resolution_x = scene.render.resolution_y = 240
    for angle, kit, action in layout():
        if action in range(1, 9):
            continue
        scene.frame_set(frame(kit, action_id(angle, action)))
        rig.camera(angle, action in CLOSE)
        scene.render.filepath = str(OUT / 'armory' / f'{angle}_{kit}_{action}.png')
        bpy.ops.render.render(write_still=True)


def motion():
    rig.OUT = OUT
    rig.bind = bind
    for module in (sprint, recovery, vault):
        module.OUT = OUT / module.__name__
    sprint.export()
    recovery.export()
    vault.export()
    crouch.OUT = OUT / 'crouch'
    crouch.export()
    cover.setup()
    scene = bpy.context.scene
    scene.render.resolution_x = scene.render.resolution_y = 240
    for kit in range(4):
        for i in range(len(COVER_STILLS), len(cover.NAMES)):
            pose = cover.pose(kit, i)
            scene.frame_set(pose)
            scene.render.filepath = str(OUT / 'crawl' / f'{kit}_{i}.png')
            bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    if '--motion' in sys.argv:
        motion()
    else:
        holds()
