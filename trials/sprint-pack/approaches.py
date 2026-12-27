"""Exercise different approaches to the kiosk on a built cartridge release."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from itertools import product
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path.cwd()))
from tools.capture_route import record


def approaches():
    kiosk = json.loads(Path('trials/geometry/kiosk.json').read_text())
    if kiosk[24:27] != [['Down', 1], ['Right+L', 7], ['Up+L', 25]]:
        raise ValueError('Kiosk inputs changed. Review approach position.')
    for camera, kit, count in product(('default', 'toggle'), range(4),
                                      (-7, -5, -3, -1, 0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11)):
        route = [['B', 2], ['-', 2]] if camera == 'toggle' else []
        route += kiosk[:24]
        # Switch after combat and resume without moving the player.
        if kit != 1:
            route += [['Select', 1], ['-', 1]]
            route += [['Left' if kit == 0 else 'Right', 1], ['-', 1]] * abs(kit-1)
            route += [['Select', 1]]
        route.append(kiosk[24])
        if count:
            route.append(['Right+L' if count > 0 else 'Left+L', abs(count)])
        route += [kiosk[26], ['-', 3]]
        yield (camera, kit, count), route


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rom', type=Path, default=Path('main.gba'))
    parser.add_argument('--jobs', type=int, default=4)
    args = parser.parse_args()

    def check(case):
        label, route = case
        n = sum(count for _, count in route)
        result = record(args.rom, route, Path('build'), False)
        if result['intervals'] != {2:n-1} or result['flips'] != n:
            print(label, result, flush=True)
            return False
        return True

    with ThreadPoolExecutor(args.jobs) as pool:
        results = list(pool.map(check, approaches()))
    print(f'{sum(results)}/{len(results)} approaches at two refreshes per frame')
    if not all(results):
        raise SystemExit(1)


if __name__ == '__main__':
    main()
