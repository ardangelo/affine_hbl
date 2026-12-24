"""Link and replay the cached turn renderer on the engine's longer map fixtures."""
from pathlib import Path
import sys
from PIL import Image

root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root))
from tools.test_profiles import build, fixture
from replay import build_trial, replay
from variant import chain_mode


def measure(count):
    output = root / f'build/kl2/scale/{count}'
    profile = output / 'profile'
    profile.mkdir(parents=True, exist_ok=True)
    doc, spec = fixture(profile, count, long=True, density=2)
    # Narrow the apertures to limit the visible span of the adjoining rooms.
    with Image.open(profile/'source.png') as sheet:
        width = 32 if count == 8 else 24
        for i in range(count-1):
            sheet.paste(i%8+2, (8, i*64+48, width-8, i*64+56))
        sheet.save(profile/'source.png', transparency=0)
    layers = {layer['name']: layer['objects'] for layer in doc['layers']}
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
        entry = room['end'] - 512
        assert entry > z and (entry-z)%64 == 0
        pos += (entry-z)//64
        starts.append(pos)
        z = rooms[i+1]['start'] + 1024
        route.append(f'    {{{pos},{entry},{z},{i%2}}},')
        pos += 16
    end = pos+24
    route += ['};', f'constexpr int end = {end};']
    (profile/'route.hpp').write_text('\n'.join(route)+'\n')
    (profile/'turn_config.hpp').write_text('#define KL2_SINGLE 1\n#define KL2_CHAIN 1\n#define KL2_TERRAIN 1\n#define KL2_LONG_ROUTE 1\n')
    (profile/'turn_profile.hpp').write_text('#define TURN_CACHE_PADDING 28\n')
    print(f'{count} rooms, {len(starts)} elbows, {plan["textureBytes"]} texture bytes', flush=True)
    build_trial(output)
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
