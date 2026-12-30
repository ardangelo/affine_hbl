"""Verify the production ROM and measure preparation in a separate timer build."""
from collections import Counter
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace

from PIL import Image
if __package__:
    from . import audio_budget
    from .profile_renderer import run, symbols, percentile
else:
    import audio_budget
    from profile_renderer import run, symbols, percentile


QUARTER = 8
ABOUT_FACE = 12
TURNS = {
    "pursuit": (QUARTER, QUARTER, ABOUT_FACE, QUARTER, QUARTER),
    "west": (QUARTER, QUARTER),
    "east": (QUARTER, QUARTER),
    "offset": (QUARTER, QUARTER),
}

if __package__:
    from . import replay_target as target
else:
    import replay_target as target

suffix = target.suffix


def replay(rom, out, handheld, chain=None, *, fork=False, direct=False):
    elf = rom.with_suffix(".elf")
    table = symbols(elf)
    status, attached, fallen, crossing, bearing = subprocess.check_output([
        "arm-none-eabi-gdb", "-nx", "-batch", "-ex",
        'printf "%u %u %u %u %u\\n", &((Game*)gameStorage)->session.status, '
        '&((Game*)gameStorage)->session.status.cover.attached, '
        '&((Game*)gameStorage)->session.status.cover.down, '
        '&((Game*)gameStorage)->session.status.cover.crossing, '
        '&((Game*)gameStorage)->session.status.bearing', str(elf)
    ], text=True).splitlines()[-1].split()
    script = f"""
local direct = {json.dumps(direct)}
local fork = {json.dumps(fork)}
local chain = {json.dumps(chain is not None)}
local handheld = {json.dumps(handheld)}
local display = {table["frames::displayIndex"]}
local status = {status}
local bearing = {bearing}
local attached, fallen, crossing = {attached}, {fallen}, {crossing}
local sprites = {table["spriteDiagnostics"]}
local diag = {table["rendererDiagnostics"]}
local cost = {table.get("frameCost", "nil")}
local upload = {table.get("runnerUpload", "nil")}
local out = {json.dumps(str(out))}
""" + Path(__file__).with_suffix(".lua").read_text()
    lines = run(SimpleNamespace(rom=rom), script)
    expected = "PROFILE|FORK" if fork else "PROFILE|CHAIN" if chain else "PROFILE|END|4|3|7|376"
    assert lines[-1] == expected, lines[-1]
    groups = {}
    uploads = []
    for line in lines[:-1]:
        _, kind, stage, *fields = line.split("|")
        if kind == "UPLOAD":
            uploads.append([stage, *map(int, fields)])
            continue
        assert kind == ("COST" if "frameCost" in table else "FLIP")
        groups.setdefault(stage, []).append(tuple(map(int, fields)))
    if "runnerUpload" in table:
        assert len(uploads)==sum(map(len,groups.values()))
        (out/"uploads.json").write_text(json.dumps(uploads))
    if fork:
        return groups
    # Diagnostics report Q8 travel from the start of the route. Require
    # uninterrupted turn pages across each join in both directions.
    if chain:
        walks = [("chain",chain)]
    else:
        walks = []
        # A fast following build can replace live diagnostics by the time
        # Lua observes a page flip. The timer sequence samples every build.
        if not direct and "frameCost" in table:
            expected = [i for duration in TURNS["pursuit"] for i in range(1, duration)]
            assert [r[-1] for r in groups["pursuit"] if r[-1]] == expected, "incomplete committed turn"
    for name,paths in walks:
        rows = groups[name]
        pairs = [(a[-1],b[-1]) for a,b in zip(rows,rows[1:]) if a[-1] and b[-1]]
        for prev, path in zip(paths, paths[1:]):
            if prev["end"] != path["start"]:
                continue
            seam = path["start"]-paths[0]["start"]
            assert any(a < seam <= b for a,b in pairs), "missing forward handoff"
            assert any(b < seam <= a for a,b in pairs), "missing reverse handoff"
    if chain:
        return groups["chain"]
    groups["clear"] = sum((groups[k] for k in ("arcade", "crossing", "gallery")), [])
    groups["turn"] = [r for k, rows in groups.items() if k != "clear" for r in rows if r[-1]]
    return groups


