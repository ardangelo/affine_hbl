#!/usr/bin/env python3
import argparse
import json
import re
import subprocess
from pathlib import Path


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


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--elf", type=Path, default=Path("main.elf"))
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

    write(args.out / "doorway.json", {
        **common,
        "name": "doorway",
        "frame_budget": 760,
        "actions": [
            # Walk into B and back to A, looking down over the step.
            idle(149), hold(64, 110), hold(256, 30), hold(1, 16), hold(128, 46), idle(11),
            {"op": "read", "id": "frame", "address": diagnostics, "width": 16},
            {"op": "read", "id": "sector", "address": diagnostics + 2, "width": 16},
            {"op": "read", "id": "primary", "address": diagnostics + 4, "width": 16},
            {"op": "read", "id": "secondary", "address": diagnostics + 6, "width": 16},
            {"op": "read", "id": "empty", "address": diagnostics + 8, "width": 16},
            {"op": "read", "id": "rejected", "address": diagnostics + 10, "width": 16},
            {"op": "read", "id": "conflicts", "address": diagnostics + 12, "width": 16},
            {"op": "read", "id": "transitions", "address": diagnostics + 14, "width": 16},
            *[{"op": "read", "id": name, "address": sprite_diagnostics + 2 * index, "width": 16}
              for index, name in enumerate((
                  "active_mobjs", "visible_objects", "visible_primitives", "dropped_objects",
                  "masked_objects", "admitted", "fragment_bytes", "peak_cycles", "line_drops",
                  "tile_drops", "entry_drops", "matrix_drops", "matrices", "entries", "shadows"
              ))],
            {"op": "screenshot", "file": "screenshots/doorway.png"},
        ],
        "expect": [
            {"observation": "frame", "min": 162, "max": 166},
            {"observation": "sector", "equals": 0},
            {"observation": "primary", "min": 1, "max": 160},
            {"observation": "secondary", "min": 1, "max": 160},
            {"observation": "empty", "equals": 0},
            {"observation": "rejected", "equals": 0},
            {"observation": "conflicts", "equals": 0},
            {"observation": "transitions", "equals": 2},
            {"observation": "active_mobjs", "equals": 8},
            {"observation": "visible_objects", "equals": 7},
            {"observation": "visible_primitives", "min": 1, "max": 128},
            {"observation": "dropped_objects", "equals": 0},
            {"observation": "masked_objects", "min": 1, "max": 7},
            {"observation": "admitted", "min": 1, "max": 7},
            {"observation": "fragment_bytes", "min": 32, "max": 6144},
            {"observation": "peak_cycles", "min": 1, "max": 1210},
            {"observation": "matrices", "min": 1, "max": 32},
            {"observation": "entries", "min": 1, "max": 128},
            {"observation": "shadows", "min": 1, "max": 7},
            {"artifact": "screenshots/doorway.png", "sha256": "3a7947745838568bba2978cec327d86bfe243e85c0930e5bf31050af15054a27"},
        ],
    })
    # At 30 degrees check the joined jamb, pitch to put C and D on
    # the same page, then return to level and approach D directly.
    write(args.out / "portals.json", {
        **common,
        "name": "portals",
        "frame_budget": 760,
        "actions": [
            idle(60), hold(4, 6), idle(4), hold(4, 6), idle(4),
            hold(32, 24), idle(14), hold(64, 68), idle(14),
            {"op": "screenshot", "file": "screenshots/c.png"},
            hold(32, 8), idle(14), hold(64, 4), idle(14), hold(2, 6), idle(14),
            {"op": "screenshot", "file": "screenshots/chain.png"},
            idle(2), hold(1, 6), idle(12), hold(32, 16), idle(14), hold(64, 76), idle(14),
            {"op": "screenshot", "file": "screenshots/d.png"},
        ],
        "expect": [
            {"artifact": "screenshots/c.png", "sha256": "2c9308fe604669cff135a0144831636251e060f83ed14351c0d349d1a6ae1788"},
            {"artifact": "screenshots/chain.png", "sha256": "ddc71ee82265c84d1ddf56314e21d29d8781fc4a62c5a74b7a315e8cfc99eedb"},
            {"artifact": "screenshots/d.png", "sha256": "321d307300b93d0eca695b8414dbe62cab9f58e8eaa719bf4b983068a2eab873"},
        ],
    })
    if "trigSelfTestFailures" in table:
        address = table["trigSelfTestFailures"]
        write(args.out / "trig.json", {
            **common,
            "name": "trig-self-test",
            "frame_budget": 5,
            "actions": [
                {"op": "run_frames", "count": 5},
                {"op": "read", "id": "failures", "address": address, "width": 16},
            ],
            "expect": [{"observation": "failures", "equals": 0}],
        })
    division_failures = table.get("divisionSelfTestFailures")
    division_completed = table.get("divisionSelfTestCompleted")
    if division_failures is not None and division_completed is not None:
        write(args.out / "division.json", {
            **common,
            "name": "division-self-test",
            "frame_budget": 600,
            "actions": [
                {"op": "run_frames", "count": 600},
                {"op": "read", "id": "failures",
                 "address": division_failures, "width": 16},
                {"op": "read", "id": "completed",
                 "address": division_completed, "width": 16},
            ],
            "expect": [
                {"observation": "failures", "equals": 0},
                {"observation": "completed", "equals": 1},
            ],
        })


if __name__ == "__main__":
    main()
