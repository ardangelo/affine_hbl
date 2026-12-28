"""Render and index Kane's socket-compatible aim bodies. Run once in Blender and once in Python."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = ROOT / 'build/kane/blender-aim'


def render():
    sys.path.insert(0, str(ROOT / 'tools/runner'))
    import aim
    import skin
    import runner_poses
    from mathutils import Vector

    # Retain the skeletal hand controls and eye anchors used by the weapon
    # overlay. The figure in the rig's player collection is Kane throughout.
    skin.SOURCE = OUT.parent
    def bind(rig, name, group):
        skin.bind(rig, 'Kane', group)
        # Align the lash centers in the two normalized rest poses.
        # Blend through the neck with the existing head weights.
        offset = Vector((0, .019, .004))
        for obj in group.objects:
            head = obj.vertex_groups.get('Head')
            if head is None:
                continue
            for v in obj.data.vertices:
                for weight in v.groups:
                    if weight.group == head.index:
                        v.co += offset*weight.weight
            obj.data.update()

    aim.r.bind = bind
    kits = [int(sys.argv[sys.argv.index('--')+1])] if '--' in sys.argv else [2, 1, 3]
    for kit in kits:
        aim.OUT = OUT / str(kit)
        aim.aim_layout = lambda: (pose for pose in runner_poses.aim_layout() if pose[0] == kit)
        aim.render()


def bake():
    import json
    from math import atan2, degrees
    from PIL import Image
    sys.path.insert(0, str(HERE))
    from bake import ART, PALETTE, finish, ink
    from tools.runner_poses import aim_layout

    manifest = (ART / 'aim.json').read_text()
    anchors = [point for kit in (1, 2, 3)
               for point in json.loads((OUT / str(kit) / 'grip.json').read_text())]
    with Image.open(ART / 'aim.png') as lynch:
        atlas = Image.new('P', lynch.size)
        atlas.putpalette(PALETTE)
        poses = zip(aim_layout(), json.loads(manifest), anchors, strict=True)
        for i, (key, row, measured) in enumerate(poses):
            kit, view, fire, angle = key
            u, v, ex, ey = row[4:]
            x, y = 64*(i%16), 64*(i//16)
            if (list(key) != row[:4] or measured[2:] != [ex, ey] or
                    (measured[0]-u)**2+(measured[1]-v)**2 > 5 or
                    abs(degrees(atan2(ey-v, u-ex))-angle) > 6):
                raise ValueError(f'Unexpected eye or grip for {key}')
            with Image.open(OUT / str(kit) / f'{i%91}.png') as source:
                if source.mode != 'RGBA' or source.size != (160, 160):
                    raise ValueError(f'Invalid render for {key}')
                raw = source.resize((64, 64), Image.Resampling.BOX)
            cell = Image.new('P', (64, 64))
            cell.putpalette(PALETTE)
            cell.putdata([ink(raw.getpixel((a, b))) for b in range(64) for a in range(64)])
            # Keep the shared grip's hand pixels where the fingers meet
            # the barrel. The two meshes differ slightly at the knuckles.
            for b in range(v-1, v+2):
                for a in range(u-1, u+2):
                    color = lynch.getpixel((x+a, y+b))
                    if 7 <= color <= 10:
                        cell.putpixel((a, b), color)
            # A profile can leave only a partial texel at the eye.
            if not cell.getpixel((ex, ey)):
                pixel = raw.getpixel((ex, ey))
                if not pixel[3]:
                    raise ValueError(f'Missing eye for {key}')
                cell.putpixel((ex, ey), ink((*pixel[:3], 255)))
            finish(cell, 'Kane')
            l, t, r, b = cell.getbbox()
            if not l or not t or r == 64 or (b == 64 and view != 'shoulder'):
                raise ValueError(f'Clipped pose for {key}')
            if not 7 <= cell.getpixel((u, v)) <= 10:
                raise ValueError(f'Missing hand for {key}')
            atlas.paste(cell, (x, y))
    atlas.save(ART / 'kane/aim.png', bits=4, transparency=0)


if __name__ == '__main__':
    if 'bpy' in sys.modules:
        render()
    else:
        bake()
