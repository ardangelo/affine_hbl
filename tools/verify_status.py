"""Compare solo cartridge and multiboot simulation at every published tic."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import shutil
import subprocess
import sys
from types import SimpleNamespace

sys.path.insert(0, str(Path.cwd()))
from tools.capture_route import KEYS
from tools.profile_renderer import run, symbols


def shared_fields():
    # Address every scalar independently. The two profiles pack Cover,
    # Tactic and Reserve differently, even within the shared state.
    fields = {}

    def add(prefix, names, alias=None):
        for name in names.split():
            fields[(prefix if alias is None else alias) + name] = "session.status." + prefix + name

    add("", """phase health ammo obstructed reload recoil hurt hit lock shots ticks drops rejects
               conflicts block cooldown weapon press triggerHeld waiting halfTic turnHint bearing
               bHeld chord flipped resumeSight planted aimX aimY yaw pitch raise laser aimLeft
               aimBlend alerted beamRange ceaseFire recovery fallTicks plantTicks source.x source.z
               lateral forward district locationTicks routeHint lamps delivered arrived shade emerge
               eastMask""")
    add("", " ".join(f"rounds[{i}]" for i in range(5)))
    add("runner.", """zoom aiming motion travel stride cover canVault crouch launch landing ground
                      lift side held slot bound close""")
    add("camera.", "x y z vx vy vz", "follow.")
    add("handicam.", "gait.gain landing hitSide resume panGain approach carry coast")
    for lag in ("side", "forward", "effort"):
        add(f"handicam.{lag}.", "filtered offset velocity")
    add("kick.", "x y cameraX cameraY vx vy pan tilt active spread")
    add("cover.", """near attached crossing held blind vault down blindRecoil left consumed crawlView
                     nearbyPanel panel falling rising atEnd""")
    for point in ("aim", "poseAim"):
        add(point+".", "x y z")

    # Compare both physical contacts and the projected impact positions.
    impact = "blocked surface point.x point.y point.z x y inv"
    add("outgoing.", impact)
    add("", "surfaceLife surfaceLeg aimSurface")
    guard = "health untilShot x y"
    tactic = """aimX aimY aimZ duck vault rush bursts moving underCover reaction collapse discharge
                death stride running pressure immunity memory order lastX lastZ"""
    actor = "x y z facing active sector velocityX velocityY velocityZ"
    for i, label in enumerate(("front", "rear", "hall")):
        add(f"enemies[{i}].", guard)
        add(f"tactics[{i}].", tactic)
        add(f"incoming[{i}].", impact)
        add(f"marks[{i}].", "point.x point.y point.z x y life lethal")
        for part, names in (("guard", guard), ("tactic", tactic), ("actor", actor), ("impact", impact)):
            add(f"dormant[{i}].{part}.", names, f"reserve{i}.{part}.")
        for name in actor.split():
            fields[f"{label}.{name}"] = f"world.mobjs_[{i}].{name}"
    for name in actor.split():
        fields[f"player.{name}"] = f"world.mobjs_[3].{name}"
    for name in ("mode", "handheld", "hideHud"):
        fields[name] = "session." + name
    for name in ("x", "y", "z"):
        fields["camera."+name] = "world.camera." + name
    for name in "leg elapsed duration backward pendingFlip body spin gait orbit sideways pan pending".split():
        fields["heading."+name] = "world.heading." + name
    return fields


FIELDS = shared_fields()
TEAM = {name: "session.status."+name for name in ("teamEnabled", "independent")}
TEAM.update({name: "session.status.teammate."+name for name in
             ("actor.x", "actor.z", "fired", "kills", "flank", "waypoint", "covers", "retreats")})


def describe(rom, cartridge):
    elf = rom.with_suffix(".elf")
    table = symbols(elf)
    if table["_start"] != (0x08000000 if cartridge else 0x02000000) or ("coopInput" in table) != cartridge:
        raise ValueError(f"{elf} expected {'team cartridge' if cartridge else 'solo multiboot'}")
    fields = FIELDS | TEAM if cartridge else FIELDS
    # Keep GDB expressions and Lua register usage bounded independently
    # of the number of fields. A missing field must fail on either ELF.
    command = [shutil.which("arm-none-eabi-gdb") or shutil.which("gdb-multiarch") or "gdb",
               "-nx", "-batch", str(elf), "-ex", "set $game=(Game*)gameStorage"]
    paths = ["$game->" + path for path in fields.values()]
    for start in range(0, len(paths), 32):
        chunk = paths[start:start+32]
        query = 'printf "FIELDS|' + '%u %u '*len(chunk) + '\\n", ' + ', '.join(
            f'&{path},sizeof({path})' for path in chunk)
        command.extend(["-ex", query])
    raw = subprocess.check_output(command, text=True)
    pairs = [int(v) for line in raw.splitlines() if line.startswith("FIELDS|") for v in line[7:].split()]
    if len(pairs) != 2*len(fields):
        raise ValueError(f"{elf} incomplete GDB layout: {raw}")
    addresses = {}
    for name, address, size in zip(fields, pairs[::2], pairs[1::2], strict=True):
        if size not in (1, 2, 4) or address % size or not 0x02000000 <= address < 0x02040000:
            raise ValueError(f"{elf} invalid {name} address {address:#x}, size {size}")
        addresses[name] = (address, size)
    return SimpleNamespace(rom=rom, display=table["frames::displayIndex"],
                           addresses=addresses, cartridge=cartridge)


def publications(build, keys, route, sampler):
    """Sample either simulation fields or the published render page on each flip."""
    script = f"""