def check_holdout():
    # Replay a separate release configuration. A preparation timer on its
    # own cannot tell us whether video publication still makes VBlank.
    cycles = audio_budget.CYCLES
    rom = Path(f"build/gba-holdout-{cycles}{suffix}/main.gba")
    subprocess.run(["make", "-s", "-j4", f"AUDIO_HOLDOUT={cycles}", str(rom)], check=True)
    for handheld in (True, False):
        camera = "handicam" if handheld else "steady"
        gaps = Counter()
        for direct in (False, True):
            out = target.root / "holdout" / camera
            if direct:
                out /= "direct"
            out.mkdir(parents=True, exist_ok=True)
            groups = replay(rom, out.resolve(), handheld, direct=direct)
            if direct:
                groups = {"direct": groups["clear"]}
            for name, rows in groups.items():
                if name in ("turn", "clear"):
                    continue  # Aggregates overlap or join disjoint runs.
                intervals = Counter(b[0]-a[0] for a,b in zip(rows, rows[1:]))
                if set(intervals) != {2}:
                    raise ValueError(f"{camera} {name}: {intervals} with {cycles} audio cycles")
                gaps.update(intervals)
        print(camera, "audio holdout", cycles, "cycles", gaps, flush=True)
    subprocess.run([sys.executable, "tools/regression.py", "--stress",
                    "--rom", rom, "--elf", rom.with_suffix(".elf")], check=True)


def check_ammo(image, expected, name):
    """Read both decimal glyphs on the published HUD, including a dry magazine."""
    digits = [(62,81,73,69,62), (0,66,127,64,0), (98,81,73,73,70), (34,65,73,73,54),
              (24,20,18,127,16), (39,69,69,69,57), (62,73,73,73,48), (1,113,9,5,3),
              (54,73,73,73,54), (6,73,73,73,62)]
    def glyph(start):
        return tuple(sum(1 << y for y in range(7)
                         if image.getpixel((x,5+y)) == (255,239,222))
                     for x in range(start,start+5))
    observed = glyph(220), glyph(227)
    if expected is None:
        assert all(value not in digits for value in observed), (name, observed)
    else:
        assert observed == tuple(digits[d] for d in divmod(expected,10)), (name, observed, expected)
    assert (image.getpixel((215,8)) == (255,189,90)) == bool(expected), name


