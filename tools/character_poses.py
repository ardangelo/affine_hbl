"""Named full-body source poses. Both the native and reduced banks use this layout."""
from pathlib import Path
from PIL import Image

COMPOSED = Path(__file__).resolve().parents[1] / 'build/characters'
SPRINT_END = (72+76)*13
WEAPONS = ('pistol', 'rifle', 'shotgun', 'subgun')
# Order follows the camera angles in runner_poses.WALK_ANGLES. Sprint adds
# the straight-ahead view between the two side views.
WALK = ('forward', 'forward_left', 'right', 'back_right', 'back',
        'back_left', 'left', 'front_left')
SPRINT = WALK[:3] + ('straight',) + WALK[3:]
HAND = ('carry', 'release', 'reach', 'draw', 'present', 'transfer',
        'insert', 'press', 'seat', 'recover', 'fire', 'kick', 'settle')
CRAWL = ('plant_left', 'pull_left', 'plant_right', 'pull_right')
SHELTER = ('stand', 'low')
TRAVEL = ('plant', 'lift', 'cross', 'land', 'drop', 'fall', 'brace',
          'touch', 'settle', 'knockdown', 'ground', 'prop', 'kneel')
SCENES = (('shelter', 6, 246), ('traverse', 9, 83))


def cell(sheet, index):
    columns = sheet.width // 64
    x, y = index % columns * 64, index // columns * 64
    if index < 0 or y >= sheet.height or sheet.width % 64:
        raise ValueError(f'Invalid pose {index} in {sheet.size}')
    return sheet.crop((x, y, x+64, y+64))


class Poses:
    """An equipped character, indexed by action. Returned crops are independent."""

    def __init__(self, folder, weapon):
        kit = WEAPONS.index(weapon) + 1
        self.sheets = {}
        for name, columns, count in (('kit', 13, 2041), *SCENES):
            path = folder / f'{name}{kit}.png'
            with Image.open(path) as image:
                if (image.mode != 'P' or image.info.get('transparency') != 0
                        or image.size != (columns*64, ((count+columns-1)//columns)*64)
                        or image.getextrema()[1] > 15):
                    raise ValueError(f'Invalid indexed character sheet {path}')
                self.sheets[name] = image.copy()

    def walk(self, view, step=4, beat='carry'):
        if step not in range(5):
            raise ValueError('Expected a walk step or the resting pose')
        return cell(self.sheets['kit'], 13*(5*WALK.index(view)+step)+HAND.index(beat))

    def sprint(self, view, step):
        if step not in range(4):
            raise ValueError('Expected a sprint step')
        return cell(self.sheets['kit'], 13*(72+4*SPRINT.index(view)+step))

    def shelter(self, height, blind=False):
        return cell(self.sheets['shelter'], 87*SHELTER.index(height)+(16 if blind else 0))

    def travel(self, beat):
        return cell(self.sheets['traverse'], TRAVEL.index(beat))

    def crawl(self, view, beat):
        return cell(self.sheets['traverse'], 13+4*WALK.index(view)+CRAWL.index(beat))

    def ground_reload(self, beat):
        if beat not in HAND[1:10]:
            raise ValueError('Expected a reload beat')
        return cell(self.sheets['traverse'], 44+HAND.index(beat))
