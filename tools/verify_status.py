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


def describe(rom):
    elf = rom.with_suffix(".elf")
    raw = subprocess.check_output([
        "arm-none-eabi-gdb", "-nx", "-batch", "-ex",
        'printf "%u %u\\n", &((Game*)gameStorage)->session.status, '
        'sizeof(((Game*)gameStorage)->session.status)', str(elf)
    ], text=True)
    address, size = map(int, raw.splitlines()[-1].split())
    # Check both ARM layouts. Independent targeting adds a byte and one
    # padding byte to each live tactic, then a halfword before source.
    # Inside Reserve the target byte fits in the existing padding.
    layout = subprocess.check_output([
        "arm-none-eabi-gdb", "-nx", "-batch", "-ex",
        'set $s=&((Game*)gameStorage)->session.status', '-ex',
        'printf "%u %u %u %u %u %u %u %u %u %u\\n", (char*)&$s->reserve[0]-(char*)$s, '
        'sizeof($s->reserve[0]), (char*)&$s->reserve[0].tactic.underCover-(char*)&$s->reserve[0], '
        '(char*)&$s->reserve[0].impact-(char*)&$s->reserve[0], '
        '(char*)&$s->relief[0][0]-(char*)$s, (char*)&$s->tactics-(char*)$s, '
        'sizeof($s->tactics[0]), (char*)&$s->ceaseFire-(char*)$s, '
        '(char*)&$s->source-(char*)$s, (char*)&$s->emerge-(char*)$s', str(rom.with_suffix(".elf"))
    ], text=True)
    offsets = tuple(map(int, layout.splitlines()[-1].split()))
    if offsets[-1] == 1295:
        # Shared status through emerge. Cartridge-only team
        # bookkeeping, if present, follows this common prefix.
        assert offsets == (552,92,61,64,736,500,12,536,540,1295), offsets
    elif offsets[-1] == 1287:
        assert offsets == (544,92,61,64,728,496,10,526,532,1287), offsets
    elif size == 1192:
        assert offsets == (448,92,61,64,632,402,10,432,436,1191), offsets
    else:
        assert offsets == (456,92,61,64,640,402,12,438,444,1199), offsets
    return rom, symbols(elf)["frames::displayIndex"], address, offsets[-1]+1


def trace(build, keys):
    rom, display, address, size = build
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
            if off>={size-744} and off<{size-8} and (off-{size-744})%92==60 then value=value & 0xffff end
            state[#state+1]=string.format("%08x",value)
        end
        print("PROFILE|"..table.concat(state))
    end
end
"""
    for buttons, duration in keys:
        mask = sum(KEYS[key] for key in set(buttons.split("+")))
        script += f"play({mask},{duration})\n"
    rows = run(SimpleNamespace(rom=rom), script)
    assert len(rows) == sum(n for _, n in keys)
    if size in (1200,1288,1296):
        # mGBA prints each word MSB first. Reassemble the shared fields in
        # memory order and skip only the extra bytes validated above.
        def normalize(line):
            raw = bytes.fromhex(line[8:])
            data = b''.join(raw[i:i+4][::-1] for i in range(0,len(raw),4))
            # runner.close selects a profile-specific shoulder crop.
            # Check its valid transition window before comparing all
            # shared gameplay fields, including actual camera zoom.
            if size in (1288,1296):
                close = data[167]
                zoom = int.from_bytes(data[112:116], 'little')
                assert close in (0,1) and (not close or zoom >= (5 if size==1296 else 6))
                if zoom in (5,6):
                    data = data[:167]+bytes(1)+data[168:]
            # Keep all fields common to both profiles. Skip the cartridge
            # facing/slide fields, live aimKane bytes and alignment padding.
            if size == 1296:
                data = (data[:314]+data[320:510]+data[512:522]+data[524:534]+
                        data[536:])
            elif size == 1288:
                data = data[:314]+data[316:530]+data[532:]
            else:
                data = data[:412]+data[414:424]+data[426:436]+data[438:442]+data[444:]
            return 'PROFILE|'+b''.join(data[i:i+4][::-1] for i in range(0,len(data),4)).hex()
        return [normalize(row) for row in rows]
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("control", type=Path)
    parser.add_argument("trial", type=Path)
    parser.add_argument("routes", nargs="+")
    parser.add_argument("--baseline", type=Path, help="Reviewed profile-specific HUD visibility")
    args = parser.parse_args()
    visibility = json.loads(args.baseline.read_text())["guardHudVisibility"] if args.baseline else {}
    first, second = describe(args.control), describe(args.trial)
    assert (first[-1]>=1288)==(second[-1]>=1288)
    shared = 1284 if first[-1]>=1288 else 1192
    print(f"{shared} shared status bytes per tic, reporting HUD occlusion separately", flush=True)

    def check(route):
        keys = json.loads((Path("trials")/(route+".json")).read_text())
        left, right = trace(first, keys), trace(second, keys)
        hidden = "ffffff00"*2  # Status::project suppresses both coordinates.
        occluded = []
        for i, (a,b) in enumerate(zip(left,right,strict=True)):
            # Wall sampling can hide a guard on one target at a doorway edge.
            # Compare coordinates whenever both are drawn, and always compare
            # health, cooldowns, physical contacts, selection and aim.
            if a != b:
                for guard in range(3):
                    j = 8 + 2*(60 + 16*guard)
                    xy, other = a[j:j+16], b[j:j+16]
                    if xy != other and hidden in (xy, other):
                        occluded.append([i, guard, "cartridge" if xy == hidden else "multiboot"])
                        a = a[:j]+other+a[j+16:]
            if a != b:
                words = [j//2 for j in range(0,shared*2,8) if a[8+j:16+j] != b[8+j:16+j]]
                raise ValueError(f"{route} frame {i} differs at word offsets in bytes {words}")
        if occluded != visibility.get(route, []):
            raise ValueError(f"{route} unexpected guard HUD occlusion {occluded}")
        note = f", guard HUD hidden at (tic, slot, profile) {occluded}" if occluded else ""
        print(f"{route} {len(left)} matched{note}", flush=True)
        return len(left)

    with ThreadPoolExecutor(max_workers=3) as pool:
        print(f"Matched {sum(pool.map(check, args.routes))} tics")


if __name__ == "__main__":
    main()