local display = {build.display}
{sampler}
local function hold(keys,n)
    emu:setKeys(keys)
    for i=1,n do emu:runFrame() end
end
hold(0,80)
local initial=emu:read8(display)
for i=1,6 do
    hold(0,1)
    if initial ~= emu:read8(display) then break end
end
assert(initial ~= emu:read8(display), "no initial publication")
hold(0,1)
local tic=0
local function play(keys, duration)
    for i=1,duration do
        local prev=emu:read8(display)
        hold(keys,2)
        assert(prev~=emu:read8(display), "missed publication at tic "..tic)
        tic=tic+1
        local state=sample()
        print("PROFILE|"..table.concat(state," "))
    end
end
"""
    for buttons, duration in keys:
        assert isinstance(duration, int) and duration > 0
        mask = sum(KEYS[key] for key in set(buttons.split("+")))
        script += f"play({mask},{duration})\n"
    try:
        rows = run(build, script)
    except SystemExit as exc:
        # mGBA prints its full DMA log and the preceding trace on a Lua error.
        tail = str(exc).splitlines()[-2:]
        raise ValueError(f"{route} {build.rom} replay failed: {' '.join(tail)}") from None
    expected = sum(n for _, n in keys)
    if len(rows) != expected:
        raise ValueError(f"{route} {build.rom} stopped at tic {len(rows)} of {expected}, check publication")
    return [list(map(int, line[8:].split())) for line in rows]


def trace(build, keys, route):
    reads = ",".join(f"{{{address},{size}}}" for address, size in build.addresses.values())
    sampler = f"""
local fields = {{{reads}}}
local function sample()
    local state={{}}
    for j,field in ipairs(fields) do
        local a,n=field[1],field[2]
        if n==1 then state[j]=emu:read8(a)
        elseif n==2 then state[j]=emu:read16(a)
        else state[j]=emu:read32(a) end
    end
    return state
