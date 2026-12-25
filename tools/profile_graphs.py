"""Build disposable graph ROMs and measure actual publications and fresh renders."""

import json
from pathlib import Path
import subprocess
import tempfile
from types import SimpleNamespace

from tools import profile_renderer as meter
from tools.test_profiles import build, dense, fixture, fork, recessed_fork


def link(root, benchmark, *, shop=False):
    out = root / ("benchmark" if benchmark else "release")
    subprocess.run(
        [
            "make",
            "-s",
            "-j4",
            f"GB={out}",
            f"PROFILE_DIR={root}",
            f"SHOP_GAME={1 if shop else ''}",
            f"BENCHMARK={int(benchmark) if benchmark else ''}",
            str(out / "main.gba"),
        ],
        check=True,
    )
    elf = out / "main.elf"
    audit = subprocess.check_output(
        [
            "python3",
            "tools/check_gba_link.py",
            *(["--turn-overlay"] if shop else []),
            "--rom",
            str(out / "main.gba"),
            "--elf",
            str(elf),
            "--map",
            str(out / "main.map"),
            "--objdump",
            "arm-none-eabi-objdump",
        ],
        text=True,
    )
    rom = out / "main.gba"
    return (
        SimpleNamespace(rom=rom),
        meter.symbols(elf),
        dict(rom=rom.stat().st_size, audit=audit.splitlines()),
    )


def sweep(world, args, table, shot):
    poses = []
    # Sample both sides of every chamber centerline. Use actual flat
    # heights at the midpoint, including on the uphill/downhill runs.
    for i, room in enumerate(world["render_plan"]["rooms"]):
        z = (room["start"] + room["end"]) // 2
        floor = next(
            line
            for line in world["linedefs"]
            if line["front_sector"] == i
            and world["vertices"][line["v0"]]["z"] < world["vertices"][line["v1"]]["z"]
        )
        a, b = [world["vertices"][floor[v]]["y"] for v in ("v0", "v1")]
        for y in ((a + b) // 2 + 512, (room["high"] + room["low"]) // 2):
            # Force a different eye position for every sample. The
            # separate release pitch route exercises row-cache reuse.
            for pitch in (-2600, 0, 2600):
                for fov in (5461, 10923, 16384):
                    for x in (-640, 0, 640):
                        poses.append((x, y, z, pitch, fov, i))
    rows = ",\n".join("{%d,%d,%d,%d,%d,%d}" % pose for pose in poses)
    script = (
        meter.lua_prelude(table, shot)
        + """
while emu:read16(diagnostics)==0 do emu:runFrame() end
timerStart()
local poses={"""
        + rows
        + """}
for i,p in ipairs(poses) do
 setPose(p[1],p[2],p[3],p[4],p[5])
 waitPose()
 local s=samples+((emu:read16(count)-2)%3)*44
 assert(emu:read16(s+28)==p[6], 'wrong chamber')
 print("PROFILE|RENDER|"..emu:read32(s+4).."|"..emu:read16(s+36).."|"..emu:read16(s+38))
end
for i=-4,4 do
 setPose(i*160,0,START_Z,0,10923)
 waitPose()
 local s=samples+((emu:read16(count)-2)%3)*44
 print("PROFILE|STRAFE|"..emu:read32(s+4).."|"..emu:read32(s+8))
end
local a=SPRITE_DIAGNOSTICS
for _,fov in ipairs({5461,10923,16384}) do
 setPose(0,0,START_Z,0,fov)
 waitPose()
 local s=samples+((emu:read16(count)-2)%3)*44
 print("PROFILE|ACTORS|"..fov.."|"..emu:read16(a).."|"..emu:read16(a+10).."|"..
       emu:read16(a+6).."|"..emu:read16(a+16).."|"..emu:read16(a+14).."|"..emu:read32(s+4))
end
setPose(0,-512,START_Z,0,10923)
waitPose()
emu:runFrame()
emu:screenshot(screenshot)
"""
    )
    start = world["render_plan"]["rooms"][0]["start"] + 768
    script = script.replace("START_Z", str(start))
    script = script.replace("SPRITE_DIAGNOSTICS", str(table["spriteDiagnostics"]))
    lines = meter.run(args, script)
    strafe = [
        list(map(int, line.split("|")[2:])) for line in lines if line.startswith("PROFILE|STRAFE|")
    ]
    samples = [
        list(map(int, line.split("|")[2:])) for line in lines if line.startswith("PROFILE|RENDER|")
    ]
    if len(samples) != len(poses) or any(rejected or conflicts for _, rejected, conflicts in samples):
        raise ValueError("incomplete sweep, rejected hits or composition conflict")
    fields = ("fov", "active", "admitted", "dropped", "lineDrops", "peak", "cycles")
    actors = [
        dict(zip(fields, map(int, line.split("|")[2:])))
        for line in lines if line.startswith("PROFILE|ACTORS|")
    ]
    if len(actors) != 3 or any(a["peak"] > 1210 for a in actors):
        raise ValueError("incomplete or over-budget OBJ sample")
    times = [t for t, _, _ in samples]
    return dict(
        actors=actors,
        strafe=strafe,
        poses=len(times),
        median=meter.percentile(times, 1, 2),
        p95=meter.percentile(times, 95, 100),
        maximum=max(times),
        overBudget=sum(t > 561792 for t in times),
        worst=poses[times.index(max(times))],
    )


def main():
    results = {}
    out = Path("build/graphs")
    out.mkdir(exist_ok=True, parents=True)
    generators = {
        "dense": dense,
        "spread": lambda root: dense(root, spread=True),
        "chain": lambda root: fixture(root, 8, long=True),
        "fork": fork,
        "nested": recessed_fork,
        "sixteen": lambda root: fixture(root, 16, long=True),
    }
    for name, generate in generators.items():
        with tempfile.TemporaryDirectory(dir=out) as tmp:
            root = Path(tmp).resolve()
            world = build(root, *generate(root))
            args, table, release = link(root, False)
            # Exercise real input from the authored spawn in release builds.
            routes = {
                "forward": [(64, 300)],
                "strafe": [(32, 24), (16, 48), (32, 24)] * 3,
                "pitch": [(1, 24), (2, 48), (1, 24)] * 3,
            }
            pacing = {
                k: meter.measure_route(args, table, [(0, 110)] + route, 110)
                for k, route in routes.items()
            }
            args, table, bench = link(root, True)
            cycles = sweep(world, args, table, out / (name + ".png"))
            results[name] = dict(release=release, benchmark=bench, cycles=cycles, pacing=pacing)
            print(
                name,
                cycles["p95"],
                cycles["overBudget"],
                {k: v["fps"] for k, v in pacing.items()},
                flush=True,
            )
    (out / "report.json").write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    main()
