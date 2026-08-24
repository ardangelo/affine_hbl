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
    parser.add_argument("--irq-overhead", type=int, default=18)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    table = symbols(args.elf)
    diagnostics = table.get("rendererDiagnostics")
    if diagnostics is None:
        raise SystemExit("rendererDiagnostics symbol missing")
    common = {"schema_version": 1, "seed": 0}

    write(args.out / "doorway.json", {
        **common,
        "name": "doorway",
        "frame_budget": 280,
        "actions": [
            {"op": "run_frames", "count": 124},
            {"op": "adapter_action", "name": "hold_mask", "args": {"mask": 64, "count": 120}},
            {"op": "adapter_action", "name": "hold_mask", "args": {"mask": 2, "count": 8}},
            {"op": "adapter_action", "name": "hold_mask", "args": {"mask": 4, "count": 8}},
            {"op": "read", "id": "frame", "address": diagnostics, "width": 16},
            {"op": "read", "id": "subsector", "address": diagnostics + 2, "width": 16},
            {"op": "read", "id": "primary", "address": diagnostics + 4, "width": 16},
            {"op": "read", "id": "secondary", "address": diagnostics + 6, "width": 16},
            {"op": "read", "id": "empty", "address": diagnostics + 8, "width": 16},
            {"op": "read", "id": "rejected", "address": diagnostics + 10, "width": 16},
            {"op": "read", "id": "conflicts", "address": diagnostics + 12, "width": 16},
            {"op": "read", "id": "transitions", "address": diagnostics + 14, "width": 16},
            {"op": "screenshot", "file": "screenshots/doorway.png"},
        ],
        "expect": [
            {"observation": "frame", "min": 1, "max": 65535},
            {"observation": "subsector", "equals": 1},
            {"observation": "primary", "min": 1, "max": 160},
            {"observation": "secondary", "min": 1, "max": 160},
            {"observation": "empty", "equals": 0},
            {"observation": "rejected", "equals": 0},
            {"observation": "conflicts", "equals": 0},
            {"observation": "transitions", "min": 1, "max": 65535},
            {"artifact": "screenshots/doorway.png", "sha256": "f91770c8978d67997e3ce6c24cd9771bbc88ab20acc258ba4fad66d14044059c"},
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
    profile = next((value for name, value in table.items() if "hblankMaxBodyCycles" in name), None)
    if profile is not None:
        write(args.out / "hblank.json", {
            **common,
            "name": "hblank-profile",
            "frame_budget": 120,
            "actions": [
                {"op": "run_frames", "count": 120},
                {"op": "read", "id": "body", "address": profile, "width": 16},
            ],
            "expect": [{"observation": "body", "min": 1, "max": 180 - args.irq_overhead}],
        })


if __name__ == "__main__":
    main()
