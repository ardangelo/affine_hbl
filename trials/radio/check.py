from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
import subprocess
import sys
from tempfile import TemporaryDirectory
from PIL import Image, ImageChops
from tools.shop_replay import replay


variant = {"1":"vox","2":"speech","3":"sunny"}.get(os.environ.get("VOX"),"radio")
base = Path("build/audio").resolve()
rom = base/variant/"main.gba"


def shop(mode):
    camera = "handicam" if mode else "steady"
    counts = Counter()
    for direct in (False, True):
        folder = Path(camera)/"direct" if direct else Path(camera)
        out = rom.parent/folder
        out.mkdir(parents=True, exist_ok=True)
        control = base/"base"/folder
        control.mkdir(parents=True, exist_ok=True)
        replay(base/"base/main.gba", control, mode, direct=direct)
        samples = replay(rom, out, mode, direct=direct)
        if direct:  # Count both boundaries between the three combat stages.
            samples = {"direct":samples["clear"]}
        for key, rows in samples.items():
            if key in ("clear","turn"):
                continue
            for a,b in zip(rows,rows[1:]):
                counts[b[0]-a[0]] += 1
                if b[0]-a[0]!=2:
                    print("late",mode,key,a[0],b[0])
        shots = list(out.glob("*.png"))
        assert len(shots)==(14 if direct else 38)
        shelf = {} if direct else {
            "stockroom.png": (138,18,204,60), "free-run.png": (138,18,204,60),
        }
        for file in shots:
            with Image.open(file) as a, Image.open(control/file.name) as b:
                delta = ImageChops.difference(a.convert("RGB"),b.convert("RGB")).getbbox()
                assert delta == shelf.pop(file.name,None), (camera,file.name,delta)
        assert not shelf
        print(camera,direct,len(shots),"captures compared")
    print(camera,counts)
    return counts


def regression():
    # Leave the product scenarios and their boot timing alone.
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        scenarios = root/".omp/scenarios"
        subprocess.run([sys.executable, "tools/generate_mgba_scenarios.py",
                        "--elf", rom.with_suffix(".elf"), "--out", scenarios], check=True)
        for path in (".omp/skills", "tools", "tests"):
            (root/path).symlink_to(Path(path).resolve(), target_is_directory=True)
        subprocess.run([sys.executable, "tools/regression.py", "--gba", "--stress",
                        "--rom", rom, "--elf", rom.with_suffix(".elf"),
                        "--captures", rom.parent/"captures"], cwd=root, check=True)


if __name__=="__main__":
    with ThreadPoolExecutor(2) as pool:
        jobs = [pool.submit(shop, mode) for mode in (True,False)]
        regression()
        for job in jobs:
            assert job.result()==Counter({2:3695})
