"""Extract the shared directional poses and attach a shortened companion rifle."""
import json
from math import degrees, atan2, cos, hypot, radians, sin
from pathlib import Path
import re

from PIL import Image

if __package__:
    from .character_poses import cell, SPRINT_END
    from .runner_poses import AIM_ANGLES
else:
    from character_poses import cell, SPRINT_END
    from runner_poses import AIM_ANGLES


def _separate(pose, key, kit, angle, close=False):
    """Keep the receiver in the hand and trim the barrel along the authored bore."""
    ex, ey = key['eye']
    mx, my = key['muzzle']
    hx, hy = key.get('Grip', key.get('grip'))
    dx, dy = mx-ex, my-ey
    length = hypot(dx, dy)
    ink = pose.load()

    # Grip is the wrist, below the bore. The HUD needs a contact on
    # the sight line. The pistol grip is farther forward than a rifle's.
    # Keep a long enough baseline for the foreshortened standing views.
    reach = max(4, length * (2/3 if kit == 1 else 3/7))
    theta = radians(angle)
    tx, ty = reach*cos(theta), reach*sin(theta)
    positions = (((x-ex-tx)**2 + (y-ey+ty)**2, y, x)
                 for y in range(64) for x in range(64)
                 if ink[x,y] and (x-ex)**2 + (y-ey)**2 >= 9
                 and abs(degrees(atan2(ey-y, x-ex))-angle) <= 6)
    closest = min(positions, default=None)
    if not closest or not ink[ex,ey] or not ink[hx,hy] or (close and (ex,ey) != (32,26)):
        raise ValueError(f'Disconnected aim contact for kit {kit} at {angle} degrees')
    _, v, u = closest

    # The muzzle burst spans a wider area than the barrel. Protect the
    # wrist and the fingers crossing the receiver in the close shots.
    limit = (u-ex)*dx + (v-ey)*dy
    radius = 2 if close else 1
    for y in range(64):
        for x in range(64):
            if not ink[x,y] or max(abs(x-hx), abs(y-hy)) <= radius:
                continue
            along = (x-ex)*dx + (y-ey)*dy
            if along <= limit or (close and 7 <= ink[x,y] <= 10 and along < 0.6*length**2):
                continue
            across = (x-ex)*dy - (y-ey)*dx
            if abs(across) <= (6 if close else 4)*length or (x-mx)**2 + (y-my)**2 <= (10 if close else 6)**2:
                ink[x,y] = 0
    return pose, u | v << 8, ex | ey << 8


def _body(folder, kit, actor, close):
    contacts = json.loads((folder / 'contacts.json').read_text())[kit-1]
    if len(contacts) != 108:
        raise ValueError(f'Incomplete aim contacts for kit {kit}')
    with Image.open(folder / actor / f'kit{kit}.png') as sheet:
        # Six full-body stages precede the six shoulder stages.
        for i, angle in enumerate(AIM_ANGLES * 2, 54 if close else 0):
            yield _separate(cell(sheet, SPRINT_END+i), contacts[i], kit, angle, close)


def standing(folder: Path, kit: int, actor=''):
    """Yield standing poses with packed HUD and eye coordinates, idle then recoil."""
    yield from _body(folder, kit, actor, False)


def all_poses(folder: Path, kit: int):
    """Yield one complete bank in runner_poses.aim_layout order."""
    if kit not in (1, 2, 3):
        raise ValueError('Expected a Longplay sight bank')
    yield from _body(folder, kit, '', True)
    yield from standing(folder, kit)
    keys = json.loads((folder / 'environment.json').read_text())
    with Image.open(folder / f'shelter{kit}.png') as cover, Image.open(folder / f'traverse{kit}.png') as ground:
        def shelter(base, stage, a):
            # The three level stages sit together. The higher views
            # follow the other cover facings in eight-angle strips.
            i = base+stage if not a else base+44+stage*8+a
            return _separate(cell(cover, i), keys['shelter'][kit-1][i], kit, AIM_ANGLES[a])

        for base in (105, 18):  # over the rail, around the jamb
            for stage in (0, 1):
                for a in range(len(AIM_ANGLES)):
                    yield shelter(base, stage, a)
        for i, angle in enumerate(AIM_ANGLES * 2, 54):
            pose = cell(ground, i)
            key = keys['traverse'][kit-1][i]
            pose, grip, eye = _separate(pose, key, kit, angle)
            if kit == 2 and not angle:
                # The level rifle crosses the raised boot. Restore its
                # unlit outline from the idle key beneath the barrel.
                left, top = (grip & 255)+1, (eye >> 8)+2
                pose.paste(cell(ground, 54).crop((left, top, 64, top+5)), (left, top))
            yield pose, grip, eye
        # The lower recovery stage provides the intermediate rise.
        yield shelter(105, 2, 3)


def rifle_cells(folder: Path, actor, reach_limit):
    """Shorten the rifle for a nearby target, leaving the companion's stance intact."""
    header = (Path(__file__).resolve().parents[1] / 'game/render/Barrels.hpp').read_text()
    profile = header.split('rifle[] = {')[1].split('}')[0]
    gun = [int(word, 16) for word in re.findall(r'0x[\da-f]+', profile)]
    stock = [0x0123310, 0x0012310, 0x0013410, 0x01234f5, 0x0124510, 0x0124510]
    contacts = json.loads((folder / "contacts.json").read_text())[1]
    for i, (pose, grip, eye) in enumerate(standing(folder, 2, actor)):
        u, v = grip & 255, grip >> 8
        dx, dy = u-(eye & 255), (eye >> 8)-v
        length = hypot(dx, dy)
        co, si = dx/length, dy/length
        mx, my = contacts[i]["muzzle"]
        reach = min(reach_limit, max(2, round(hypot(mx-u, my-v))))
        for y in range(1, 31):
            for x in range(1, 63):
                along = round((x-u)*co - (y-v)*si)
                cross = round((x-u)*si + (y-v)*co)
                if i >= 9 and 0 <= along-reach <= 2 and abs(cross) <= 2-along+reach:
                    ink = 6 if abs(cross)+along-reach < 2 else 11
                elif -len(stock) <= along < reach and -2 <= cross <= 2:
                    column = stock[along] if along < 0 else gun[round(along*(len(gun)-1)/(reach-1))]
                    ink = column >> (4*(3+cross)) & 15
                else:
                    continue
                if ink:
                    pose.putpixel((x, y), ink)
        yield pose
        yield pose.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
