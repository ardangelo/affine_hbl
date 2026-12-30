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
        "shop": "a9992a0cf5cd70221b2f7a1bbf595e2e04f99b25fab8e5a01bf29629b90fe2af",
        "aim": "339645d2ad8c58f62b2adf17224e8aacc2b542911cadb19021666c54cfea7729",
        "turn": "d395f9ee2c56a50b028ac4e35f4a1580c29eb9212e49a739b492f5cecdcea5ee",
        "gate": "ed3219aafc9555b66a8fcde0150454e42b26e1ef5ccf29b0a6596bcc7ec33fb3",
        "clear": "bace4c62e6adc126bac8354f169a8928ddb7ba00c7409192112cacb839b2d4d0"
    }
    # Press Start for one tic. Each movement and combat tic takes two refreshes.
    approach = [idle(first + 24), shot("shop"), hold(8, 2), hold(32, 24), hold(1, 2), idle(86), hold(256, 16)]
    scenario("doorway", [*approach, shot("aim")], 0, 0)
    scenario("portals", [
        *approach, hold(257, 2), hold(256, 18), hold(257, 2), hold(1, 8), hold(258, 2), hold(256, 18), hold(16, 80), idle(4),
        hold(65, 20), idle(20), hold(64, 8), hold(576, 28), hold(18, 2), idle(6), shot("turn"),
        idle(8), hold(576, 12), idle(14), shot("gate"), hold(576, 24), hold(16, 26), hold(1, 2), idle(72), hold(256, 16),
        hold(257, 2), hold(256, 18), hold(257, 2), hold(32, 48), hold(258, 2), idle(102), hold(256, 16), hold(257, 2), hold(256, 18), hold(257, 2), hold(256, 18), hold(257, 2),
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
