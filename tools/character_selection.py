"""Select Longplay's fixed-size pose table before its tile reduction pass."""
from .aim_art import all_poses
from .character_poses import CRAWL, HAND, SPRINT, TRAVEL, WALK, WEAPONS, Poses


def validate(selection):
    # The hardware selector uses these slot counts. Select different beats
    # within the same timeline without changing input timing or C++ offsets.
    fields = {'walk_views': (4, WALK), 'sprint_views': (5, SPRINT),
              'reload': (3, HAND[1:10]), 'crawl': (2, CRAWL),
              'ground_reload': (3, HAND[1:10]), 'vault': (4, TRAVEL[:4])}
    if not isinstance(selection, dict) or set(selection) != set(fields):
        raise ValueError('Invalid character selection fields')
    for field, (count, allowed) in fields.items():
        poses = selection[field]
        if (not isinstance(poses, list) or len(poses) != count or
                any(name not in allowed for name in poses) or len(set(poses)) != count):
            raise ValueError(f'Invalid character selection for {field}')
        if field != 'sprint_views' and poses != sorted(poses, key=allowed.index):
            raise ValueError(f'Out-of-order character selection for {field}')
    if selection['sprint_views'] != selection['walk_views'] + ['straight']:
        raise ValueError('Sprint requires the walk views and a straight view')


def curated(folder, selection):
    """80 slots for each weapon. Mirror opposite views on the OBJ."""
    validate(selection)
    views = selection['walk_views']
    reload = selection['reload']
    legs = {}
    for weapon in WEAPONS:
        poses = Poses(folder, weapon)
        cells = []
        for view in views:
            upper = poses.walk(view).crop((0, 0, 64, 40))
            for step in range(5):
                # Use an unobstructed trouser drawing. The carried handgun
                # and the loose hand otherwise cross between the two parts.
                if (view, step) not in legs:
                    legs[view, step] = poses.walk(view, step, 'transfer').crop((0, 40, 64, 64))
                cell = upper.crop((0, 0, 64, 64))
                cell.paste(legs[view, step], (0, 40))
                cells.append(cell)
        for view in selection['sprint_views']:
            for step in range(4):
                cell = poses.sprint(view, step)
                lower = legs.setdefault(('run', view, step), cell.crop((0, 40, 64, 64)))
                cell.paste(lower, (0, 40))
                cells.append(cell)
        cells.extend(poses.walk(views[0], beat=b) for b in (*reload, 'fire', 'settle'))
        for height in ('stand', 'low'):
            cells.extend((poses.shelter(height), poses.shelter(height, blind=True)))
        cells.extend(poses.travel(b) for b in (*selection['vault'], 'knockdown', 'ground', 'prop', 'kneel'))
        for view in views:
            cells.extend(poses.crawl(view, beat) for beat in selection['crawl'])
        cells.extend(poses.ground_reload(b) for b in selection['ground_reload'])
        for view in views[1:]:
            for beat in (*reload, 'fire'):
                cell = poses.walk(view, beat=beat)
                cell.paste(0, (0, 32, 64, 64))
                cells.append(cell)
        if len(cells) != 80 or not all(cell.getbbox() for cell in cells):
            raise ValueError(f'Incomplete multiboot poses for {weapon}')
        yield from cells


def remap(source, ids, legs, actions, cover, aimed, sprint, folder, eyes, sockets, policy):
    """Select the shared aim body, unarmed animation and four equipped sets."""
    selection = policy['character_poses']
    validate(selection)
    old = ids.copy()
    ids.clear()
    lookup = {bytes(32): 0}

    def half(index):
        for key in old[index*32:index*32+32]:
            ids.append(lookup.setdefault(source[key], len(lookup)))

    def pair(bank, key):
        half(bank + (key & 255))
        half(bank + (key >> 8))

    def store(cell):
        for y in range(0, 64, 8):
            for x in range(0, 64, 8):
                raw = cell.crop((x, y, x+8, y+8)).tobytes()
                tile = bytes(a | b << 4 for a, b in zip(raw[::2], raw[1::2]))
                ids.append(lookup.setdefault(tile, len(lookup)))

    for cell, grip, eye in all_poses(folder, policy['runner_aim_kit']):
        store(cell)
        sockets.append(grip)
        eyes.append(eye)
    bank = len(ids)//32
    if bank != 182:
        raise ValueError('Invalid number of multiboot sight keys')
    aimed[:] = [0] + [2*i | (2*i+1) << 8 for i in range(91)]
    for view in selection['walk_views']:
        v = SPRINT.index(view)
        for step in (1, 2, 3, 4, 0):
            half(4*v)
            half(legs[5*v+step])
    for view in selection['sprint_views']:
        v = SPRINT.index(view)
        for key in sprint[17*v+1:17*v+5]:
            pair(sprint[17*v], key)
    for i in (1,)*7 + (12, 12):
        pair(cover[0], cover[i])
    for key in actions[:4]:
        pair(0, key)
    for i in (11, 6, 8, 12):
        pair(cover[0], cover[i])
    for view in selection['walk_views']:
        for phase in selection['crawl']:
            pair(cover[0], cover[31+WALK.index(view)*4+CRAWL.index(phase)])
    for _ in range(3):
        pair(cover[0], cover[6])
    ids.extend([0]*(12*64))  # The unarmed actor never reloads or shoots.
    if len(ids) != 32*(bank+160):
        raise ValueError('Unarmed selection exceeds its bank')
    for cell in curated(folder, selection):
        store(cell)
    return list(lookup), bank
