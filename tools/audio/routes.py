"""Additional in-engine stereo tests. Values are GBA keys and refresh counts."""
from pathlib import Path

CROSSFIRE = """0 80
266 2
32 58
0 20
256 20
257 8
256 16
2 2
16 88
0 30
32 58
0 80
"""
WALK = '0 120\n8 4\n0 20\n64 626\n0 180\n16 90\n0 134\n32 94\n0 620\n130 10\n0 122\n64 345\n0 78\n130 10\n0 36\n64 344\n0 192\n'
PATROL = """0 78
10 4
0 84
16 36
32 64
16 28
0 62
64 670
0 200
"""
SHELF = """0 72
10 4
64 640
0 480
""" + ("272 24\n257 54\n2 2\n32 60\n0 50\n" * 9)
EXTRA = {'crossfire':CROSSFIRE, 'patrol':PATROL, 'shelf':SHELF,
         'coincident':CROSSFIRE.replace('256 20\n257 8','256 24\n257 4'),
         'tracking':WALK.replace('8 4\n','10 4\n',1)}
# Stop just inside the Gallery. Slide the shoulder into the middle of the
# opposing patrols while the radio is still out of earshot.
DUO = """0 80
10 2
64 154
0 14
32 20
0 260
"""
# One lateral step puts the first patrol close to a panning boundary.
# Both passes have identical actor paths. Only the camera moves with R.
AIM = "0 80\n10 2\n32 2\n0 34\n256 240\n0 44\n"

COMBAT = (Path('trials/radio/combat.txt')).read_text()
GALLERY = "0 80\n10 2\n64 180\n0 300\n64 400\n0 60\n"
SCENARIOS = {
    **EXTRA, 'duo':DUO, 'combat': COMBAT, 'gallery': GALLERY, 'aim': AIM,
    # Equip on pause. The title keys only audition the three cues.
    'rifle': CROSSFIRE.replace('266 2\n','266 2\n4 2\n16 2\n0 2\n4 2\n',1),
    'shotgun': CROSSFIRE.replace('266 2\n','266 2\n4 2\n16 2\n0 2\n16 2\n0 2\n4 2\n',1),
    'idle': AIM.replace('256 240', '0 240'),
    'steady': EXTRA['tracking'].replace('0 120\n', '0 60\n2 4\n0 56\n', 1),
}
# Move one simulation tic later so a station update samples the camera
# near a gain threshold. Keep both update alignments in the timing suite.
for camera in ('tracking', 'steady'):
    SCENARIOS[camera+'Late'] = SCENARIOS[camera].replace('0 20\n', '0 22\n', 1)
