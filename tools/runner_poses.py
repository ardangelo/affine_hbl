"""Frame numbers are one-based in Blender. Source indices are zero-based."""
ANGLES = (22, 62, 157, -26, 0, 112, -158, -113, -68)
GUARDS = (('Roof-01', 2, 97), ('Electro-04', 1, 99))  # Model, kit, ready frame
KITS = ('Free', 'Pistol', 'Rifle', 'Shotgun')
CLOSE = (16, 17, 18, 22, 23)
ACTIONS = {
    0: 'Ready', 1: 'Walk L', 2: 'Pass L', 3: 'Walk R', 4: 'Pass R',
    5: 'Run L', 6: 'Drive L', 7: 'Run R', 8: 'Drive R',
    9: 'Left', 10: 'Right', 11: 'Cover', 12: 'Rise', 13: 'Plant', 14: 'Tuck',
    15: 'Raise', 16: 'Sight', 17: 'Fire', 18: 'Reach', 22: 'Lift', 23: 'Seat',
}


def frame(kit, action):
    return 1 + 24 * kit + action


def action_id(angle, index):
    if index >= 32:
        return (17, 18, 22, 23)[index-32]
    if angle == 0:
        return index + 5
    if angle != 22 and index in (2, 4):
        return index + 4
    return index


def source_id(angle, index):
    """Share two passing renders on each secondary, non-sprint-only view."""
    return action_id(angle, index) if angle and index < 9 else index


def layout():
    for angle in ANGLES:
        for kit in (1, 0, 2, 3):
            for index in ACTIONS:
                if (not kit and index > 14) or (angle != 22 and index > 8):
                    continue
                if (angle == 0 and index >= 4) or (index in range(1, 9) and kit != 2):
                    continue
                yield angle, kit, index
    for kit in range(1, 4):
        for index in range(32, 36):
            yield 22, kit, index
