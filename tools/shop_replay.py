"""Verify the production ROM and measure preparation in a separate timer build."""
from collections import Counter
import json
from pathlib import Path
import subprocess
from types import SimpleNamespace

from PIL import Image
from profile_renderer import run, symbols, percentile


def replay(rom, out, handheld):
    elf = rom.with_suffix(".elf")
    table = symbols(elf)
    status = int(subprocess.check_output([
        "arm-none-eabi-gdb", "-nx", "-batch", "-ex",
        'printf "%u\\n", &((Game*)gameStorage)->session.status', str(elf)
    ], text=True).splitlines()[-1])
    script = f"""
local handheld = {json.dumps(handheld)}
local display = {table["frames::displayIndex"]}
local status = {status}
local sprites = {table["spriteDiagnostics"]}
local diag = {table["rendererDiagnostics"]}
local cost = {table.get("frameCost", "nil")}
local out = {json.dumps(str(out))}
""" + Path(__file__).with_suffix(".lua").read_text()
    lines = run(SimpleNamespace(rom=rom), script)
    assert lines[-1] == "PROFILE|END|4|3|7|299", lines[-1]
    groups = {}
    for line in lines[:-1]:
        _, kind, stage, *fields = line.split("|")
        assert kind == ("COST" if "frameCost" in table else "FLIP")
        groups.setdefault(stage, []).append(tuple(map(int, fields)))
    groups["clear"] = sum((groups[k] for k in ("arcade", "crossing", "gallery")), [])
    groups["turn"] = [r for k, rows in groups.items() if k != "clear" for r in rows if r[-1]]
    return groups


def measure(handheld):
    mode = "handicam" if handheld else "steady"
    out = Path("build/shop", mode).resolve()
    out.mkdir(parents=True, exist_ok=True)
    frames = replay(Path("main.gba"), out, handheld)
    for name, hp, ammo in [("ready",3,3), ("hit",2,3), ("down",0,3), ("block",3,3),
                           ("fire",3,2), ("gate",3,3), ("clear",3,0), ("clean",0,0)]:
        with Image.open(out / (name+".png")) as capture:
            assert capture.size == (240,160)
            image = capture.convert("RGB")
        def count(x, color):
            return sum(image.getpixel((x+i*8,8)) == color for i in range(3))
        assert count(23,(255,74,99)) == hp, name
        assert count(213,(255,189,90)) == ammo, name
    timing = replay(Path("build/gba-bench/main.gba"), out, handheld)
    report = {}
    for name, rows in frames.items():
        if name == "turn":
            gaps = Counter(b[0]-a[0] for k, route in frames.items() if k not in ("turn", "clear")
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
    assert all(set(r["intervals"]) == {2} and r["peak"] < 561792 for r in report.values())


if __name__ == "__main__":
    measure(True)
    measure(False)
