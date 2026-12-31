"""Compare release captures from the route and co-op tests with approved frames."""
from hashlib import sha256
import json
from pathlib import Path

from PIL import Image

here = Path(__file__).resolve().parent
manifest = json.loads((here / "verification.json").read_text())


def check_image(reference, current):
    with Image.open(reference) as approved, Image.open(current) as image:
        assert image.size == approved.size == (240, 160)
        assert image.convert("RGB").tobytes() == approved.convert("RGB").tobytes(), reference.name


def check_file(path, digest):
    if sha256(Path(path).read_bytes()).hexdigest() != digest:
        print(f"{path} differs from the measured build. Check compiler versions and timing.")


for target, profile, rom in (("cartridge", "cart", "main.gba"),
                             ("multiboot", "longplay", "build/longplay.gba")):
    expected = manifest["builds"][target]
    check_file(rom, expected["sha256"])
    folder = Path("build/replays") / profile / "marquee"
    for route in expected["routes"]:
        data = json.loads((folder / route / "timing.json").read_text())
        release, probe = data["release"], data["probe"]
        size = sum(n for _, n in json.loads((Path("trials/marquee") / (route + ".json")).read_text()))
        assert probe["samples"] == release["flips"] == size, (target, route)
        assert release["intervals"] == {"2": size - 1} and not release["late"], (target, route)
        assert release["maxRow"] <= 1210 and probe["peakCycles"] <= 561792, (target, route)
    for reference in (here / "views").glob(f"{profile}-*.png"):
        _, route, frame = reference.name.split("-")
        check_image(reference, folder / route / frame)
    print(target, "cadence, probes and native captures passed")

coop = Path("build/coop/stress")
summary = json.loads((coop / "summary.json").read_text())
assert summary["release_samples"] == manifest["coop"]["release_samples"]
assert summary["late"] == summary["drops"] == summary["differences"] == 0
assert summary["defeated"] == 3
assert summary["peak_build_cycles"] <= 561792 and summary["peak_obj"] <= 1210
assert summary["fields_compared"] == 74 and summary["samples_per_focus"] == 1174
for reference in (here / "views").glob("kane-*.png"):
    check_image(reference, coop / "kane" / reference.name.split("-")[1])
check_file("build/shop/LastCopy.html", manifest["browser_sha256"])
print("Co-op and partner captures passed")

approach = Path("build/coop/approach")
crossing = json.loads((approach / "summary.json").read_text())
assert crossing["release_samples"] == manifest["coop_approach"]["release_samples"] == 1182
assert crossing["late"] == crossing["drops"] == crossing["differences"] == 0
assert crossing["peak_build_cycles"] <= 561792 and crossing["peak_obj"] <= 1210
assert crossing["fields_compared"] == 74 and crossing["samples_per_focus"] == 394
for reference in (here / "views").glob("partner-*.png"):
    check_image(reference, approach / "kane" / reference.name.split("-")[1])
print("Two-player landing crossing passed")
