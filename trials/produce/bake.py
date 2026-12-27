"""Finish Blender views in PhotoCraft, then index with the Street palette."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / "build/produce/art"
SOURCE = ROOT / "gfx/lava-castle/scenery"


def photocraft():
    cli = os.getenv("PHOTOCRAFT") or shutil.which("photocraft-cli")
    if cli:
        return cli
    path = subprocess.check_output(
        ["flatpak", "info", "--show-location", "ai.storyteller.photocraft"], text=True)
    return Path(path.strip()) / "files/bin/photocraft-cli"


def process(cli, source, dest, *steps):
    args = [cli, "run", source, "--no-gpu"]
    for command, options in steps:
        args.extend(["--cmd", command, "--params", json.dumps(options)])
    subprocess.run([*args, "--out", dest], check=True)


def ink(r, g, b):
    # Keep chromatic accents out of the neutral ramp even in shadow.
    if r - b > 39:
        return 12 + sum(g > stop for stop in (54, 96, 174))
    if g - r > 24:
        return 8 + sum(g > stop for stop in (96, 143, 213))
    return 1 + sum(g > stop for stop in (29, 51, 83, 123, 168, 204))


def bake(edited):
    cli = photocraft()
    with Image.open(SOURCE / "sedan-end.png") as reference:
        palette = reference.getpalette()[:48]
    for name, width, height in (("front", 64, 64), ("end", 32, 64), ("top", 32, 32)):
        master = ART / f"{name}.pcraft"
        resized = ART / f"{name}-small.png"
        if not edited:
            if name == "top":
                # Keep individual highlights separate under the overhead light.
                source = "top-render.png"
                sharpen = dict(amount=100, radius=6, threshold=4)
                tone = dict(brightness=1, contrast=10, name="Lip contrast")
                vibrance = 19
            else:
                source = f"{name}.png"
                sharpen = dict(amount=103, radius=4, threshold=4)
                tone = dict(brightness=12, contrast=9, name="Steel highlights")
                vibrance = 22
            process(cli, ART / source, master,
                    ("filter.sharpen.unsharpMask", sharpen),
                    ("layer.newAdjustmentLayer.brightnessContrast", tone),
                    ("layer.newAdjustmentLayer.vibrance",
                     dict(vibrance=vibrance, saturation=4, name="Fruit skins")))
        size = (width, height)
        process(cli, master, resized,
                ("image.imageSize", dict(width=width, height=height, resample="bicubicSharper")))
        rgb = Image.open(resized).convert("RGB")
        if rgb.size != size:
            raise ValueError(f"Expected {size}, got {rgb.size}")
        face = Image.new("P", size)
        face.putpalette(palette)
        face.putdata([ink(*rgb.getpixel((x, y))) for y in range(height) for x in range(width)])
        face.save(SOURCE / f"counter-{name}.png", bits=4)


def review():
    # Restore the world proportions and compare the source with the compact pack.
    spec = json.loads((ROOT / "assets/profiles/multiboot.json").read_text())["cover"]
    sheet = Image.new("RGB", (198, 141), "#211e23")
    for name, x, width in (("front", 6, 96), ("end", 112, 80)):
        with Image.open(SOURCE / f"counter-{name}.png") as face:
            small = (face.width // spec["width_divisor"], spec["rows"])
            reduced = face.resize(small, Image.Resampling.NEAREST)
            for src, y in ((face, 5), (reduced, 73)):
                sheet.paste(src.resize((width, 40), Image.Resampling.NEAREST), (x, y))
                # One ray per four screen pixels and one sample per two rows.
                far = src.resize((width // 8, 10), Image.Resampling.NEAREST)
                sheet.paste(far.resize((width // 2, 20), Image.Resampling.NEAREST), (x+width//4, y+43))
    sheet.resize((990, 705), Image.Resampling.NEAREST).save(ART / "contact.png")
    with Image.open(SOURCE / "counter-top.png") as top:
        top.resize((576, 480), Image.Resampling.NEAREST).save(ART / "top-preview.png")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--edited", action="store_true", help="Reuse the existing .pcraft files")
    bake(parser.parse_args().edited)
    review()
