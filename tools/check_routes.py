"""Check release cadence and separate probe cost against recorded GBA inputs."""
import argparse
import json
from pathlib import Path
import sys

# Pocket runs this driver from its own exported source tree.
sys.path.insert(0, str(Path.cwd()))
from tools.capture_route import record


CONTACT_WINDOWS = {
    Path("tests/routes/enemies/pass.json"): (391, 398),
    Path("tests/routes/enemies/floorai.json"): (543, 557),
}


def check_contacts(route, masks):
    # A stretched contact may span multiple OBJ cells. Measure
    # their union on the published page, excluding the runner and partner.
    first, last = CONTACT_WINDOWS[route]
    widths = []
    for i in range(first, last+1):
        boxes = masks.get(i, [])
        if route.stem == "floorai":
            body = [b for b in boxes if b[2]<90 and b[1]>=132 and b[3]-b[1]>=13]
            runner = [b for b in boxes if 40<=(b[0]+b[2])//2<=80 and b[1]>=138 and b not in body]
            if not runner:
                raise SystemExit(f"{route} publication {i}: missing overlapping contact in {boxes}")
        else:
            body = [b for b in boxes if b[2]<100 and 100<=b[1]<133]
        if not body:
            raise SystemExit(f"{route} publication {i}: missing body support in {boxes}")
        left, right = min(b[0] for b in body), max(b[2] for b in body)
        width = right-left+1
        if len({x for l,_,r,_ in body for x in range(l,r+1)}) != width:
            raise SystemExit(f"{route} publication {i}: split body contact in {boxes}")
        widths.append(width)
    if route.stem == "floorai":
        stable = min(widths)>=46 and max(widths)-min(widths)<=4
    else:
        stable = widths[0]>=32 and widths[-1]>=48 and all(-1<=b-a<=6 for a,b in zip(widths,widths[1:]))
    if not stable:
        raise SystemExit(f"{route} publications {first}–{last}: incorrect body contact widths {widths}")


def check_oval(rows):
    # On the shopback close pass, the runner is left of the body.
    # Each row under the body must be a single span. The spans widen
    # towards the middle and taper smoothly on the other side.
    for tic in range(592, 596):
        spans = sorted((y,l,r) for y,l,r in rows.get(tic, []) if l>=95 and y>=120)
        widths = [r-l+1 for _,l,r in spans]
        if len(spans)<10 or max(widths)<78 or any(
                b[0]!=a[0]+1 for a,b in zip(spans, spans[1:])):
            raise SystemExit(f"shopback publication {tic}: split or undersized shadow {spans}")
        mid = widths.index(max(widths))
        if (min(widths[0],widths[-1])>=widths[mid] or
                any(a>b for a,b in zip(widths[:mid], widths[1:])) or
                any(a<b for a,b in zip(widths[mid:], widths[mid+1:])) or
                len({l+r for _,l,r in spans})!=1):
            raise SystemExit(f"shopback publication {tic}: uneven shadow outline {spans}")


def verify(route, release, probe, directory):
    inputs = json.loads(route.read_text())
    frames = sum(count for _, count in inputs)
    directory.mkdir(parents=True, exist_ok=True)
    window = CONTACT_WINDOWS.get(route)
    close = route.stem=="shopback" and release.parent.name=="gba-cart"
    info = record(release, inputs, directory, True, (592,595) if close else window)
    if close:
        check_oval(info["contactRows"])
    if window:
        check_contacts(route, info["contacts"])
    if route == Path("tests/routes/shop/side.json"):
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
    parser.add_argument('routes', nargs='+', help='Recording paths under tests/routes, without .json')
    parser.add_argument('--target', choices=['cart', 'pocket', 'longplay'], default='cart')
    args = parser.parse_args()
    build = Path('build')
    release = build/('gba-cart' if args.target == 'cart' else 'gba-silent-'+args.target)/'main.gba'
    probe = build/('gba-bench-'+args.target)/'main.gba'
    for name in args.routes:
        verify(Path('tests/routes')/(name+'.json'), release, probe, build/'replays'/args.target/name)


if __name__ == '__main__':
    main()
