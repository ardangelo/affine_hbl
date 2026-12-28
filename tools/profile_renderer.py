#!/usr/bin/env python3
import argparse
from collections import Counter
import hashlib
import json
import os
import statistics
import subprocess
import tempfile
from pathlib import Path


def symbols(elf: Path):
    output = subprocess.check_output(
        ["arm-none-eabi-nm", "-C", str(elf)], text=True)
    result = {}
    for line in output.splitlines():
        fields = line.split(maxsplit=2)
        if len(fields) == 3:
            try:
                result[fields[2]] = int(fields[0], 16)
            except ValueError:
                pass
    return result


def percentile(values, numerator, denominator):
    if not values:
        return 0
    ordered = sorted(values)
    index = (len(ordered) * numerator + denominator - 1) // denominator - 1
    return ordered[max(0, min(index, len(ordered) - 1))]


def lua_prelude(table, screenshot):
    required = [
        "rendererBenchmarkSamples", "rendererBenchmarkSampleCount",
        "rendererBenchmarkControl", "rendererDiagnostics",
        "frames::buffers", "frames::lightingBuffers", "frames::displayIndex",
    ]
    missing = [name for name in required if name not in table]
    if missing:
        raise SystemExit("missing ELF symbols: " + ", ".join(missing))
    return f'''local samples=0x{table["rendererBenchmarkSamples"]:08x}
local count=0x{table["rendererBenchmarkSampleCount"]:08x}
local control=0x{table["rendererBenchmarkControl"]:08x}
local diagnostics=0x{table["rendererDiagnostics"]:08x}
local frames=0x{table["frames::buffers"]:08x}
local lighting=0x{table["frames::lightingBuffers"]:08x}
local displayIndex=0x{table["frames::displayIndex"]:08x}
local screenshot={json.dumps(str(screenshot))}
local function signed16(v) if v>=0x8000 then return v-0x10000 else return v end end
local function signed32(v) if v>=0x80000000 then return v-0x100000000 else return v end end
local function timerStart()
 emu:write16(0x04000102,0); emu:write16(0x04000106,0)
 emu:write16(0x04000100,0); emu:write16(0x04000104,0)
 emu:write16(0x04000106,0x84); emu:write16(0x04000102,0x80)
end
local function hashBytes(address,size)
 local hash=2166136261
 for offset=0,size-1 do hash=((hash ~ emu:read8(address+offset))*16777619)&0xffffffff end
 return hash
end
local function latest()
 return samples+((emu:read16(count)-1)%3)*44
end
local function waitPose()
 -- Let the requested pose reach both frame buffers, including publication.
 local start=emu:read16(count)
 local framesRun=0
 repeat
  emu:runFrame()
  framesRun=framesRun+1
  assert(framesRun<240,"renderer sample timeout")
 until ((emu:read16(count)-start)&0xffff)>=3
 return framesRun
end
local function setPose(x,y,z,pitch,fov)
 emu:write32(control,x&0xffffffff); emu:write32(control+4,y&0xffffffff)
 emu:write32(control+8,z&0xffffffff); emu:write16(control+12,pitch&0xffff)
 emu:write16(control+14,fov); emu:write16(control+16,1)
end
'''


