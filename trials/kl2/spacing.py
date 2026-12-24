"""Change the approach and both straights without regenerating the BSP."""
import json
import os
from variant import mode, out


def read():
    route = json.loads((out/'route.json').read_text())
    return route['starts'], route['end']


def configure():
    approach = int(os.environ.get('KL2_APPROACH', 26))
    gap = int(os.environ.get('KL2_GAP', 16 if mode == 'terrain' else 12))
    if not (1 <= approach <= 35 and 4 <= gap <= 60):
        raise ValueError('Expected KL2_APPROACH in 1..35 and KL2_GAP in 4..60')
    starts = [approach+i*(16+gap) for i in range(3)]
    # Keep each incoming view fixed. Move the outgoing anchor in its
    # own sector, preserving exactly 64 Q8 units per straight step.
    anchors = [(9*256,40*256+128-gap*64), (40*256+128,70*256+64-gap*64),
               (70*256+64,84*256)]
    end = starts[-1]+16+24
    text = 'inline constexpr Elbow elbows[] = {\n'
    for i, (t, (a,b)) in enumerate(zip(starts,anchors)):
        text += f'    {{{t},{a},{b},{str(i==1).lower()}}},\n'
    text += f'}};\nconstexpr int end = {end};\n'
    (out/'profile/route.hpp').write_text(text)
    (out/'route.json').write_text(json.dumps(dict(starts=starts,end=end,anchors=anchors)))


if __name__=='__main__':
    configure()
