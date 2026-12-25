"""Link and replay the cached turn renderer on the engine's longer map fixtures."""
from pathlib import Path
import sys
from PIL import Image

root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root))
from tools.test_profiles import build, dense, fixture, props
from replay import build_trial, replay
from variant import chain_mode


def prepare(count, name, *, wide=False, crowd=False, moving=False, swing=False,
            tight=False, cluster=False, staggered=False):
    output = root / 'build/kl2/scale' / name
    profile = output / 'profile'
    profile.mkdir(parents=True, exist_ok=True)
    if crowd:
        assert count == 8 and wide
        doc, spec = dense(profile, spread=not cluster)
    else:
        doc, spec = fixture(profile, count, long=True, density=2)
    if not wide:
        # The earlier control uses half-height openings.
        with Image.open(profile/'source.png') as sheet:
            width = 32 if count == 8 else 24
            for i in range(count-1):
                sheet.paste(i%8+2, (8, i*64+48, width-8, i*64+56))
            sheet.save(profile/'source.png', transparency=0)
    layers = {layer['name']: layer['objects'] for layer in doc['layers']}
    if staggered:
        # Four different depths, with mixed actor types and crossing paths.
        assert moving and cluster
        for i, actor in enumerate(layers['things'][:16]):
            actor['x'] -= 3 * (i % 4)
    if moving:
        for i, actor in enumerate(layers['things']):
            properties = actor['properties']
            kind = next(p['value'] for p in properties if p['name'] == 'type')
            if kind in ('sentry', 'wraith'):
                speed = (8 + 4 * (i % 4)) if staggered else 16
                properties.extend(props(velocity_x=(speed if i%2 else -speed)/256,
                                        patrol_half_width=7.5 if cluster else 7))
    spawn = layers['spawns'][0]
    spawn['y'] = -4
    for prop in spawn['properties']:
        if prop['name'] == 'fov_deg':
            prop['value'] = 68
    plan = build(profile, doc, spec)['render_plan']
    rooms = plan['rooms']
    # Start at the authored spawn. Enter two units short of each exit,
    # reappear four units into the next room, advancing 1/4 unit per tic.
    pos, z = 0, spawn['x']*256
    starts = []
    route = ['inline constexpr Elbow elbows[] = {']
    for i, room in enumerate(rooms[:-1]):
        entry = room['end'] - (2688 if tight else 512)
        assert entry > z and (entry-z)%64 == 0
        pos += (entry-z)//64
        starts.append(pos)
        z = rooms[i+1]['start'] + (768 if tight else 1024)
        route.append(f'    {{{pos},{entry},{z},{i%2}}},')
        pos += 16
    end = pos+24
    route += ['};', f'constexpr int end = {end};']
    (profile/'route.hpp').write_text('\n'.join(route)+'\n')
    config = ['KL2_SINGLE', 'KL2_CHAIN', 'KL2_TERRAIN', 'KL2_LONG_ROUTE']
    renderer = ['TURN_CACHE_PADDING 28']
    if wide:
        config.append('KL2_HANDICAM')
        renderer.append('TURN_STAGED 1')
    if crowd:
        renderer.append('TURN_CROWD 1')
    if swing:
        renderer.append('TURN_SWING 288')
    flags = ''.join(f'#define {key} 1\n' for key in config)
    if wide:
        flags += f'#define KL2_ROW_BUDGET {466000 if crowd else 451000}\n'
    (profile/'turn_config.hpp').write_text(flags)
    (profile/'turn_profile.hpp').write_text(''.join(f'#define {line}\n' for line in renderer))
    print(f'{count} rooms, {len(starts)} elbows, {plan["textureBytes"]} texture bytes', flush=True)
    build_trial(output)
    return output, starts, end


def measure(count):
    output, starts, end = prepare(count, str(count))
    for wide in (0,1):
        keys = [4 if wide else 8,8]+[64]*end+[128]*end
        data = replay(keys, f'vaults-{count}-{wide}', starts=starts, out=output)[2:]
        for i, s in enumerate(data):
            assert s[7] == min(i, 2*end-i), (i, s)
        assert data[-1][7] == 0


if __name__ == '__main__':
    assert chain_mode, 'Use KL2_MODE=chain'
    for count in (8,16):
        measure(count)
