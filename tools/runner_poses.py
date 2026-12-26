"""Frame numbers are one-based in Blender. Source indices are zero-based."""
ANGLES = (22, 62, 157, -26, 0, 112, -158, -113, -68)
GUARDS = (('Roof-01', 2, 97), ('Electro-04', 4, 99))  # Model, kit, ready frame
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


# RunnerView order, omitting the head-on sprint-only view 3.
WALK_ANGLES = (22, -26, 62, 112, 157, -158, -113, -68)
COVER_STILLS = ('Jamb', 'Lean', 'Lean fire', 'Reach round', 'Over top', 'Down',
                'Drag', 'Push off', 'Down sight', 'Down fire', 'Fall', 'Low',
                'Rise', 'Rail aim', 'Rail fire')
CRAWL = tuple((angle, phase) for angle in WALK_ANGLES for phase in range(4))
COVER_NAMES = COVER_STILLS + tuple(f'Crawl {a}° {p}' for a, p in CRAWL)
COVER_FLASH = (2, 3, 4, 9, 14)


def cover_available(kit, i):
    return bool(kit) or i in (0, 5, 6, 7, 10, 11, 12) or i >= len(COVER_STILLS)


def cover_layout():
    """Source column and mirror flag, in one-based CoverPose order."""
    for cols in (range(12), range(12, 15)):
        for mirror in (False, True):
            for i in cols:
                yield i, mirror
    for i in range(len(COVER_STILLS), len(COVER_NAMES)):
        yield i, False


# Each cell holds a 64x64 pose and has a corresponding projected muzzle.
# The rise is a transition. The close view has four extra yaw samples.
AIM_VIEWS = ('shoulder', 'standing', 'rail', 'lean', 'ground', 'rise')


def aim_layout():
    for kit in (1, 2, 3):
        for view in AIM_VIEWS:
            if view == 'rise':
                yield kit, view, 0, 0, 0
                continue
            for fire in (0, 1):
                for pitch in (-1, 0, 1):
                    for yaw in range(-4, 3) if view == 'shoulder' else (-2, 0, 2):
                        yield kit, view, fire, yaw, pitch
