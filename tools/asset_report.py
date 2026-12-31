"""Report audited memory use and actual linked symbols for the two release images."""
import json
from pathlib import Path
import re
import subprocess
import sys

from . import asset_catalog, reduction, street_props

OUTPUT = Path("build/assets")


def report(folder, multiboot):
    rom = folder/"main.gba"
    elf = folder/"main.elf"
    audit = [sys.executable, "-m", "tools.check_gba_link", "--turn-overlay",
             "--rom", rom, "--elf", elf, "--map", folder/"main.map"]
    if multiboot:
        audit.extend(["--longplay", "--audio"])
    log = subprocess.check_output(audit, text=True)
    memory = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", log)}
    # These sizes include data that may share storage at different times.
    # The linker audit above determines the actual RAM charge.
    symbols = subprocess.check_output(["arm-none-eabi-nm", "-C", "-S", "--size-sort", elf], text=True)
    arrays = []
    for line in symbols.splitlines():
        parts = line.split(maxsplit=3)
        if len(parts) != 4 or parts[2] not in "rRdDuV" or parts[3].startswith("__"):
            continue
        arrays.append(dict(symbol=parts[3], bytes=int(parts[1], 16)))
    runner = sum(a["bytes"] for a in arrays if a["symbol"].startswith("runner64::"))
    sizes = {a["symbol"]:a["bytes"] for a in arrays}
    # Each logical body references two half maps. The cartridge bank
    # begins after the unarmed and support maps, multiboot starts at zero.
    first = 0
    if not multiboot:
        header = Path("game/generated/runner_art.gen.hpp").read_text()
        first = int(re.search(r"bodyBase\[\] = \{\s*(\d+)", header)[1])
    halves = sizes["runner64::starts"]//2 - first
    assert halves > 0 and halves % 2 == 0
    return dict(image=rom.stat().st_size, memory=memory, runnerDataBytes=runner,
                runnerPoseSlots=halves//2, data=arrays[::-1])


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    reports = {}
    for profile, folder in [("cartridge", "gba-cart"), ("multiboot", "gba-silent-longplay")]:
        mb = profile == "multiboot"
        item = reports[profile] = report(Path("build")/folder, mb)
        mem = item["memory"]
        print(f"{profile}   {item['image']:,} bytes")
        print(f"  EWRAM {mem['ewramBytes']:,}   IWRAM peak {mem['iwramPeakBytes']:,}")
        print(f"  Runner data symbols {item['runnerDataBytes']:,}")
        print(f"  Body slots {item['runnerPoseSlots']:,}" +
              (" including unarmed and shared aim" if mb else " equipped, both costumes"))
        if mb:
            print(f"  After audio reserves   EWRAM {mem['afterReserve']:,}   IWRAM {mem['iwramAfterReserve']:,}")
        for entry in item['data'][:6]:
            print(f"  {entry['bytes']:>8,}  {entry['symbol']}")
    full = street_props.load()
    profile = reduction.policy()
    small = reduction.reduce_props(full, profile["props"])
    reports["multiboot"]["policy"] = profile
    placements = asset_catalog.read(asset_catalog.ROOT/"maps/dressing.json")
    reports["source_props"] = {
        key: dict(size=image.size, reducedSize=small[key].size if small[key] else None,
                  placements=sum(row["prop"] == key for row in placements))
        for key, image in full.items()}
    path = OUTPUT/"report.json"
    path.write_text(json.dumps(reports, indent=2)+"\n")
    print(path)


if __name__ == "__main__":
    main()
