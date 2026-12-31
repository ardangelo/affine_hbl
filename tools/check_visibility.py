"""Trace the native actor and contact decisions for the Enemies regressions."""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path
import subprocess

from tools.capture_route import KEYS


def tape(name):
    return json.loads(Path(f"trials/{name}.json").read_text())


def variants():
    # Change the approach before the case and reverse the same steps.
    for name, cut in (("enemies/pass", -1), ("enemies/floorai", -5),
                      ("marquee/ai", 16), ("marquee/shopback", 16)):
        prefix = tape(name)[:cut]
        if cut > 0:
            prefix.append(["-", 34])
        limit = 35 if cut < 0 else 24
        for offset in range(-limit, limit+1, 3):
            drift = [["Right" if offset > 0 else "Left", abs(offset)]] if offset else []
            for move in (["Up+L", "Up", "Up+R"] if cut < 0 else ["Up+L"]):
                yield f"{name}_{offset}_{move}", prefix+drift+[[move, 80 if cut < 0 else 100], ["Down", 55]]


def encode(name, commands):
    fields = [name, str(len(commands))]
    for chord, count in commands:
        fields.extend([str(sum(KEYS[key] for key in chord.split("+"))), str(count)])
    return " ".join(fields)+"\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sweep", action="store_true", help="also try 178 movement variants")
    parser.add_argument("--actors-only", action="store_true", help="report contact failures without gating")
    args = parser.parse_args()
    cases = {name: tape(name) for name in (
        "enemies/counter-backout", "enemies/counter-sprint", "marquee/lynch",
        "enemies/pass", "enemies/floorai", "marquee/shopback")}
    if args.sweep:
        cases.update(variants())
    out = Path("build/tests")/("sweep.csv" if args.sweep else "visibility.csv")
    with out.open("w") as f:
        subprocess.run(["tests/enemies_visibility.exe"], stdout=f, text=True, check=True,
                       input="".join(encode(name, seq) for name, seq in cases.items()))

    rejects = {"entries", "tiles", "row", "matrix"}
    # Check the specific slot too. A cull before admission would otherwise
    # make a resource failure disappear from the aggregate drop counters.
    required = {}
    def expect(name, slot, start, end, dead, contact=False):
        for tic in range(start, end+1):
            required[name, tic, slot] = (dead, contact)

    expect("enemies/counter-backout", 1, 545, 547, True)
    expect("enemies/counter-backout", 1, 550, 553, True)
    expect("enemies/counter-backout", 4, 550, 559, False)
    expect("enemies/counter-sprint", 0, 535, 536, True)
    expect("marquee/lynch", 0, 559, 559, True)
    expect("marquee/lynch", 1, 560, 560, False)
    expect("marquee/shopback", 1, 733, 737, True)  # turn through the counter
    expect("covered", 0, 0, 0, False, True)
    expect("covered", 0, 1, 20, True, True)
    # The display page follows the simulated step by one publication.
    expect("enemies/pass", 0, 390, 397, True, True)
    expect("enemies/floorai", 0, 542, 556, True, True)

    ranges = {"enemies/pass": (389, 399), "enemies/floorai": (525, 556)}
    # A settled pose roughly 100 pixels wide must span more than two OBJ cells.
    expect("marquee/shopback", 0, 591, 594, True, True)
    ranges["marquee/shopback"] = 591, 594
    if args.sweep:
        # Retreat under a crowded set of sprite rows. A shadow can still
        # be admitted while losing three quarters of its projected width.
        for route, first, last in (("enemies/floorai_-8_Up", 530, 539),
                                   ("enemies/floorai_-8_Up+L", 530, 539),
                                   ("marquee/ai_-15_Up+L", 450, 456),
                                   ("marquee/ai_-12_Up+L", 447, 453),
                                   ("marquee/ai_-9_Up+L", 444, 450)):
            expect(route, 0, first, last, True, True)
            ranges[route] = first, last

    actors, contacts, failures = Counter(), Counter(), Counter()
    samples = Counter()
    directions = set()
    sizes = {}
    def check_size(route, first, last):
        previous = None
        for tic in range(first, last+1):
            z, width, height, left, right, top, bottom, cx, cy = sizes[route, tic]
            # A constant one-cell shadow can look temporally stable but
            # leave most of the pose unsupported. Measure in screen pixels.
            span = right-left
            if left>0 and right<240 and (width*3<2*span-2 or width>span+2
                    or abs(cx*2-left-right)>5 or not (bottom-(bottom-top)//3-1<=cy<=bottom+1)):
                raise SystemExit(f"Misplaced body support: {route} tic {tic}, {sizes[route,tic]}")
            if previous:
                depth, w, h = previous
                if abs(width-w)>6 or abs(height-h)>2 or (z<depth and width<w-2):
                    raise SystemExit(f"Discontinuous guard support: {route} tic {tic}, "
                                     f"{previous} to {(z,width,height)}")
            previous = z, width, height
    with out.open() as f:
        for r in csv.DictReader(f):
            key = r["route"], int(r["tic"]), int(r["slot"])
            samples[r["route"]] += 1
            if key[2] == 0 and r["route"] in ranges:
                sizes[key[:2]] = tuple(int(r[k]) for k in (
                    "z", "width", "height", "left", "right", "top", "bottom", "cx", "cy"))
            if r["actor"] == "ok" and r["dead"] == r["masked"] == "1":
                directions.add(r["backward"])
            actor_failed = r["actor"] in rejects
            contact_failed = r["shadow"] in rejects
            if key in required:
                dead, contact = required.pop(key)
                actor_failed |= r["actor"] != "ok" or bool(int(r["dead"])) != dead
                contact_failed |= contact and r["shadow"] != "ok"
            if actor_failed or (contact_failed and not args.actors_only):
                failures[key] += 1
                if len(failures) <= 10:
                    print(f"{key}: actor {r['actor']}, shadow {r['shadow']}")
            actors[r["actor"]] += 1
            contacts[r["shadow"]] += 1
    print(f"{out}: {len(cases)} routes, actors {dict(actors)}, contacts {dict(contacts)}")
    for name, commands in cases.items():
        if samples[name] != 5*sum(n for _, n in commands):
            raise SystemExit(f"Incomplete trace on {name}")
    if required or directions != {"0", "1"}:
        raise SystemExit(f"Missing slot or camera coverage: {required}, {directions}")
    if not args.actors_only and not failures:
        for route, (first, last) in ranges.items():
            check_size(route, first, last)
    if failures:
        raise SystemExit(f"{len(failures)} unexpected actor or contact rejections")


if __name__ == "__main__":
    main()
