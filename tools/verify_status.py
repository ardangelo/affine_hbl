"""Replay the same keys on two release builds and compare shop::Status at every tic."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess
import sys
from types import SimpleNamespace

sys.path.insert(0, str(Path.cwd()))
from tools.capture_route import KEYS
from tools.profile_renderer import run, symbols


FIELDS = {
    **{f"{who}.{axis}":f"world.mobjs_[{index}].{axis}"
       for who,index in (("front",0),("rear",1),("hall",2),("player",3)) for axis in "xyz"},
    **{f"camera.{axis}":f"world.camera.{axis}" for axis in "xyz"},
    **{f"reserve{i}.{field}":f"session.status.dormant[{i}].{field}"
       for i in range(3) for field in ("actor.x","actor.y","actor.z","actor.active","guard.health",
                                       "guard.untilShot","tactic.bursts","tactic.rush","tactic.duck",
                                       "tactic.aimX","tactic.aimZ","tactic.moving")},
    **{field:"session.status."+field for field in
       ("eastMask","arrived","district","cover.panel","cover.attached","enemies[0].health","enemies[1].health","enemies[2].health","shots","health")},
}


def describe(rom, ai=False):
    elf = rom.with_suffix(".elf")
    raw = subprocess.check_output([
        "arm-none-eabi-gdb", "-nx", "-batch", "-ex",
        'printf "%u %u\\n", &((Game*)gameStorage)->session.status, '
        'sizeof(((Game*)gameStorage)->session.status)', str(elf)
    ], text=True)
    address, size = map(int, raw.splitlines()[-1].split())
    # Locate the shared prefix and verify both ARM layouts. Only
    # cartridge has the illustration state and a co-op target byte.
    fields = ["cover.atEnd","incoming","tactics","tactics[1]","ceaseFire","source","emerge"]
    command = 'printf "' + ' %u'*len(fields) + '\n", ' + ', '.join(
        '(char*)&$s->'+field+'-(char*)$s' for field in fields)
    layout = subprocess.check_output([
        "arm-none-eabi-gdb", "-nx", "-batch", "-ex",
        'set $s=&((Game*)gameStorage)->session.status', '-ex',command,str(elf)
    ], text=True)
    offsets = tuple(map(int, layout.splitlines()[-1].split()))
    assert offsets in ((317,320,500,512,536,540,559),(314,316,496,506,526,532,551)), offsets
    fields=dict(FIELDS)
    if ai:
        for key in ("actor.x","actor.z","fired","kills","flank","waypoint","covers","retreats"):
            fields[key]="session.status.teammate."+key
    args = ["((Game*)gameStorage)->"+f for f in fields.values()]
    query = 'printf "' + '%u %u '*len(args) + '\n", '+', '.join(f'&{p},sizeof({p})' for p in args)
    addresses = subprocess.check_output(["arm-none-eabi-gdb","-nx","-batch","-ex",query,str(elf)],text=True)
    pairs = list(map(int,addresses.splitlines()[-1].split()))
    assert len(pairs)==2*len(args)
    extra = ','.join(f'emu:read{8*n}({a})' for a,n in zip(pairs[::2],pairs[1::2]))
    return rom, symbols(elf)["frames::displayIndex"], address, extra, offsets[-1]+1


def trace(build, keys):
    rom, display, address, extra, size = build
    script = f"""
local display = {display}
local function hold(keys,n)
    emu:setKeys(keys)
    for i=1,n do emu:runFrame() end
