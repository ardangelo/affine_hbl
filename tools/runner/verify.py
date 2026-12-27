"""Exercise runner equipment and publication on release, timer and audio holdout ROMs."""
from base64 import b64encode
from collections import Counter, defaultdict
import json
from pathlib import Path
import subprocess
from types import SimpleNamespace

from PIL import Image

from tools import audio_budget, runner_art
from tools.compile_map import compile_map
from tools.profile_renderer import run, symbols

from tools import replay_target as target

OUTPUT = target.root / "armory"


suffix = target.suffix


def replay(rom, out, handheld, extra=None):
    elf = rom.with_suffix(".elf")
    table = symbols(elf)
    project = json.loads(Path(".omp/skills/mgba-development/project.json").read_text())
    status, weapon = subprocess.check_output([
        project["tools"]["gdb"], "-nx", "-batch", "-ex",
        'printf "%u %u\\n", &((Game*)gameStorage)->session.status, '
        '&((Game*)gameStorage)->session.status.weapon', str(elf)
    ], text=True).splitlines()[-1].split()
    # Reuse the project's exact published-object audit and frame probes.
    prelude, marker, _ = Path("tools/shop_replay.lua").read_text().partition("local function startCombat()")
    assert marker, "shop replay prelude missing"
    script = f"""
local display = {table["frames::displayIndex"]}
local sprites = {table["spriteDiagnostics"]}
local diag = {table["rendererDiagnostics"]}
local cost = {table.get("frameCost", "nil")}
local upload = {table.get("runnerUpload", "nil")}
local status, weapon = {status}, {weapon}
local out = {json.dumps(str(out))}
local handheld = {json.dumps(handheld)}
""" + prelude + (extra or Path(__file__).with_name("weapons.lua").read_text())
    lines = run(SimpleNamespace(rom=rom), script)
    assert lines and lines[-1] == "PROFILE|END", (rom, lines[-5:])
    rows = defaultdict(list)
    poses = {}
    for line in lines[:-1]:
        _, kind, name, *data = line.split("|")
        if kind == "POSE":
            poses[name] = int(data[0])
        else:
            assert name == "armory"
            rows[kind].append(tuple(map(int, data)))
    return rows, poses


def check_captures(out, poses):
    # Check the real pixels including suppression of the empty magazine slots.
    gold, dim = (255, 189, 90), (66, 82, 107)
    for name in poses:
        with Image.open(out / (name + ".png")) as image:
            assert image.size == (240, 160)
            rgb = image.convert("RGB")
        if name.endswith("-pause"):
            # The HUD's sprite cap used to truncate the last line, especially
            # with a long weapon name. Check every centered glyph on screen.
            kit = name.split("-")[0].upper()
            for y, text in [(76, "LEFT RIGHT"), (89, kit), (128, "SELECT GO")]:
                left = 120 - len(text)*7//2
                for i, char in enumerate(text):
                    if char != " ":
                        x = left + 7*i
                        assert any(rgb.getpixel((x+dx, y+dy)) == (255, 239, 222)
                                   for dx in range(1, 6) for dy in range(7)), (name, text, i)
        slots = [rgb.getpixel((x, 8)) for x in (213, 221, 229)]
        if name.startswith("unarmed"):
            assert all(color not in (gold, dim) for color in slots), (name, slots)
        else:
            count = 2 if "-fire" in name or "-reload-" in name else 3
            if name.endswith("-empty"):
                count = 0
            assert slots == [gold]*count + [dim]*(3-count), (name, slots)

    # The live target can move or fall during a reload. Validate the
    # actual hand and recoil banks against the indexed source art.
    art = Path('gfx/lava-castle')
    aimed = []
    patches = compile_map(Path('maps/doorway.json'))['sprite_patches']
    sprint = []
    aim_kit = None
    if target.longplay:
        from tools import reduction
        aim_kit = reduction.policy()["runner_aim_kit"]
    runner_art.compile_sheet(patches, art/'armory.png', art/'actors.png', [], aimed, [], [],
                             sprint, aim_kit=aim_kit)
    stride = 0 if aim_kit else len(aimed)//3
    for id_, kit in enumerate(("unarmed", "pistol", "rifle", "shotgun")):
        for pace in ("walk", "sprint"):
            ids = [poses[f"{kit}-{pace}-{i}"] for i in range(4)]
            # Turning in place uses the idle hold of another view.
            corner = poses[f"{kit}-{pace}-corner"] & 255
            assert corner % 4 == id_ and corner != id_, (kit, pace, corner)
            if pace == "sprint":
                # The timing probe records both local half IDs (16 bits).
                offset = 1+4*id_
                assert ids == sprint[offset:offset+4], (kit, pace, ids)
                assert (ids[0]&255) != (ids[2]&255)
                continue
            assert len({pose & 255 for pose in ids}) == 1 and ids[0] % 4 == id_, (kit, pace, ids)
            assert len({pose >> 8 for pose in ids}) == 4, (kit, pace, ids)
        if id_:
            actions = [poses[f"{kit}-{key}"] for key in ("aim", "fire", "reload-30", "reload-18", "reload-6")]
            assert len(set(actions)) == 5, (kit, actions)
            first = (id_-1)*stride+1
            steady = set(aimed[first:first+9])
            recoil = set(aimed[first+9:first+18])
            assert steady.isdisjoint(recoil)
            assert actions[1] in recoil, (kit, "missing recoil", actions[1])
            for key in ("aim", "ready", "empty"):
                assert poses[f"{kit}-{key}"] in steady, (kit, key, "expected steady aim")