def renderer_lua(table, screenshot):
    prelude = lua_prelude(table, screenshot)
    xs = [-3072, -2112, -2048, 0, 2048, 2112, 3072]
    zs = [1024, 4032, 4160, 8640, 8768, 12736, 12864, 14336]
    fovs = [0x1555, 0x2AAB, 0x4000]
    pitches = [-0x1555, 0, 0x1555]
    poses = []
    for z in zs:
        for x in xs:
            for fov in fovs:
                for pitch in pitches:
                    poses.append((x, 0, z, pitch, fov))
    pose_lua = ",\n".join(
        "{%d,%d,%d,%d,%d}" % pose for pose in poses)
    return prelude + f'''while emu:read16(diagnostics)==0 do emu:runFrame() end
timerStart()
local poses={{
{pose_lua}
}}
local videoFrames=0
for poseId,pose in ipairs(poses) do
 setPose(pose[1],pose[2],pose[3],pose[4],pose[5])
 videoFrames=videoFrames+waitPose()
 -- Penultimate sample is a fresh render of this pose, before stationary reuse.
 local s=samples+((emu:read16(count)-2)%3)*44
 local idx=emu:read8(displayIndex)
 local frameHash=hashBytes(frames+idx*6924,6923)
 local lightHash=hashBytes(lighting+idx*644,644)
 print(string.format("PROFILE|POSE|%u|%u|%u|%u|%d|%d|%d|%d|%u|%u|%u|%u|%u|%u|%u|%u|%u|%u",poseId,emu:read32(s),emu:read32(s+4),emu:read32(s+8),signed32(emu:read32(s+12)),signed32(emu:read32(s+16)),signed32(emu:read32(s+20)),signed16(emu:read16(s+24)),emu:read16(s+26),emu:read16(s+28),emu:read16(s+30),emu:read16(s+32),emu:read16(s+34),emu:read16(s+36),emu:read16(s+38),emu:read16(s+40),frameHash,lightHash))
end
local paths={{{{64,384}},{{80,64}},{{96,128}},{{80,64}},{{64,128}},{{1,32}},{{2,64}},{{1,32}}}}
emu:setKeys(8); for i=1,6 do emu:runFrame() end; emu:setKeys(0); emu:runFrame()
for pathId,path in ipairs(paths) do
 local before=emu:read16(count)
 local maxCycles,overBudget,rendered=0,0,0
 local worst
 emu:setKeys(path[1])
 for i=1,path[2] do
  emu:runFrame()
  local current=emu:read16(count)
  if current~=before then
   before=current
   rendered=rendered+1
   local address=latest()
   local cycles=emu:read32(address+4)
   local x,y,z=signed32(emu:read32(address+12)),signed32(emu:read32(address+16)),signed32(emu:read32(address+20))
   local pitch,fov= signed16(emu:read16(address+24)),emu:read16(address+26)
   if cycles>561792 then
    overBudget=overBudget+1
    print(string.format("PROFILE|SLOW|%u|%u|%u|%d|%d|%d|%d|%u|%u",pathId,cycles,emu:read32(address+8),x,y,z,pitch,fov,emu:read16(address+28)))
   end
   if cycles>maxCycles then
    maxCycles=cycles
    worst=string.format("%d|%d|%d|%d|%u",x,y,z,pitch,fov)
   end
  end
 end
 emu:setKeys(0)
 emu:runFrame()
 print(string.format("PROFILE|PATH|%u|%u|%u|%u|%u|%u|%s",pathId,path[1],path[2],rendered,maxCycles,overBudget,worst))
end
emu:screenshot(screenshot)
print(string.format("PROFILE|VIDEO|%u",videoFrames))
'''


def trace_lua(table):
    if "divisionTrace" not in table:
        raise SystemExit("divisionTrace symbol missing")
    prelude = lua_prelude(table, "/tmp/unused.png")
    trace = table["divisionTrace"]
    xs = [-3072, -2112, -2048, 0, 2048, 2112, 3072]
    zs = [1024, 4032, 4160, 8640, 8768, 12736, 12864, 14336]
    fovs = [0x1555, 0x2AAB, 0x4000]
    pitches = [-0x1555, 0, 0x1555]
    pose_lua = ",\n".join(
        "{%d,0,%d,%d,%d}" % (x, z, pitch, fov)
        for z in zs for x in xs
        for fov in fovs for pitch in pitches)
    return prelude + f'''local trace=0x{trace:08x}
while emu:read16(diagnostics)==0 do emu:runFrame() end
timerStart()
for i=0,23 do emu:write8(trace+i,0) end
local poses={{
{pose_lua}
}}
for _,pose in ipairs(poses) do
 setPose(pose[1],pose[2],pose[3],pose[4],pose[5]); waitPose()
end
local paths={{{{64,384}},{{80,64}},{{96,128}},{{80,64}},{{64,128}},{{1,32}},{{2,64}},{{1,32}}}}
emu:setKeys(8); for i=1,6 do emu:runFrame() end; emu:setKeys(0); emu:runFrame()
for _,path in ipairs(paths) do
 emu:setKeys(path[1])
 for i=1,path[2] do emu:runFrame() end
 emu:clearKey(path[1]); emu:runFrame()
end
print(string.format("PROFILE|TRACE|%u|%u|%u|%u|%u|%u",emu:read32(trace),emu:read32(trace+4),emu:read32(trace+8),emu:read32(trace+12),emu:read32(trace+16),emu:read32(trace+20)))
'''