end
hold(0,80)
local initial=emu:read8(display)
repeat hold(0,1) until initial ~= emu:read8(display)
hold(0,1)
local function play(keys, duration)
    for i=1,duration do
        local prev=emu:read8(display)
        hold(keys,2)
        assert(prev~=emu:read8(display), "missed publication")
        local state={{}}
        for off=0,{size-4},4 do
            local value=emu:read32({address}+off)
            state[#state+1]=string.format("%08x",value)
        end
        print("PROFILE|"..table.concat(state).."|"..table.concat({{{extra}}}," "))
    end
end
"""
    for buttons, duration in keys:
        mask = sum(KEYS[key] for key in set(buttons.split("+")))
        script += f"play({mask},{duration})\n"
    rows = run(SimpleNamespace(rom=rom), script)
    assert len(rows) == sum(n for _, n in keys)
    def normalize(line):
        hexdata,values=line[8:].split('|')
        raw = bytes.fromhex(hexdata)
        data = b''.join(raw[i:i+4][::-1] for i in range(0,len(raw),4))
        assert len(data)==size
        # Only the illustration crop thresholds differ at partial zoom.
        zoom = int.from_bytes(data[112:116], 'little')
        assert data[167] in (0,1) and (not data[167] or zoom >= (5 if size==560 else 6))
        if zoom in (5,6):
            data = data[:167]+bytes(1)+data[168:]
        if size==560:
            data = (data[:314]+data[317:318]+data[320:510]+data[512:522]+
                    data[524:534]+data[536:])
        else:
            data = data[:315]+data[316:530]+data[532:]
        return data,tuple(map(int,values.split()))
    return [normalize(row) for row in rows]


def outcomes(route, rows, ai=False):
    keys=list(FIELDS)+(["actor.x","actor.z","fired","kills","flank","waypoint","covers","retreats"] if ai else [])
    states=[dict(zip(keys,row[1],strict=True)) for row in rows]
    last=states[-1]
    if route=="marquee/cover":
        assert {r["cover.panel"] for r in states if r["cover.attached"]}=={2,3}
        assert last["shots"]==2
        return
    def signed(value):
        return (value+32768)%65536-32768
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
    for i in range(3):
        for half in range(2):
            hp=2
            for r in states:
                field=f"enemies[{i}].health" if (r["eastMask"]>>i)&1==half else f"reserve{i}.guard.health"
                assert r[field]<=hp,(route,i,half,"resurrection")
                hp=r[field]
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
        assert any(r["flank"]==1 and 9*256<signed(r["actor.x"])<13*256 and
                   75*256<signed(r["actor.z"])<84*256 for r in states)
        assert signed(last["actor.x"])<=-122*256-128
        assert last["actor.z"]>110*256 and last["fired"] and last["kills"]>=2
        assert last["kills"]==3 and all(not last[f"enemies[{i}].health"] for i in range(3))
        print("Kane", {k:last[k] for k in ("fired","kills","flank","waypoint","covers","retreats")})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("control", type=Path)
    parser.add_argument("trial", type=Path)
    parser.add_argument("routes", nargs="+")
    args = parser.parse_args()
    first, second = describe(args.control), describe(args.trial)
    assert (first[-1],second[-1])==(560,552)
    def check(route):
        keys = json.loads((Path("trials")/(route+".json")).read_text())
        left, right = trace(first, keys), trace(second, keys)
        outcomes(route,left)
        for i, (a,b) in enumerate(zip(left,right,strict=True)):
            if a!=b:
                changes = [(j,x,y) for j,(x,y) in enumerate(zip((*a[0],*a[1]),(*b[0],*b[1]),strict=True)) if x!=y]
                raise ValueError(f"{route} frame {i} differs (offset, cart, multiboot) {changes}")
        print(f"{route} {len(left)} matched, {len(left[0][0])} status bytes and {len(FIELDS)} fields per tic", flush=True)
        return len(left)

    keys=json.loads(Path("trials/marquee/ai.json").read_text())
    outcomes("marquee/ai",trace(describe(args.control,True),keys),True)
    print("AI partner used the second crosscut, fired and followed to the exit")
    with ThreadPoolExecutor(max_workers=3) as pool:
        print(f"Matched {sum(pool.map(check, args.routes))} tics")


if __name__ == "__main__":
    main()
