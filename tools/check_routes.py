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
    if route == Path("trials/marquee/side.json"):
        from PIL import Image
        # The stripe under the eye was a hole revealing the affine floor.
        # Test the tread on both passes and keep the adjacent riser dark.
        for tic in (130,141,153,240):
            with Image.open(directory/f"{tic:04d}.png") as capture:
                frame = capture.convert("RGB")
                top = frame.getpixel((120,132))
                assert top == (148,123,82), (route,tic,top)
                if tic == 130:
                    riser = frame.getpixel((145,104))
                    assert all(a < b for a,b in zip(riser,top)), riser
    cost = record(probe, inputs, directory, False)
    report = dict(release=info, probe=cost)
    (directory/'timing.json').write_text(json.dumps(report, indent=2)+'\n')
    print(f"{route}: {info['intervals']} intervals, {cost['peakCycles']} peak cycles", flush=True)
    if cost["peakCycles"] > 2*280896:
        raise SystemExit(f"{route}: probe exceeded two refreshes")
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