def measure(handheld, *, root=target.root, release=target.release,
            timer=Path(f"build/gba-bench{suffix}/main.gba")):
    mode = "handicam" if handheld else "steady"
    out = (root/mode).resolve()
    out.mkdir(parents=True, exist_ok=True)
    frames = replay(release, out, handheld)
    for name, hp, ammo in [("ready",0,15), ("stockroom",2,15), ("hit",2,15), ("survive",1,15), ("block",3,15),
                           ("fire",3,14), ("gate",3,15), ("clear",3,12), ("clean",0,None)]:
        with Image.open(out / (name+".png")) as capture:
            assert capture.size == (240,160)
            image = capture.convert("RGB")
        def count(x, color):
            return sum(image.getpixel((x+i*8,8)) == color for i in range(3))
        assert count(23,(255,74,99)) == hp, name
        check_ammo(image, ammo, name)
    timing = replay(timer, out, handheld)
    cold = out / "direct"
    cold.mkdir(exist_ok=True)
    frames["direct"] = replay(release, cold, handheld, direct=True)["clear"]
    timing["direct"] = replay(timer, cold, handheld, direct=True)["clear"]
    # The combat crossing contains only the first elbow. Include the
    # exit build, whose orbit counter already reads zero again.
    crossing = timing["crossing"]
    duration = QUARTER
    start = next(i for i, row in enumerate(crossing) if row[-1] == 1)
    arch = crossing[start:start+duration]
    assert [r[-1] for r in arch] == [*range(1, duration), 0]
    costs = [r[1] for r in arch]
    print(mode, "archway", len(costs), "tics, median", percentile(costs,1,2),
          "p95", percentile(costs,95,100), "peak", max(costs))
    for route, order in TURNS.items():
        samples = timing[route]
        starts = [i for i,r in enumerate(samples) if r[-1]==1]
        assert len(starts)==len(order)
        peaks = []
        for i,n in zip(starts, order):
            window = samples[i:i+n]
            assert [r[-1] for r in window] == [*range(1,n),0]
            peaks.append(max(r[1] for r in window))
        print(mode,route,"turn peaks including exit",peaks)
    report = {}
    for name, rows in frames.items():
        if name == "turn":
            gaps = Counter(b[0]-a[0] for k, route in frames.items() if k not in ("turn", "clear", "direct")
                           for a, b in zip(route, route[1:]) if a[-1] and b[-1])
        else:
            gaps = Counter(b[0]-a[0] for a, b in zip(rows, rows[1:]))
        samples = timing[name]
        assert len(rows) >= 50 and (name == "turn" or all(b[0]==a[0]+1 for a,b in zip(samples,samples[1:])))
        cycles = [s[1] for s in samples]
        report[name] = dict(intervals=gaps, peakRow=max(r[5] for r in rows),
                            peakOAM=max(r[6] for r in rows), median=percentile(cycles,1,2),
                            p95=percentile(cycles,95,100), peak=max(cycles))
        print(mode, name, report[name], "peak sample", max(samples,key=lambda a:a[1]))
    (out / "performance.json").write_text(json.dumps(report, indent=2)+"\n")
    for name, result in report.items():
        assert set(result["intervals"]) == {2}, (mode, name, result)
        audio_budget.check_preparation(f"{mode} {name}", result["peak"])


def check_chain():
    from .profile_graphs import link
    from .test_profiles import build, camera_fixture, gen

    out = Path("build/shop/chain").resolve()
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as folder:
        root = Path(folder)
        world = build(root, *camera_fixture(root), actors=gen.ROOT)
        args, _, _ = link(root, False, shop=True)
        rows = replay(args.rom, out, True, world["camera_paths"])
        gaps = Counter(b[0]-a[0] for a,b in zip(rows,rows[1:]))
        turns = sum(bool(a[-1] and b[-1]) for a,b in zip(rows,rows[1:]))
        print("Three rooms, two gates", gaps, "in-turn intervals", turns)
        assert set(gaps) == {2} and turns >= 90


def check_fork():
    from .profile_graphs import link
    from .test_profiles import build, camera_fork, gen

    out = Path("build/shop/fork").resolve()
    out.mkdir(parents=True, exist_ok=True)
    world = build(out, *camera_fork(out), actors=gen.ROOT)
    release, _, info = link(out, False, shop=True)
    print("Fork", info)
    frames = replay(release.rom, out, True, fork=True)
    timer, _, _ = link(out, True, shop=True)
    timing = replay(timer.rom, out, True, fork=True)
    for arm, walk in zip(("lower","upper"),world["camera_routes"], strict=True):
        rows = frames[arm]
        gaps = Counter(b[0]-a[0] for a,b in zip(rows,rows[1:]))
        cycles = [r[1] for r in timing[arm]]
        print(arm, gaps, "p95", percentile(cycles,95,100), "peak", max(cycles))
        assert set(gaps)=={2} and max(cycles)<audio_budget.FRAME_CYCLES
        segments = [world["camera_paths"][i] for i in walk["indices"]]
        for path in segments[1:]:
            seam = path["start"]-segments[0]["start"]
            crossings = [b[-1]-a[-1] for a,b in zip(rows,rows[1:]) if a[-1] and b[-1]
                         and min(a[-1],b[-1]) <= seam < max(a[-1],b[-1])]
            assert crossings == [112,-112], (arm, seam, crossings)
    assert (out / "upper.png").read_bytes() != (out / "lower.png").read_bytes()


if __name__ == "__main__":
    measure(True)
    measure(False)
    check_holdout()
    if __package__ and not target.longplay:
        check_chain()
        check_fork()