end
"""
    states = []
    for tic, row in enumerate(publications(build, keys, route, sampler)):
        state = dict(zip(build.addresses, row, strict=True))
        # The illustrated shoulder has a different partial-zoom threshold.
        close, zoom = state["runner.close"], state["runner.zoom"]
        assert close in (0, 1) and (not close or zoom >= (5 if build.cartridge else 6)), (route, tic, close, zoom)
        if zoom in (5, 6):
            state["runner.close"] = 0
        states.append(state)
    return states


def roster(route, states):
    # eastMask swaps the identities occupying the three live slots. Follow
    # each post, including its collapse countdown while offscreen.
    for post in range(6):
        half, i = divmod(post, 3)
        hp, remaining = 2, 0
        for tic, row in enumerate(states):
            live = (row["eastMask"] >> i) & 1 == half
            current = row[f"enemies[{i}].health" if live else f"reserve{i}.guard.health"]
            collapse = row[f"tactics[{i}].collapse" if live else f"reserve{i}.tactic.collapse"]
            assert current <= hp, (route, tic, post, "resurrection", hp, current)
            if hp and not current:
                remaining = 18
            elif remaining and row["ticks"] != states[tic-1]["ticks"]:
                remaining -= 1
            assert collapse == remaining, (route, tic, post, "collapse", collapse, remaining)
            hp = current


def outcomes(route, states, ai=False):
    roster(route, states)
    last=states[-1]
    if route in ("enemies/suppress", "enemies/wound"):
        duration, hp = (14, 2) if route.endswith("suppress") else (22, 1)
        rows = states[226:227+duration]
        assert [r["tactics[0].pressure"] for r in rows] == list(range(duration, -1, -1))
        assert all(r["enemies[0].health"] == hp and r["enemies[0].untilShot"] == 27 for r in rows[:-1])
        assert rows[0]["tactics[0].memory"] == 60 and rows[0]["tactics[0].reaction"] == (6 if hp == 1 else 0)
        return
    if route in ("enemies/bodies", "enemies/pass", "enemies/pursuit"):
        tic, death = (239, 1) if route.endswith("pursuit") else (237, 0)
        assert states[tic]["tactics[0].collapse"] == 18 and last["tactics[0].death"] == death
        assert not last["enemies[0].health"] and not last["front.active"] and not last["tactics[0].collapse"]
        return
    if route == "enemies/impact":
        assert last["health"] == 1 and last["shots"] == 2 and last["enemies[0].health"] == 2
        assert any(r["hurt"] and r["recovery"] for r in states)
        surfaces = [r["surfaceLife"] for r in states if r["surfaceLife"]]
        assert surfaces == list(range(6, 0, -1))*2, (route, "impact lifetime", surfaces)
        return
    if route=="marquee/cover":
        assert {r["cover.panel"] for r in states if r["cover.attached"]}=={2,3}
        assert last["shots"]==2
        return
    def signed(value):
        return (value + 2**31) % 2**32 - 2**31
    if route in ("marquee/approach","marquee/stairwalk","marquee/side"):
        path=[]
        for row in states:
            height=signed(row["player.y"])
            if not path or height!=path[-1]:
                path.append(height)
        if route=="marquee/approach":
            assert path==list(range(1792,-769,-128))+list(range(-640,-127,128))
            return
        down=list(range(1792,-129,-128))
        assert path==down+down[-2::-1]
        if route=="marquee/side":
            # Level zero is the CRT landing. The camera looks sideways
            # over tread 8 while Lynch is standing two treads lower.
            step=(signed(states[130]["player.y"])+128)//128
            camera=(-12480-signed(states[130]["camera.z"])+96)//192
            assert (step,camera)==(6,8)
            assert signed(states[130]["camera.x"])<signed(states[130]["player.x"])-1024
            return
        assert signed(last["player.z"])==-65*256
        camera=[signed(r["camera.y"]) for r in states]
        # The body steps 128 units. The dolly follows a continuous slope.
        assert max(abs(a-b) for a,b in zip(camera[:180],camera[1:181]))<64
        assert max(abs(a-b) for a,b in zip(camera[220:],camera[221:]))<64
        return
    assert any(r["district"]==7 for r in states)
    if route=="marquee/exitturn":
        # Both half turns pivot about one point just short of the
        # first nose. The boom must cross the stair and come back.
        pivot=states[-48:]
        assert {(signed(r["player.x"]),signed(r["player.z"]),signed(r["player.y"]))
                for r in pivot}=={(-27793,31391,-128)}
        assert [signed(r["camera.x"]) < -28160 for r in pivot[::16]]==[False,True,False]
    if route=="marquee/alcove":
        # P09 cutaway beside the stair. Neither camera direction
        # should put the actor back onto the adjacent flight.
        pivot=states[-38:]
        assert {(signed(r["player.x"]),signed(r["player.z"]),signed(r["player.y"]))
                for r in pivot}=={(7151,12351,-128)}
        assert signed(pivot[0]["camera.z"])>13440 and signed(last["camera.z"])<12351
    extended=route.split("/")[-1] in ("alcove","exitturn","hall","hallback","cross","ai","early","late","shopback")
    complete=route.split("/")[-1] in ("early","late","ai")
    assert bool(last["arrived"]) == (complete or route.endswith("shopback"))
    if route.endswith("shopback"):
        assert max(signed(r["player.z"]) for r in states)>=117*256+128
        assert last["district"]==6 and last["shots"]==12 and last["eastMask"]==0
        assert all(last[f"reserve{i}.guard.health"]==last[f"enemies[{i}].health"]==0 for i in range(3))
    if extended:
        heights = [-768+128*i for i in range(6)]
        path = []
        for row in states:
            y = signed(row["player.y"])
            if not path or y != path[-1]:
                path.append(y)
        expected=list(range(1792,-768,-128))+heights
        if complete or route.endswith("shopback"):
            expected+=list(range(0,1153,128))
            assert any(signed(r["player.x"])<=-122*256-128 and r["district"]==12 for r in states)
        if route.endswith("shopback"): expected+=list(range(1024,-129,-128))
        if route.endswith("back"): expected+=heights[-2::-1]
        assert path==expected,(route,path,expected)
        if route=="marquee/alcove":
            assert last["district"]==8 and signed(last["player.x"])>20*256
        else:
            assert (signed(last["player.z"])>=52*256+128) != route.endswith("back")
        assert any(r["district"]==8 for r in states)
    if complete:
        assert signed(last["player.z"])>=117*256+128 and signed(last["player.x"])<=-122*256-128
        assert last["eastMask"]==7
        assert any(26*256<signed(r["player.x"])<31*256 and
                   (78 if route.endswith("late") else 60)*256<signed(r["player.z"])<
                   (85 if route.endswith("late") else 66)*256 for r in states)
    def original(r,i):
        return r[f"reserve{i}.guard.health" if r["eastMask"]&(1<<i) else f"enemies[{i}].health"]
    if route in ("marquee/hall","marquee/hallback","marquee/late"):
        assert last["shots"]==6 and all(original(last,i)==0 for i in range(3))
    if route=="marquee/cross":
        assert last["hall.x"]==15*256 and original(last,2)==2
    if route=="marquee/glass":
        assert {r["cover.panel"] for r in states if r["cover.attached"]}=={28}
        assert not last["cover.attached"]
    if route in ("marquee/clear","marquee/retreat"):
        assert last["shots"]==4
        assert last["enemies[0].health"]==last["enemies[1].health"]==0
    if route=="marquee/retreat":
        assert last["district"]==2 and signed(last["player.z"])<=-64*256
        assert signed(last["player.y"])==1792
        assert any(r["district"]==6 and signed(r["player.z"])<-28*256 for r in states[400:])
    if route=="marquee/flank":
        assert any(8*256<signed(r["player.x"])<16*256 and -12*256<signed(r["player.z"])<5*256 for r in states)
    if ai:
        assert last["teamEnabled"] and not last["independent"]
        assert any(r["flank"]==1 and 9*256<signed(r["actor.x"])<13*256 and
                   75*256<signed(r["actor.z"])<84*256 for r in states)
        assert signed(last["actor.x"])<=-122*256-128
        assert last["actor.z"]>110*256 and last["fired"] and last["kills"]>=2
        assert last["kills"]==3 and all(not last[f"enemies[{i}].health"] for i in range(3))
        print("Kane", {k:last[k] for k in ("fired","kills","flank","waypoint","covers","retreats")})


def differences(a, b):
    changed = {key for key in FIELDS if a[key] != b[key]}
    if not changed:
        return []
    # Status::project suppresses a HUD marker when that profile's sprite
    # failed OBJ admission. Keep both coordinates when both markers exist.
    # The world position, facing, aim and impact contacts always compare.
    hidden = (-256 & 0xffffffff,) * 2
    for i in range(3):
        for guard in (f"enemies[{i}]", f"reserve{i}.guard"):
            x, y = guard+".x", guard+".y"
            if (a[x], a[y]) == hidden or (b[x], b[y]) == hidden:
                changed.difference_update((x, y))
    return [f"{key}={a[key]}/{b[key]}" for key in sorted(changed)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, help="Write completed route counts for the release check")
    parser.add_argument("control", type=Path)
    parser.add_argument("trial", type=Path)
    parser.add_argument("routes", nargs="+")
    args = parser.parse_args()
    first, second = describe(args.control, True), describe(args.trial, False)
    for name in FIELDS:
        if first.addresses[name][1] != second.addresses[name][1]:
            raise ValueError(f"{name} size mismatch between cartridge and multiboot")

    def check(route):
        keys = json.loads((Path("trials")/(route+".json")).read_text())
        left = trace(first, keys, route)
        right = trace(second, keys, route)
        inputs = (buttons for buttons, count in keys for _ in range(count))
        for tic, (a, b, buttons) in enumerate(zip(left, right, inputs, strict=True)):
            if a["teamEnabled"] or a["independent"]:
                raise ValueError(f"{route} tic {tic} cartridge entered team play, use Start+Right for solo")
            changes = differences(a, b)
            if changes:
                raise ValueError(f"{route} tic {tic} input {buttons} eastMask={a['eastMask']} "
                                 f"cartridge/multiboot {', '.join(changes)}")
        outcomes(route, left)
        print(f"{route} {len(left)} matched, {len(FIELDS)} shared fields per tic", flush=True)
        return len(left)

    # This separate cartridge-only regression may start with Kane.
    keys = json.loads(Path("trials/marquee/ai.json").read_text())
    outcomes("marquee/ai", trace(first, keys, "marquee/ai"), True)
    print("AI partner used the second crosscut, fired and followed to the exit")
    with ThreadPoolExecutor(max_workers=3) as pool:
        counts = dict(zip(args.routes, pool.map(check, args.routes), strict=True))
    if len(counts) != len(args.routes):
        raise ValueError("Duplicate parity route")
    if args.report:
        report = dict(shared_fields=len(FIELDS), tics=counts, differences=0)
        args.report.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
    print(f"Matched {sum(counts.values())} tics")


if __name__ == "__main__":
    main()
