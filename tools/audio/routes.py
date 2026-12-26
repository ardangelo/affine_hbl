"""Additional in-engine stereo tests. Values are GBA keys and refresh counts."""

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
# A attaches to the rail. Release, then hold Up+A to vault.
VAULT = '1 2\n0 2\n65 36\n'
WALK_OUT = VAULT + '64 132\n' + VAULT + '64 414\n'
RUN_BACK = '576 204\n' + VAULT + '576 80\n' + VAULT + '576 80\n'
# Recover from sustained fire before turning back in each room.
RETURN = '0 640\n1 2\n0 14\n130 2\n0 22\n' + RUN_BACK
WALK = ('0 120\n8 4\n0 20\n' + WALK_OUT + RETURN +
        '0 58\n1 2\n0 18\n130 10\n0 36\n64 30\n' + WALK_OUT + '0 192\n')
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
# Listen to both guards from the front and after turning towards
# the arch. Strafe before the turn to separate the two channels.
GALLERY = '0 80\n8 2\n' + VAULT + '64 132\n0 8\n' + VAULT + '64 360\n0 60\n'
DUO = '0 80\n8 2\n' + VAULT + '576 80\n16 4\n130 2\n0 30\n' + VAULT + '0 74\n'
# Position the Lookout close to a panning boundary. Both passes
# have identical actor paths. Only the camera moves with R.
AIM = "0 80\n8 2\n32 32\n0 4\n256 240\n0 44\n"

COMBAT = ("0 80\n8 2\n32 24\n1 2\n0 86\n256 16\n257 22\n1 8\n258 2\n256 18\n16 50\n0 6\n"
          "65 20\n0 34\n64 8\n576 44\n0 12\n576 24\n16 26\n1 2\n0 72\n"
          "256 16\n257 22\n32 48\n2 2\n0 90\n256 16\n257 42\n0 98\n")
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
