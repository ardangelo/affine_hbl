"""Record published game frames and hardware timing with the project's mGBA."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess
import sys
from types import SimpleNamespace

sys.path.insert(0, str(Path.cwd()))
from tools.profile_renderer import run, symbols

KEYS = {key:1<<i for i,key in enumerate("A B Select Start Right Left Up Down R L".split())}
KEYS['-'] = 0


def record(rom, route, out, pictures, contact_window=None):
    table = symbols(rom.with_suffix('.elf'))
    status = subprocess.check_output([
        'arm-none-eabi-gdb','-nx','-batch','-ex',
        'printf "%u\\n", &((Game*)gameStorage)->session.status', str(rom.with_suffix('.elf'))
    ], text=True).splitlines()[-1]
    prelude, marker, _ = Path("tools/shop_replay.lua").read_text().partition("local function startCombat()")
    assert marker
    observer = ""
    if contact_window and "frameCost" not in table:
        observer = Path("tools/contact_oam.lua").read_text()
        first, last = contact_window
        observer += f"local function observe(i) if i>={first} and i<={last} then contactMasks(i) end end\n"
    script = f"""
local display = {table["frames::displayIndex"]}
local sprites = {table["spriteDiagnostics"]}
local diag = {table["rendererDiagnostics"]}
local cost = {table.get("frameCost", "nil")}
local status = {int(status)}
local out = {json.dumps(str(out.resolve()))}
local pictures = {json.dumps(pictures)}
""" + prelude + observer + """
hold(0,80)
local previous = last
repeat step(0) until last ~= previous
step(0)
local number = 0
route = "trial"
local function play(keys,n)
    for i=1,n do
        hold(keys,2)
        if observe then observe(number) end
        if pictures then shot(string.format("%04d",number)) end
        number=number+1
    end
end
"""
    for buttons, duration in route:
        assert isinstance(duration,int) and duration > 0
        mask = sum(KEYS[key] for key in set(buttons.split('+')))
        script += f'play({mask},{duration})\n'
    script += 'print("PROFILE|END|"..number)\n'
    lines = run(SimpleNamespace(rom=rom), script)
    assert lines and lines[-1] == f"PROFILE|END|{sum(n for _,n in route)}", lines[-3:]
    masks, ink = {}, {}
    groups = []
    for row in lines[:-1]:
        if row.startswith("PROFILE|INK|"):
            number, y, left, right = map(int, row.split('|')[2:])
            ink.setdefault(number, []).append((y, left, right))
        elif row.startswith("PROFILE|MASK|"):
            number, *bounds = map(int, row.split('|')[2:])
            masks.setdefault(number, []).append(bounds)
        else:
            groups.append(list(map(int, row.split('|')[3:])))
    assert len(groups)>1
    if 'frameCost' in table:
        return dict(peakCycles=max(row[1] for row in groups), samples=len(groups),
                    peakAt=max(range(len(groups)),key=lambda i:groups[i][1]))
    return dict(**({"contacts": masks, "contactRows": ink} if contact_window else {}),
                intervals=dict(Counter(b[0]-a[0] for a,b in zip(groups,groups[1:]))),
                maxRow=max(row[5] for row in groups), maxObjects=max(row[6] for row in groups),
                flips=len(groups),
                late=[(i,b[1],b[0]-a[0]) for i,(a,b) in enumerate(zip(groups,groups[1:]))
                      if b[0]-a[0]!=2])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('route', type=Path)
    parser.add_argument('rom', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--measure', action='store_true')
    args = parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    report = record(args.rom, json.loads(args.route.read_text()), args.output, not args.measure)
    print(json.dumps(report))
    (args.output/(args.rom.parent.name+'.json')).write_text(json.dumps(report,indent=2)+'\n')


if __name__ == '__main__':
    main()