def division_lua(table):
    names = ["runDivisionBenchmark()", "divisionBenchmarkResults",
             "divisionBenchmarkResultCount", "divisionBenchmarkCompleted"]
    missing = [name for name in names if name not in table]
    if missing:
        raise SystemExit("missing ELF symbols: " + ", ".join(missing))
    return f'''local results=0x{table["divisionBenchmarkResults"]:08x}
local count=0x{table["divisionBenchmarkResultCount"]:08x}
local completed=0x{table["divisionBenchmarkCompleted"]:08x}
for frame=1,120 do
 if emu:read16(completed)~=0 then break end
 emu:runFrame()
end
assert(emu:read16(completed)~=0,\"division benchmark timeout\")
for i=0,emu:read16(count)-1 do
 local r=results+i*20
 print(string.format("PROFILE|DIV|%u|%u|%u|%u|%u",emu:read32(r),emu:read32(r+4),emu:read32(r+8),emu:read32(r+12),emu:read32(r+16)))
end
'''


def self_test_lua(table):
    required = ["divisionSelfTestFailures", "divisionSelfTestCompleted", "trigSelfTestFailures"]
    missing = [name for name in required if name not in table]
    if missing:
        raise SystemExit("missing ELF symbols: " + ", ".join(missing))
    return f'''local failures=0x{table[required[0]]:08x}
local completed=0x{table[required[1]]:08x}
local trig=0x{table[required[2]]:08x}
for i=1,1200 do if emu:read16(completed)~=0 then break end emu:runFrame() end
print(string.format("PROFILE|SELF|%u|%u|%u",emu:read16(failures),emu:read16(completed),emu:read16(trig)))
'''


def run(args, script):
    config = json.loads(Path(".omp/skills/mgba-development/project.json").read_text())
    mgba = os.getenv("MGBA", config["tools"]["mgba"])
    with tempfile.NamedTemporaryFile("w", suffix=".lua", delete=False) as handle:
        handle.write(script)
        lua_path = Path(handle.name)
    try:
        proc = subprocess.run([mgba, "--script", str(lua_path), str(args.rom)],
                              text=True, capture_output=True, timeout=120)
    finally:
        lua_path.unlink(missing_ok=True)
    if proc.returncode:
        raise SystemExit(proc.stdout + proc.stderr)
    return [line.strip() for line in (proc.stdout + proc.stderr).splitlines()
            if line.startswith("PROFILE|")]


def profile_pacing(args, table):
    """Time production ROM publications without a benchmark build or timer writes."""
    routes = {
        "level": [(64, 480)],
        "pitch": [(1, 12), (64, 350)],
        "strafe": [(64, 60), (32, 40), (16, 80), (32, 40)],
        "narrow": [(4, 6), (0, 8), (4, 6), (0, 10), (64, 480)],
        "wide": [(4, 6), (0, 10), (64, 480)],
    }
    return {name: measure_route(args, table, [(0, 96), (12, 2), (0, 2)] + route, 100)
            for name, route in routes.items()}


