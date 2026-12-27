"""Re-light the four planted crawl keys in every authored view."""
from pathlib import Path
import sys

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cover
import rig as r

OUT = r.OUT / 'crawl'


def export():
    OUT.mkdir(exist_ok=True, parents=True)
    jobs = [(k, i) for k in range(4) for i in range(len(cover.COVER_STILLS), len(cover.NAMES))]
    if '--edited' not in sys.argv:
        cover.setup()
        scene = bpy.context.scene
        scene.render.resolution_x = scene.render.resolution_y = 240
        for k, i in jobs:
            cover.pose(k, i)
        scene.frame_set(1+len(cover.COVER_STILLS))
        bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'crawl.blend'))
    scene = bpy.context.scene
    for k, i in jobs:
        scene.frame_set(1+k*len(cover.NAMES)+i)
        scene.render.filepath = str(OUT/f'{k}_{i}.png')
        bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    export()
