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

    write(args.out / "doorway.json", {
        **common,
        "name": "doorway",
        "frame_budget": 420,
        "actions": [
            # The current multiboot build produces its first frame at
            # refresh 33. Keep the same number of idle game frames before input.
            {"op": "run_frames", "count": 149},
            {"op": "adapter_action", "name": "hold_mask", "args": {"mask": 64, "count": 120}},
            {"op": "adapter_action", "name": "hold_mask", "args": {"mask": 256, "count": 40}},
            {"op": "adapter_action", "name": "hold_mask", "args": {"mask": 1, "count": 16}},
            {"op": "adapter_action", "name": "hold_mask", "args": {"mask": 128, "count": 80}},
            {"op": "read", "id": "frame", "address": diagnostics, "width": 16},
            {"op": "read", "id": "sector", "address": diagnostics + 2, "width": 16},
            {"op": "read", "id": "primary", "address": diagnostics + 4, "width": 16},
            {"op": "read", "id": "secondary", "address": diagnostics + 6, "width": 16},
            {"op": "read", "id": "empty", "address": diagnostics + 8, "width": 16},
            {"op": "read", "id": "rejected", "address": diagnostics + 10, "width": 16},
            {"op": "read", "id": "conflicts", "address": diagnostics + 12, "width": 16},
            {"op": "read", "id": "transitions", "address": diagnostics + 14, "width": 16},
            {"op": "read", "id": "active_mobjs", "address": sprite_diagnostics, "width": 16},
            {"op": "read", "id": "visible_objects", "address": sprite_diagnostics + 2, "width": 16},
            {"op": "read", "id": "visible_primitives", "address": sprite_diagnostics + 4, "width": 16},
            {"op": "read", "id": "dropped_objects", "address": sprite_diagnostics + 6, "width": 16},
            {"op": "read", "id": "clipped_primitives", "address": sprite_diagnostics + 8, "width": 16},
            {"op": "screenshot", "file": "screenshots/doorway.png"},
        ],
        "expect": [
            # Eight repeated refreshes with full artwork and gate lighting.
            {"observation": "frame", "min": 365, "max": 369},
            {"observation": "sector", "equals": 0},
            {"observation": "primary", "min": 1, "max": 160},
            {"observation": "secondary", "min": 1, "max": 160},
            {"observation": "empty", "equals": 0},
            {"observation": "rejected", "equals": 0},
            {"observation": "conflicts", "equals": 0},
            {"observation": "transitions", "min": 1, "max": 65535},
            {"observation": "active_mobjs", "equals": 2},
            {"observation": "visible_objects", "equals": 2},
            {"observation": "visible_primitives", "equals": 4},
            {"observation": "dropped_objects", "equals": 0},
            {"observation": "clipped_primitives", "equals": 0},
            {"artifact": "screenshots/doorway.png", "sha256": "e3c091b4759e2c85f79ca6d8619f61a29cea7d8934484ee57cafa9fc99c7fcbb"},
        ],
    })
    # At 30 degrees check the joined jamb, pitch to put C and D on
    # the same page, then return to level and approach D directly.
    def hold(mask, count):
        return {"op": "adapter_action", "name": "hold_mask",
                "args": {"mask": mask, "count": count}}

    def idle(count):
        return {"op": "run_frames", "count": count}

    write(args.out / "portals.json", {
        **common,
        "name": "portals",
        "frame_budget": 320,
        "actions": [
            idle(60), hold(4, 6), idle(4), hold(4, 6), idle(4),
            hold(32, 24), hold(64, 68), idle(5),
            {"op": "screenshot", "file": "screenshots/c.png"},
            hold(32, 8), hold(64, 4), hold(2, 6), idle(5),
            {"op": "screenshot", "file": "screenshots/chain.png"},
            hold(1, 6), hold(32, 16), hold(64, 76), idle(5),
            {"op": "screenshot", "file": "screenshots/d.png"},
        ],
        "expect": [
            {"artifact": "screenshots/c.png", "sha256": "9dc7a15f3820eceec7524dfe18e9b23d02180c2b7a3e620c1b39172028dc4912"},
            {"artifact": "screenshots/chain.png", "sha256": "b59718640a3b0c8122c6eb9e3b12f06886a0966ed93f27dcd9b43cad5143739c"},
            {"artifact": "screenshots/d.png", "sha256": "3b64d2cf2a372f49d58c67a4c2e81a71865c32e4f380766a26028d3e4e157f8b"},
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
