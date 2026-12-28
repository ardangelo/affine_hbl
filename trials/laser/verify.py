"""Run the native laser continuity check with python3 trials/laser/verify.py."""
from pathlib import Path
import json
import subprocess

keys = {"-": 0, "Left": 1, "Right": 2, "Down": 4, "A": 8, "B": 16, "Up": 32, "L": 64, "R": 128}


def main():
    out = Path("build/laser-beam")
    sources = Path("game/core.sources").read_text().split()
    sources += ["game/render/SoftwareRenderer.cpp", "system/Hud.cpp", "trials/laser/beam.cpp"]
    subprocess.run(["make", "-s", "-f", "trials/tactics/Makefile",
                    f"OUT={out}", "SOURCES=" + " ".join(sources)], check=True)
    for name in ("laser/route", "laser/gallery", "laser/sweep", "laser/sky", "sight/vertical",
                 "sight/rails", "sight/duel", "cover/recovery"):
        start, *route = json.loads(Path(f"trials/{name}.json").read_text())
        assert start == ["Start", 1]
        stream = "".join(f"{sum(keys[k] for k in held.split('+'))} {n}\n" for held, n in route)
        print(name, flush=True)
        subprocess.run([out / "replay", name], input=stream, text=True, check=True)


if __name__ == "__main__":
    main()
