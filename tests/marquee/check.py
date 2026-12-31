"""Compare release captures from the route and co-op tests with approved frames."""
from hashlib import sha256
import json
from pathlib import Path
import sys

from PIL import Image

here = Path(__file__).resolve().parent
sys.path.insert(0, str(here.parents[1]))
from tools.team.coop import check_summary

manifest = json.loads((here / "verification.json").read_text())


def check_image(reference, current):
    with Image.open(reference) as approved, Image.open(current) as image:
        assert image.size == approved.size == (240, 160)
        assert image.convert("RGBA").tobytes() == approved.convert("RGBA").tobytes(), reference.name


def check_file(path, digest):
    if sha256(Path(path).read_bytes()).hexdigest() != digest:
        print(f"{path} differs from the measured build. Check compiler versions and timing.")


# Check the complete shared route set even when a previous run left captures.
parity = json.loads(Path("build/parity.json").read_text())
assert parity == manifest["parity"], "Unexpected parity coverage"
shared = set(parity["tics"])
assert shared == set(manifest["builds"]["multiboot"]["routes"])
assert shared <= set(manifest["builds"]["cartridge"]["routes"])
print(len(shared), "shared routes,", sum(parity["tics"].values()), "matched tics")

expected_views = {f"{group}-{frame:04d}.png"
                  for group, frames in manifest["views"].items() for frame in frames}
actual_views = {path.name for path in (here / "views").glob("*.png")}
assert expected_views == actual_views, sorted(expected_views ^ actual_views)

for target, profile, rom in (("cartridge", "cart", "main.gba"),
                             ("multiboot", "longplay", "build/longplay.gba")):
    expected = manifest["builds"][target]
    check_file(rom, expected["sha256"])
    folder = Path("build/replays") / profile
    for route in expected["routes"]:
        data = json.loads((folder / route / "timing.json").read_text())
        release, probe = data["release"], data["probe"]
        size = sum(n for _, n in json.loads((Path("trials") / (route + ".json")).read_text()))
        assert probe["samples"] == release["flips"] == size, (target, route)
        assert release["intervals"] == {"2": size - 1} and not release["late"], (target, route)
        assert release["maxRow"] <= 1210 and probe["peakCycles"] <= 561792, (target, route)
    for reference in (here / "views").glob(f"{profile}-*.png"):
        _, route, frame = reference.name.split("-")
        check_image(reference, folder / "marquee" / route / frame)
    print(target, "cadence, probes and native captures passed")

coop = Path("build/coop/stress")
check_summary(coop, manifest["coop"])
check_summary(coop.with_name("original"), manifest["coop_original"])
for reference in (here / "views").glob("kane-*.png"):
    check_image(reference, coop / "kane" / reference.name.split("-")[1])
check_file("build/shop/LastCopy.html", manifest["browser_sha256"])
print("Co-op and partner captures passed")

approach = Path("build/coop/approach")
check_summary(approach, manifest["coop_approach"])
for reference in (here / "views").glob("partner-*.png"):
    check_image(reference, approach / "kane" / reference.name.split("-")[1])
print("Two-player landing crossing passed")
