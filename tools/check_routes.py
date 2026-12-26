"""Check release cadence and separate probe cost against recorded GBA inputs."""
import argparse
import json
from pathlib import Path
import sys

# Pocket runs this driver from its own exported source tree.
sys.path.insert(0, str(Path.cwd()))
from tools.capture_route import record


def verify(route, release, probe, directory):
    inputs = json.loads(route.read_text())
    frames = sum(count for _, count in inputs)
    directory.mkdir(parents=True, exist_ok=True)
    info = record(release, inputs, directory, True)
    cost = record(probe, inputs, directory, False)
    report = dict(release=info, probe=cost)
    (directory/'timing.json').write_text(json.dumps(report, indent=2)+'\n')
    print(f"{route}: {info['intervals']} intervals, {cost['peakCycles']} peak cycles", flush=True)
    if info['intervals'] != {2: frames-1} or cost['samples'] != frames:
        raise SystemExit(f"{route}: expected {frames} frames at two refreshes, late {info['late'][:5]}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('routes', nargs='+', help='Recording paths under trials, without .json')
    parser.add_argument('--target', choices=['cart', 'pocket', 'longplay'], default='cart')
    args = parser.parse_args()
    build = Path('build')
    release = build/('gba-cart' if args.target == 'cart' else 'gba-silent-'+args.target)/'main.gba'
    probe = build/('gba-bench-'+args.target)/'main.gba'
    for name in args.routes:
        verify(Path('trials')/(name+'.json'), release, probe, build/'replays'/args.target/name)


if __name__ == '__main__':
    main()
