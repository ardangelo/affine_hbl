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
# Vault the first vent, turn right at the opening and reach the Gallery rail.
VAULT = '1 2\n0 2\n65 2\n0 38\n'
RIGHT = '18 2\n0 14\n'
LEFT = '34 2\n0 14\n'
TO_GALLERY = VAULT + '576 32\n' + RIGHT + '576 44\n'
# Follow the Wayfinding route through the Stockroom partitions.
TO_SHELF = (TO_GALLERY + VAULT + '576 50\n' + LEFT +
            '576 38\n592 30\n576 98\n544 42\n576 62\n528 20\n576 84\n'
            '528 20\n576 60\n544 20\n576 18\n')
# Turn beside the speaker and retrace the final three openings out of range.
RETURN = '0 80\n130 2\n0 26\n544 20\n576 80\n528 20\n576 84\n528 20\n576 80\n'
WALK = ('0 120\n8 4\n0 20\n' + TO_SHELF + RETURN +
        '0 58\n130 2\n0 26\n576 80\n528 20\n576 84\n528 20\n576 80\n544 20\n0 192\n')
PATROL = '0 78\n10 2\n' + TO_GALLERY + '0 640\n'
SHELF = ('0 72\n8 2\n' + TO_SHELF + '0 480\n' +
         '272 24\n257 54\n2 2\n32 60\n0 50\n' * 9)
EXTRA = {'crossfire':CROSSFIRE, 'patrol':PATROL, 'shelf':SHELF,
         'coincident':CROSSFIRE.replace('256 20\n257 8','256 24\n257 4'),
         'tracking':WALK}
# Two consecutive guard contacts during the second vault. Delay the
# reverse view by four tics to align the contacts with the about-face.
GALLERY = '0 80\n8 2\n' + TO_GALLERY + VAULT + '0 80\n'
DUO = '0 80\n8 2\n0 8\n' + TO_GALLERY + '16 4\n130 2\n0 30\n' + VAULT + '0 100\n'
# Position the Lookout close to a panning boundary. Both passes
# have identical actor paths. Only the camera moves with R.
AIM = "0 80\n8 2\n32 32\n0 4\n256 240\n0 44\n"

# After the seventh shot, back up from the wall and enter the Gallery for the second call.
COMBAT = ("0 80\n8 2\n32 24\n1 2\n0 86\n256 16\n257 22\n1 8\n258 2\n256 18\n16 50\n0 6\n"
          "65 20\n0 34\n64 8\n576 44\n0 12\n576 24\n16 26\n1 2\n0 72\n"
          "256 16\n257 22\n32 48\n2 2\n0 90\n256 16\n257 42\n0 98\n"
          "640 20\n" + RIGHT + "576 48\n0 64\n")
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
