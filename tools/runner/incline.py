"""Render the grade variants on the same controls and cameras as the flat gait.

ALSOFT_DRIVERS=null OCIO=$PWD/build/kl2/L01/native.ocio blender -b --python-exit-code 1 -P tools/runner/incline.py
python3 tools/runner/incline_bake.py
"""
import sys
from pathlib import Path

import bpy
from mathutils import Quaternion

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cover
import rig as r
import sprint

OUT = r.OUT / 'incline'
ANGLES = (22, -26, 0, 157, -158)

# +Y forward, +Z up. Each pair is the weight-bearing leg and the
# recovering leg. Specify knee, ankle and boot pitch around the X axis.
# Use the original pelvis, coat, shoulder swing and weapon sockets.
WALK_UP = (
    # Strike high, roll off the toe of the lower boot.
    (((.205, .385, .635), (.175, .30, .22), .34),
     ((.19, -.065, .465), (.185, -.325, .172), -.58)),
    # Step through on a flexed knee with the other heel tucked.
    (((.18, .17, .49), (.15, -.026, .10), .30),
     ((.216, .407, .689), (.238, .045, .46), -.28)),
)
WALK_DOWN = (
    # Brake on the heel, back knee folds over the high step.
    (((.19, .222, .507), (.175, .273, .078), .061),
     ((.2, .082, .576), (.205, -.33, .285), -.49)),
    (((.19, .215, .51), (.155, -.035, .171), -.28),
     ((.208, .326, .606), (.23, .135, .27), -.45)),
)
RUN_UP = (
    # Shorter backswing than on the flat. Lift the lead knee over
    # the next riser and extend the ankle on the trailing leg.
    (((.24, .396, .655), (.18, .421, .263), .31),
     ((.219, -.535, .473), (.29, -.801, .351), -.78)),
    (((.18, .216, .439), (.15, -.08, .099), .243),
     ((.246, .31, .71), (.277, -.061, .534), -.825)),
)
RUN_DOWN = (
    # Reach forward with a straighter shin, then absorb the impact
    # on the support knee while the rear boot recovers.
    (((.206, .283, .492), (.169, .48, .119), .087),
     ((.24, -.546, .508), (.29, -.872, .588), -1.22)),
    (((.195, .222, .445), (.159, .025, .158), -.224),
     ((.24, .222, .446), (.291, -.201, .485), -1.08)),
)


def legs(cycle, phase, frame):
    lead = 1 if phase < 2 else -1
    bones = r.rig.pose.bones
    for side, sign in (('.L', -1), ('.R', 1)):
        knee, foot, toe = cycle[phase % 2][sign != lead]
        for name, point in (('Knee', knee), ('Foot', foot)):
            bone = bones[name + side]
            bone.location = (sign*point[0], *point[1:])
            bone.keyframe_insert('location', frame=frame)
        boot = bones['Foot'+side]
        boot.rotation_quaternion = Quaternion(sprint.X, toe)
        boot.keyframe_insert('rotation_quaternion', frame=frame)


def export():
    OUT.mkdir(exist_ok=True, parents=True)
    for group, cycle in enumerate((WALK_UP, WALK_DOWN, RUN_UP, RUN_DOWN)):
        if group % 2 == 0:
            cover.setup()
            scene = bpy.context.scene
            scene.render.resolution_x = scene.render.resolution_y = 240
        for phase in range(4):
            if group < 2:
                r.pose(2, 1+phase)
                frame = r.frame(2, 1+phase)
            else:
                sprint.pose(0, phase)
                frame = 1+phase
            legs(cycle, phase, frame)
            scene.frame_set(frame)
            for angle in ANGLES:
                if not angle and group < 2:
                    continue
                r.camera(angle, False)
                scene.render.filepath = str(OUT/f'{angle}_{4*group+phase}.png')
                bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    export()