def measure_route(args, table, route, skip):
    script = f'''local display = {table["frames::displayIndex"]}
local previous, frame = nil, 0
local function hold(mask, count)
    emu:setKeys(mask)
    for i = 1, count do
        emu:runFrame()
        frame = frame + 1
        local index = emu:read8(display)
        if frame > {skip} and index ~= previous then
            print("PROFILE|FLIP|" .. frame)
        end
        previous = index
    end
end
'''
    script += "".join(f"hold({mask}, {count})\n" for mask, count in route)
    flips = [int(line.split("|")[2]) for line in run(args, script)
             if line.startswith("PROFILE|FLIP|")]
    if len(flips) < 2:
        raise SystemExit(f"Insufficient frame publications on {route}")
    gaps = Counter(b - a for a, b in zip(flips, flips[1:]))
    return {
        "refreshIntervals": dict(gaps),
        "fps": round((len(flips) - 1) * (16777216 / 280896) / (flips[-1] - flips[0]), 2),
    }


def compare_reports(baseline_path: Path, final_path: Path):
    baseline = json.loads(baseline_path.read_text())
    final = json.loads(final_path.read_text())
    pose_key = lambda pose: (
        pose["xQ8"], pose["yQ8"], pose["zQ8"],
        pose["pitchRaw"], pose["fovRaw"])
    baseline_poses = {
        pose_key(pose): pose
        for pose in baseline.get("poses", [])
    }
    final_poses = {
        pose_key(pose): pose
        for pose in final.get("poses", [])
    }
    if (len(baseline_poses) !=
            len(baseline.get("poses", [])) or
        len(final_poses) !=
            len(final.get("poses", []))):
        raise SystemExit("duplicate pose keys in comparison report")
    missing = sorted(
        set(baseline_poses) ^ set(final_poses))
    output_mismatches = []
    compared_fields = (
        "frameHash", "lightingHash",
        "currentSector", "primaryHits",
        "secondaryHits", "emptyRows",
        "rejectedHits", "compositionConflicts",
        "stackTransitions")
    for key in sorted(
            set(baseline_poses) & set(final_poses)):
        before = baseline_poses[key]
        after = final_poses[key]
        changed = {
            field: [before[field], after[field]]
            for field in compared_fields
            if before[field] != after[field]
        }
        if changed:
            output_mismatches.append({
                "pose": key, "changed": changed})
    result = {
        "poseOutputsEqual":
            not missing and not output_mismatches,
        "missingPoses": missing,
        "outputMismatches": output_mismatches,
        "renderCycles": {
            "baseline": baseline["renderCycles"],
            "final": final["renderCycles"],
            "maxDelta":
                final["renderCycles"]["max"] -
                baseline["renderCycles"]["max"],
            "p95Delta":
                final["renderCycles"]["p95"] -
                baseline["renderCycles"]["p95"],
        },
        "screenshotEqual":
            baseline.get("screenshotSha256") ==
            final.get("screenshotSha256"),
    }
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--elf", type=Path, default=Path("main.elf"))
    parser.add_argument("--rom", type=Path, default=Path("main.gba"))
    parser.add_argument("--out", type=Path)
    parser.add_argument("--pacing", action="store_true",
                        help="measure display changes in the normal ROM on timed routes")
    parser.add_argument("--division-trace", action="store_true")
    parser.add_argument("--division-benchmark", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument(
        "--compare", nargs=2, type=Path,
        metavar=("BASELINE", "FINAL"))
    args = parser.parse_args()
    if args.compare is not None:
        result = compare_reports(*args.compare)
        print(json.dumps(result, sort_keys=True))
        if not result["poseOutputsEqual"]:
            raise SystemExit(1)
        return
    if args.out is None:
        parser.error("--out is required unless --compare is used")
    table = symbols(args.elf)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    screenshot = args.out.parent / "doorway.png"
    if args.pacing:
        result = profile_pacing(args, table)
    elif args.self_test:
        lines = run(args, self_test_lua(table))
        fields = lines[-1].split("|")
        result = {"failures": int(fields[2]) + int(fields[4]), "completed": int(fields[3]),
                  "trigFailures": int(fields[4]), "divisionFailures": int(fields[2])}
    elif args.division_benchmark:
        lines = run(args, division_lua(table))
        cases = []
        for line in lines:
            fields = line.split("|")
            cases.append({"caseId": int(fields[2]), "iterations": int(fields[3]),
                          "totalCycles": int(fields[4]), "emptyCycles": int(fields[5]),
                          "checksum": int(fields[6])})
        result = {"cases": cases}
    elif args.division_trace:
        lines = run(args, trace_lua(table))
        fields = lines[-1].split("|")
        names = ["fixedCalls", "normalizedCalls", "spanCalls", "correctionDown",
                 "correctionUp", "restoringFallbacks"]
        result = {name: int(value) for name, value in zip(names, fields[2:])}
    else:
        lines = run(args, renderer_lua(table, screenshot))
        poses, paths, slow, video = [], [], [], 0
        for line in lines:
            fields = line.split("|")
            if fields[1] == "POSE":
                names = ["poseId", "sequence", "renderCycles", "rasterCycles", "xQ8",
                         "yQ8", "zQ8", "pitchRaw", "fovRaw", "currentSector",
                         "primaryHits", "secondaryHits", "emptyRows", "rejectedHits",
                         "compositionConflicts", "stackTransitions", "frameHash", "lightingHash"]
                poses.append({name: int(value) for name, value in zip(names, fields[2:])})
            elif fields[1] == "PATH":
                paths.append({"pathId": int(fields[2]), "keyMask": int(fields[3]),
                              "videoFrames": int(fields[4]), "renderedFrames": int(fields[5]),
                              "maxRenderCycles": int(fields[6]), "overBudget": int(fields[7]),
                              "maxXQ8": int(fields[8]), "maxYQ8": int(fields[9]),
                              "maxZQ8": int(fields[10]), "maxPitchRaw": int(fields[11]),
                              "maxFovRaw": int(fields[12])})
            elif fields[1] == "SLOW":
                names = ["pathId", "renderCycles", "rasterCycles", "xQ8",
                         "yQ8", "zQ8", "pitchRaw", "fovRaw", "currentSector"]
                slow.append({name: int(value)
                             for name, value in zip(names, fields[2:])})
            elif fields[1] == "VIDEO":
                video = int(fields[2])
        render = [pose["renderCycles"] for pose in poses]
        raster = [pose["rasterCycles"] for pose in poses]
        result = {
            "videoFrames": video, "renderCount": len(poses),
            "effectiveFps": sum(p["renderedFrames"] for p in paths) * (16777216 / 280896) / sum(p["videoFrames"] for p in paths) if paths else 0,
            "renderCycles": {"p50": percentile(render, 1, 2), "p95": percentile(render, 95, 100),
                             "max": max(render, default=0),
                             "overBudget": sum(value > 561792 for value in render)},
            "rasterCycles": {"p50": percentile(raster, 1, 2), "p95": percentile(raster, 95, 100),
                             "max": max(raster, default=0)},
            "worstPose": max(poses, key=lambda pose: pose["renderCycles"], default=None),
            "poses": poses, "paths": paths, "slowPathSamples": slow,
            "screenshot": str(screenshot),
            "screenshotSha256": hashlib.sha256(screenshot.read_bytes()).hexdigest() if screenshot.exists() else None,
        }
    args.out.write_text(json.dumps(result, indent=2, sort_keys=True) + "\n")
    print(json.dumps(result, sort_keys=True))
    if args.self_test and (result["failures"] or not result["completed"]):
        raise SystemExit("GBA self-test failed or timed out")


if __name__ == "__main__":
    main()
