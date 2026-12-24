"""Independent output trees for the projection comparison."""
import os
from pathlib import Path

mode = os.environ.get('KL2_MODE', 'dual')
if mode not in ('dual', 'single', 'aligned', 'open', 'canopy', 'offset', 'chain', 'terrain'):
    raise ValueError(f'Unknown KL2_MODE {mode!r}')
chain_mode = mode in ('chain','terrain')
padding = 28 if mode == 'terrain' else 32
# Cached views clamp overscan at lookup. Only the direct sampler copies edges.
ready_pair = (81 if chain_mode else 81+padding,)*2
out = Path(__file__).resolve().parents[2]/'build/kl2'
if mode != 'dual':
    out = out/mode

# Only the unadjusted single-plane control accepts a larger counter step.
join_limit = {'single': 6, 'aligned': 2, 'dual': 2}.get(mode)


def align_counter(doc):
    # In the control map the two lips are one unit below the eye. Match
    # drop/depth at the two anchors by lowering the gallery lip in the draft.
    # The arcade distance is 7.25 - (6 - 620/256), the gallery is 24.25 - 20.
    drop = round(256 * 4.25 / (1.25 + 620/256)) / 256
    changes = 0
    for layer in doc['layers']:
        for obj in layer.get('objects', []):
            if obj.get('name') not in ('Gallery', 'Gallery-bed1', 'Gallery-front', 'Gallery-back'):
                continue
            for point in obj.get('polygon', obj.get('polyline', [])):
                if point['x'] in (24.25, 25) and point['y'] == 1:
                    point['y'] = drop
                    changes += 1
    if changes != 6:
        raise ValueError('The gallery counter in the alignment study has changed')


def layout(doc):
    """Exercise the same pair of anchors with different YZ boundaries."""
    if mode == 'aligned':
        align_counter(doc)
    if mode not in ('open', 'canopy', 'offset'):
        return
    groups = {layer['name']: layer['objects'] for layer in doc['layers']}
    if mode == 'offset':
        # Shorten the first room, extend the second. Keep its far wall fixed.
        for group in ('sectors', 'linedefs'):
            for obj in groups[group]:
                for p in obj.get('polygon', obj.get('polyline', [])):
                    if p['x'] == 18:
                        p['x'] = 16
        for obj in groups['things']:
            if obj['name'] == 'lamp':
                obj['x'] -= 2
        for probe in groups['camera-probes']:
            if probe['name'] in ('Near portal', 'Past portal'):
                probe['x'] -= 2

    # Replace just the interior profile of each sector. Keep the portal,
    # rear, shutter and their authored materials and layer ordering.
    for room in groups['sectors']:
        name = room['name']
        gallery = name == 'Gallery'
        points = room['polygon'][:4]
        lo, hi = points[0]['x'], points[2]['x']
        for group in ('linedefs', 'sidedefs'):
            def line_id(obj):
                if group == 'linedefs':
                    return obj['name']
                return next(p['value'] for p in obj['properties'] if p['name'] == 'linedef')
            groups[group][:] = [o for o in groups[group] if not line_id(o).startswith(name+'-')]

        def profile(kind, path):
            for i, (a,b) in enumerate(zip(path,path[1:])):
                tag = f'{name}-{kind}{i}'
                groups['linedefs'].append(dict(name=tag, x=0, y=0,
                    properties=[dict(name='front_sector',value=name)],
                    polyline=[dict(x=x,y=y) for x,y in (a,b)]))
                vertical = a[0] == b[0]
                material = 'rail' if vertical else kind
                props = dict(linedef=tag, side='front', layer='lane1' if gallery else 'lane0',
                             material=f'{name}-{material}',texture_v0=56 if vertical else 0,
                             texture_v1=64)
                groups['sidedefs'].append(dict(properties=[dict(name=k,value=v) for k,v in props.items()]))

        floor = [(lo,3),(hi,3)]
        ceiling = [(hi,-7),(lo,-7)]
        if mode == 'canopy':
            # Matching soffits with a clear floor beneath them.
            z = 27 if gallery else 10.578125
            ceiling[1:1] = [(z+2,-7),(z+2,-2.25),(z,-2.25),(z,-7)]
        if mode == 'offset' and gallery:
            # A deliberate discontinuity at the join, only on the exit side.
            floor[1:1] = [(26,3),(26,0.75),(28,0.75),(28,3)]
        profile('floor',floor)
        profile('ceiling',ceiling)
        room['polygon'] = [dict(x=x,y=y) for x,y in reversed(floor+ceiling)]
