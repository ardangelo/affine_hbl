"""Compare shared renderer output and production ROM cadence with the frozen Doorway build."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import tempfile

from profile_renderer import measure_route, profile_pacing, run, symbols


def replay(args, name, out):
    scenario = json.loads(Path(f".omp/scenarios/{name}.json").read_text())
    script = []
    for action in scenario["actions"]:
        op = action["op"]
        if op == "read":
            script.append(f'print("PROFILE|{action["id"]}|" .. emu:read16({action["address"]}))')
        elif op == "screenshot":
            path = out / Path(action["file"]).name
            script.append(f'emu:screenshot({json.dumps(str(path))})')
        else:
            step = action.get("args", action)
            script.append(f'emu:setKeys({step.get("mask", 0)})')
            script.append(f'for i=1,{step["count"]} do emu:runFrame() end')
            script.append('emu:setKeys(0)')
    values = {}
    for line in run(args, "\n".join(script)):
        _, key, value = line.split("|")
        values[key] = int(value)
    for test in scenario["expect"]:
        if "artifact" in test:
            path = out / Path(test["artifact"]).name
            if sha256(path.read_bytes()).hexdigest() != test["sha256"]:
                # Different libpng builds can encode identical pixels differently.
                # Require the original pinned file and exact decoded pixels.
                from PIL import Image
                reference = Path("tests/marquee/views") / path.name
                if not reference.is_file() or sha256(reference.read_bytes()).hexdigest() != test["sha256"]:
                    raise SystemExit(f"Unexpected image {path.name}")
                with Image.open(path) as current, Image.open(reference) as approved:
                    if (current.size != approved.size or current.mode != approved.mode or
                            current.convert('RGBA').tobytes() != approved.convert('RGBA').tobytes()):
                        raise SystemExit(f"Unexpected pixels {path.name}")
                print(path.name, "same pixels, different PNG encoding")
        else:
            key = test["observation"]
            value = values[key]
            if not (test.get("min", 0) <= value <= test.get("max", 65535)
                    and test.get("equals", value) == value):
                raise SystemExit(f"{name} {key} = {value}, expected {test}")
    print(name, "matched")


def stress(args, table, baseline):
    def trial(line):
        route = [tuple(map(int, pair.split(","))) for pair in line.split()]
        return Counter(measure_route(args, table, [(0, 96), (12, 2), (0, 2)] + route, 116)["refreshIntervals"])

    paths = Path("tools/wall_stress_inputs.txt").read_text().splitlines()
    with ThreadPoolExecutor(4) as pool:
        gaps = sum(pool.map(trial, paths), Counter())
    print(len(paths), "paths", dict(gaps), "reference", baseline)
    reference = {int(k): v for k, v in baseline.items()}
    # Compare the fraction of extra refreshes, allowing 0.1 percentage point jitter.
    def late(hist):
        return sum((n - 2) * count for n, count in hist.items()) / sum(hist.values())
    if min(gaps) != 2 or max(gaps) > max(reference) or late(gaps) > late(reference) + 0.001:
        raise SystemExit("Stress pacing regression")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", action="store_true")
    parser.add_argument("--gba", action="store_true")
    parser.add_argument("--stress", action="store_true")
    parser.add_argument("--captures", type=Path)
    parser.add_argument("--rom", type=Path, default=Path("main.gba"))
    parser.add_argument("--elf", type=Path, default=Path("main.elf"))
    args = parser.parse_args()
    baseline = json.loads(Path("tests/baseline/shop.json").read_text())
    if not any((args.host, args.gba, args.stress)):
        parser.error("select --host, --gba or --stress")
    if args.host:
        for target in ("pixel-probe", "sprite-probe"):
            output = subprocess.check_output(["make", "--no-print-directory", "-s", target])
            if sha256(output).hexdigest() != baseline[target]:
                raise SystemExit(f"{target} differs from {baseline['name']}")
            print(target, "matched")
    if args.gba or args.stress:
        table = symbols(args.elf)
    if args.gba:
        with tempfile.TemporaryDirectory() as tmp:
            out = (args.captures or Path(tmp)).resolve()
            out.mkdir(parents=True, exist_ok=True)
            for name in ("doorway", "portals"):
                replay(args, name, out)
        results = profile_pacing(args, table)
        for route, target in baseline["fps"].items():
            result = results[route]
            print(route, result)
            if min(result["refreshIntervals"]) != 2 or result["fps"] < target:
                raise SystemExit(f"{route} cadence regression")
    if args.stress:
        stress(args, table, baseline["stress"])


if __name__ == "__main__":
    main()
