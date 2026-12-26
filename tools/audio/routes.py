"""Additional in-engine stereo tests. Values are GBA keys and refresh counts."""
from pathlib import Path

CROSSFIRE = """0 80
8 2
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
# Movement alone stops at a counter. Give each vault its own A press,
# including both counters on the way back to the Arcade.
WALK_OUT = '1 40\n64 132\n1 40\n64 414\n'
RUN_BACK = '576 204\n1 40\n576 80\n1 40\n576 80\n'
WALK = ('0 120\n8 4\n0 20\n' + WALK_OUT +
        '0 180\n16 90\n0 134\n32 94\n0 620\n130 10\n0 122\n' +
        RUN_BACK + '0 78\n130 10\n0 36\n64 30\n' + WALK_OUT + '0 192\n')
PATROL = """0 78
8 4
0 84
16 36
32 64
16 28
0 62
""" + WALK_OUT + """0 200
"""
SHELF = """0 72
8 4
""" + WALK_OUT + """0 480
""" + ("272 24\n257 54\n2 2\n32 60\n0 50\n" * 9)
EXTRA = {'crossfire':CROSSFIRE, 'patrol':PATROL, 'shelf':SHELF,
         'coincident':CROSSFIRE.replace('256 20\n257 8','256 24\n257 4'),
         'tracking':WALK}
# Listen to a pair of guard footsteps as the player vaults, then
# repeat the same approach with an about-face for reversed stereo.
GALLERY = "0 80\n8 2\n1 40\n64 140\n0 300\n1 40\n64 360\n0 60\n"
DUO = GALLERY.replace('0 300\n', '0 270\n130 2\n0 28\n')
# Position the Lookout close to a panning boundary. Both passes
# have identical actor paths. Only the camera moves with R.
AIM = "0 80\n8 2\n32 32\n0 4\n256 240\n0 44\n"

COMBAT = Path('trials/radio/combat.txt').read_text().replace('264 2\n','8 2\n',1)
SCENARIOS = {
    **EXTRA, 'duo':DUO, 'combat': COMBAT, 'gallery': GALLERY, 'aim': AIM,
    # Equip on pause. The title keys only audition the three cues.
    'rifle': CROSSFIRE.replace('8 2\n','8 2\n4 2\n16 2\n0 2\n4 2\n',1),
    'shotgun': CROSSFIRE.replace('8 2\n','8 2\n4 2\n16 2\n0 2\n16 2\n0 2\n4 2\n',1),
    'idle': AIM.replace('256 240', '0 240'),
    'steady': EXTRA['tracking'].replace('0 120\n', '0 60\n2 4\n0 56\n', 1),
}
# Move one simulation tic later so a station update samples the camera
# near a gain threshold. Keep both update alignments in the timing suite.
for camera in ('tracking', 'steady'):
    SCENARIOS[camera+'Late'] = SCENARIOS[camera].replace('0 20\n', '0 22\n', 1)
