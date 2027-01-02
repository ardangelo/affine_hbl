"""Capture the same gameplay tics in mGBA and inspect the source art before packing."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory

from PIL import Image, ImageDraw, ImageFont

from . import asset_catalog, shop_lighting
from .capture_route import record

OUT = Path("build/assets")
DARK, TEXT = "#121821", "#e1edf1"


def labels(board):
    draw = ImageDraw.Draw(board)
    try:
        draw.font = ImageFont.load_default(size=15)
    except TypeError:  # Pillow before 10.1
        draw.font = ImageFont.load_default()
    return draw


def source_sheet():
    full = asset_catalog.read_cover(asset_catalog.catalog(), ("header", "case", "rack", "stockwall"))
    compact = {k: v.resize((48, 32), Image.Resampling.NEAREST) if k in ("case", "rack") else v
               for k, v in full.items()}
    compact["header"] = full["header"].point([12 if i == 12 else 0 for i in range(256)])
    board = Image.new("RGB", (680, 40+100*len(full)), DARK)
    draw = labels(board)
    for x, title in [(150, "Cartridge input"), (410, "Multiboot input before packing")]:
        draw.text((x, 12), title, TEXT)
    palette = bytes(v*255//31 for color in shop_lighting.PALETTE for v in color)
    for i, key in enumerate(full):
        top = 40+i*100
        draw.text((16, top+36), key, TEXT)
        for x, tile in [(150, full[key]), (410, compact[key])]:
            if tile is None:
                draw.text((x, top+36), "omitted", TEXT)
                continue
            image = tile.copy()
            image.putpalette(palette)
            scale = max(1, min(4, 230//tile.width, 94//tile.height))
            image = image.resize((tile.width*scale, tile.height*scale), Image.Resampling.NEAREST)
            board.paste(image.convert("RGB"), (x, top), image.point([0]+[255]*255, "L"))
    board.save(OUT/"props.png")


def comparison():
    route = json.loads(Path("tests/routes/shop/early.json").read_text())
    samples = [(2, "Neon"), (130, "Landing"), (218, "Shop 1"), (350, "Hall"),
               (452, "Shop 2"), (824, "Exit"), (1010, "Market")]
    board = Image.new("RGB", (1060, 40+326*len(samples)), DARK)
    draw = labels(board)
    for x, name, rom in [(84, "Spectrum / cartridge", "build/gba-cart/main.gba"),
                         (572, "Exposure / multiboot", "build/gba-silent-longplay/main.gba")]:
        draw.text((x, 12), name, TEXT)
        with TemporaryDirectory() as tmp:
            stats = record(Path(rom), route, Path(tmp), True)
            count = sum(n for _, n in route)
            if stats["intervals"] != {2: count-1} or stats["flips"] != count:
                raise RuntimeError(f"{name} cadence changed: {stats}")
            for i, (frame, label) in enumerate(samples):
                y = 40+i*326
                draw.text((8, y+145), f"{label}\n{frame:04}", TEXT)
                with Image.open(Path(tmp)/f"{frame:04}.png") as image:
                    board.paste(image.resize((480, 320), Image.Resampling.NEAREST), (x, y))
    board.save(OUT/"comparison.png")


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    source_sheet()
    comparison()
    print(OUT/"comparison.png", OUT/"props.png")
