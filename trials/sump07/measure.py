"""Measure release publications and separately time frame preparation in mGBA."""
from collections import Counter
import hashlib
import json
from pathlib import Path
import sys
from types import SimpleNamespace

from PIL import Image

here = Path(__file__).resolve().parent
root = here.parents[1]
sys.path.insert(0, str(root))
from tools import profile_renderer as meter

build = root / "build/sump07"
out = build / "captures"
out.mkdir(parents=True, exist_ok=True)
release = build / "Sump07.gba"


def replay(variant, rom):
    syms = meter.symbols(build / variant / "main.elf")
    script = f"""
local display = {syms["frames::displayIndex"]}
local status = {syms["shiftStatus"]}
local sprites = {syms["spriteDiagnostics"]}
local diag = {syms["rendererDiagnostics"]}
local cost = {syms.get("shiftCost", "nil")}
local out = {json.dumps(str(out))}
""" + (here/"replay.lua").read_text()
    try:
        lines = meter.run(SimpleNamespace(rom=rom), script)
    except SystemExit as exc:
        raise SystemExit(str(exc)[-1500:]) from None
    (out/f"{variant}.txt").write_text("\n".join(lines)+"\n")
    if not lines or not lines[-1].startswith("PROFILE|END|4|3|7|"):
        raise SystemExit(f"{variant} failed to clear with seven shots and full health")
    groups = {}
    for line in lines[:-1]:
        _, kind, stage, *fields = line.split("|")
        assert kind == ("FLIP" if variant == "gba" else "COST")
        groups.setdefault(stage, []).append(tuple(map(int, fields)))
    groups["clear"] = sum((groups[k] for k in ("intake","crossing","turbines")), [])
    return groups


def verify_hud():
    # Read the hardware output, including the OBJ palette, instead of the game state.
    for name, hp, ammo in [("ready",3,3), ("hit",2,3), ("down",0,3), ("block",3,3),
                           ("fire",3,2), ("gate",3,3), ("clear",3,0), ("clean",0,0)]:
        with Image.open(out / (name+".png")) as capture:
            assert capture.size == (240,160)
            image = capture.convert("RGB")
        def count(x, color):
            return sum(image.getpixel((x+i*8,8)) == color for i in range(3))
        assert count(23,(255,74,99)) == hp, name
        assert count(213,(255,189,90)) == ammo, name


def distribution(values):
    return dict(median=meter.percentile(values, 1, 2),
                p95=meter.percentile(values, 95, 100), peak=max(values))


flips = replay("gba", release)
verify_hud()
costs = replay("timing", build / "Sump07-timing.gba")
report = dict(romSha256=hashlib.sha256(release.read_bytes()).hexdigest(), routes={})
for stage, rows in flips.items():
    gaps = Counter(b[0]-a[0] for a,b in zip(rows, rows[1:]))
    samples = costs[stage]
    if len(rows)<50 or min(gaps)<2 or any(b[0]!=a[0]+1 for a,b in zip(samples,samples[1:])):
        raise SystemExit(f"Incomplete measurement for {stage}")
    metrics = dict(
        publications=len(rows), refreshIntervals=dict(gaps),
        fps=round((len(rows)-1)*16777216/280896/(rows[-1][0]-rows[0][0]), 3),
        scenePeakObjCycles=max(row[3] for row in rows),
        scenePeakEntries=max(row[4] for row in rows),
        timedFrames=len(samples),
        prepCycles=distribution([row[1] for row in samples]),
        hudCycles=distribution([row[2] for row in samples]),
    )
    print(stage, metrics)
    report["routes"][stage] = metrics
(build/"performance.json").write_text(json.dumps(report,indent=2)+"\n")