def transitions(rom):
    # Check inspection handoff and the return vault along the Gallery counter.
    inspect, _ = replay(rom, Path.cwd(), True, """
hold(0,80)
route="armory"
hold(12,4)
hold(0,36)
hold(8,4)
hold(0,36)
assert(ticks()>0)
print("PROFILE|END")
""")
    frames = inspect["FLIP"]
    assert len(frames)==40 and all(b[0]-a[0]==2 for a,b in zip(frames,frames[1:]))
    detour, _ = replay(rom, Path.cwd(), True, """
hold(0,80)
hold(8,4)
route="armory"
untilTick(1,2)
untilTick(0,3)
untilTick(65,23)
untilTick(576,39)
untilTick(18,40)
untilTick(0,47)
untilTick(576,69)
untilTick(1,70)
untilTick(0,71)
untilTick(577,91)
untilTick(16,113)
untilTick(128,118)
assert(word(30)~=1, "backpedal vaulted")
untilTick(130,119)
untilTick(0,131)
untilTick(1,132)
untilTick(0,133)
untilTick(65,141)
assert(word(30)==1, "missing return vault")
untilTick(0,154)
untilTick(130,155)
untilTick(0,167)
untilTick(32,173)
untilTick(1,174)
untilTick(0,175)
untilTick(577,176)
assert(word(30)==1, "missing return vault")
untilTick(576,218)
untilTick(34,219)
untilTick(0,226)
untilTick(16,266)
untilTick(0,274)
untilTick(32,310)
print("PROFILE|END")
""")
    flips=detour["FLIP"]
    late=[(b[1],b[0]-a[0]) for a,b in zip(flips,flips[1:]) if b[0]-a[0]!=2]
    print(rom, "inspection return OK, return vault late tics and intervals", late)
    assert len(flips)>=286 and not late, late
    return dict(inspectionFlips=len(frames),detourIntervals=len(flips)-1,late=late)


holdout = Path(f"build/gba-holdout-{audio_budget.CYCLES}{suffix}/main.gba")


def measure(camera):
    out = (OUTPUT / camera).resolve()
    out.mkdir(parents=True, exist_ok=True)
    release, captures = replay(target.release, out, camera == "handicam")
    bench, poses = replay(Path(f"build/gba-bench{suffix}/main.gba"), out, camera == "handicam")
    assert captures.keys() == poses.keys()
    check_captures(out, poses)
    delayed = out / "holdout"
    delayed.mkdir(exist_ok=True)
    audio, delayed_captures = replay(holdout, delayed, camera == "handicam")
    assert delayed_captures.keys() == captures.keys()
    assert all((out / (n+".png")).read_bytes()==(delayed / (n+".png")).read_bytes()
               for n in captures), "holdout changed the visible frame"
    flips, costs, uploads = release["FLIP"], bench["COST"], bench["UPLOAD"]
    gaps = Counter(b[0]-a[0] for a, b in zip(flips, flips[1:]))
    assert set(gaps) == {2} and len(flips) == len(costs) == len(uploads), gaps
    held = audio["FLIP"]
    assert len(held)==len(flips) and all(b[0]-a[0]==2 for a,b in zip(held,held[1:]))
    peak = max(row[1] for row in costs)
    audio_budget.check_preparation(camera, peak)
    summary = dict(intervals=gaps, holdoutIntervals=len(held)-1, peakPreparationCycles=peak,
                   peakRowCycles=max(row[5] for row in flips), peakOAM=max(row[6] for row in flips),
                   peakUploadBytes=max(row[1] for row in uploads),
                   peakUploadCycles=max(row[2] for row in uploads), captures=len(poses))
    print(camera, summary)
    (out / "poses.json").write_text(json.dumps(poses, indent=2)+"\n")
    return summary


if __name__ == "__main__":
    report = {mode: measure(mode) for mode in ("handicam", "steady")}
    report["transitions"] = {str(rom): transitions(rom) for rom in (target.release,holdout)}
    (OUTPUT/"summary.json").write_text(json.dumps(report, indent=2)+"\n")
    images = {}
    for camera in ("handicam", "steady"):
        for name in json.loads((OUTPUT/camera/"poses.json").read_text()):
            raw = (OUTPUT/camera/(name+".png")).read_bytes()
            images[camera+"/"+name] = "data:image/png;base64,"+b64encode(raw).decode()
    template = Path(__file__).with_name("review.html").read_text()
    (OUTPUT.parent/"Armory.html").write_text(template.replace("__CAPTURES__", json.dumps(images)))
