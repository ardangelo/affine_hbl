#!/usr/bin/env python3
import argparse
import json
import re
import subprocess
from pathlib import Path

if __package__:
    from .diagnostics import RENDERER, SPRITES
else:
    from diagnostics import RENDERER, SPRITES


def read_fields(address, fields):
    return [{"op": "read", "id": label, "address": address + 2 * index, "width": 16}
            for index, (_, label) in enumerate(fields) if label]


def symbols(elf: Path):
    output = subprocess.check_output(["arm-none-eabi-nm", "-C", str(elf)], text=True)
    result = {}
    for line in output.splitlines():
        match = re.match(r"^([0-9a-fA-F]+)\s+\S\s+(.+)$", line)
        if match:
            result[match.group(2)] = int(match.group(1), 16)
    return result


def write(path: Path, value):
    path.write_text(json.dumps(value, indent=2) + "\n")


def first_publication(rom, table):
    # Decompression time depends on the asset layout. Anchor input to the
    # first displayed view so that animations start on the reference tic.
    if __package__:
        from .profile_renderer import run
    else:
        from profile_renderer import run
    script = f"""
for i=1,120 do
    emu:runFrame()
    if emu:read8({table["frames::displayIndex"]})==0 and emu:read16({table["rendererDiagnostics"]})>0 then
        print("PROFILE|FIRST|"..i)
        break
    end
end
"""
    for line in run(argparse.Namespace(rom=rom), script):
        if line.startswith("PROFILE|FIRST|"):
            return int(line.split("|")[2])
    raise SystemExit("no frame published during startup")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--elf", type=Path, default=Path("main.elf"))
    parser.add_argument("--first-publication", type=int, help="measured startup refresh if running offline")
    parser.add_argument("--out", type=Path, default=Path(".omp/scenarios"))
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    table = symbols(args.elf)
    diagnostics = table.get("rendererDiagnostics")
    if diagnostics is None:
        raise SystemExit("rendererDiagnostics symbol missing")
    sprite_diagnostics = table.get("spriteDiagnostics")
    if sprite_diagnostics is None:
        raise SystemExit("spriteDiagnostics symbol missing")
    common = {"schema_version": 1, "seed": 0}

    def hold(mask, count):
        return {"op": "adapter_action", "name": "hold_mask",
                "args": {"mask": mask, "count": count}}

    def idle(count):
        return {"op": "run_frames", "count": count}

    # Only update scenarios belonging to this ELF. Self-test and production
    # images have different layouts and startup times.
    if "trigSelfTestFailures" in table:
        write_self_tests(args.out, table, common)
        return

    first = args.first_publication or first_publication(args.elf.with_suffix(".gba"), table)
    print(f"first publication at refresh {first}")
    def shot(name):
        return {"op": "screenshot", "file": f"screenshots/{name}.png"}

    def scenario(name, actions, sector, transitions):
        checks = {"sector": sector, "transitions": transitions, "empty": 0, "rejected": 0,
                  "conflicts": 0, "dropped_objects": 0, "primary": 160,
                  "active_mobjs": 1 if sector else 4, "admitted": 1 if sector else 2,
                  "masked_objects": 0 if sector else 1, "secondary": 0}
        write(args.out / f"{name}.json", {
            **common, "name": name, "frame_budget": 880,
            "actions": [*actions, *read_fields(diagnostics, RENDERER),
                        *read_fields(sprite_diagnostics, SPRITES)],
            "expect": [
                *({"observation": field, "equals": value} for field, value in checks.items()),
                {"observation": "peak_cycles", "min": 1, "max": 1210},
                {"observation": "entries", "min": 1, "max": 64},
                *({"artifact": a["file"], "sha256": hashes[Path(a["file"]).stem]}
                  for a in actions if a["op"] == "screenshot"),
            ],
        })

    hashes = {
        "shop": "c2de2fd13ca81a34bcabbe1dc02fd30951f796d84b82d91afe38300c87f9f2ce",
        "aim": "b900ad5b759be23aac1d0ce020b0d9229d551fdd10f88742bd226773ec7d4193",
        "turn": "63066dcf634913a4e433a77080cc5833a2c24185baba30c40f745e60afc73700",
        "gate": "92d19789071a7fcaa48e07e9fe0b317c4c47e62154e6411e74b75a5b6e849144",
        "clear": "a5d3d6fde3caa17f25f6facf08fad0cdf8dfa4056943ddd9b8d290f0116cad28"
    }
    # Press Start for one tic. Each movement and combat tic takes two refreshes.
    approach = [idle(first + 24), shot("shop"), hold(8, 2), hold(32, 24), hold(1, 2), idle(86), hold(256, 16)]
    scenario("doorway", [*approach, shot("aim")], 0, 0)
    scenario("portals", [
        *approach, hold(257, 22), hold(1, 8), hold(258, 2), hold(256, 18), hold(16, 50), idle(6),
        hold(65, 20), idle(20), hold(64, 8), hold(576, 28), hold(18, 2), idle(6), shot("turn"),
        idle(8), hold(576, 12), idle(14), shot("gate"), hold(576, 24), hold(16, 26), hold(1, 2), idle(72), hold(256, 16),
        hold(257, 22), hold(32, 48), hold(2, 2), idle(90), hold(256, 16), hold(257, 42),
        idle(8), shot("clear"),
        # Move the follow camera through the arch after clearing the guards.
        hold(65, 40), hold(576, 10),
    ], 1, 1)


def write_self_tests(out: Path, table, common):
    # Trig runs first. Waiting for division completion covers both tests.
    for name in ("trig", "division"):
        write(out / f"{name}.json", {
            **common,
            "name": f"{name}-self-test",
            "frame_budget": 1200,
            "actions": [
                {"op": "run_frames", "count": 1200},
                {"op": "read", "id": "failures",
                 "address": table[name + "SelfTestFailures"], "width": 16},
                {"op": "read", "id": "completed",
                 "address": table["divisionSelfTestCompleted"], "width": 16},
            ],
            "expect": [
                {"observation": "failures", "equals": 0},
                {"observation": "completed", "equals": 1},
            ],
        })


if __name__ == "__main__":
    main()
