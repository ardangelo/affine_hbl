"""Split the compositions into a lossless shared 8x8 tile dictionary and 20 maps."""

from pathlib import Path
import argparse
import json
import struct

from PIL import Image, ImageDraw, ImageFont

from draw import COLORS, OUT, PALETTE, ROOMS


def sources():
    walls = Image.open(OUT / "walls.png")
    flats = Image.open(OUT / "flats.png")
    for src in (walls, flats):
        assert src.mode == "P" and src.size == (256, 256)
        assert src.getpalette()[:48] == PALETTE and src.info["transparency"] == 0
    for row, room in enumerate("ABCD"):
        w = 128 if row % 2 else 64
        for name, src, x, width in (
            ("gate" if row < 3 else "end", walls, 0, w),
            ("left", walls, 128, 64),
            ("right", walls, 192, 64),
            ("floor", flats, 0, w),
            ("ceiling", flats, 128, w),
        ):
            img = src.crop((x, row * 64, x + width, row * 64 + 64))
            for n, c in enumerate(img.tobytes()):
                u, v = n % width, n // width
                hole = name == "gate" and width // 4 <= u < width * 3 // 4 and v >= 16
                assert (c == 0) == hole and c < 16, (room, name, u, v, c)
            yield room + "-" + name, img


def pack(dest):
    dest.mkdir(parents=True, exist_ok=True)
    ids = {bytes(64): 0}
    maps = {}
    indices = bytearray()
    originals = dict(sources())
    for name, img in originals.items():
        record = {"offset_bytes": len(indices), "columns": img.width // 8, "rows": img.height // 8}
        maps[name] = record
        for y in range(0, img.height, 8):
            for x in range(0, img.width, 8):
                pixels = img.crop((x, y, x + 8, y + 8)).tobytes()
                indices.extend(struct.pack("<H", ids.setdefault(pixels, len(ids))))
    pixels = b"".join(ids)
    tiles = bytes(a | (b << 4) for a, b in zip(pixels[::2], pixels[1::2]))
    palette = bytearray()
    for c in COLORS:
        r, g, b = (v >> 3 for v in bytes.fromhex(c))
        palette.extend(struct.pack("<H", r | (g << 5) | (b << 10)))
    (dest / "tiles.4bpp").write_bytes(tiles)
    (dest / "maps.bin").write_bytes(indices)
    (dest / "palette.bgr555").write_bytes(palette)
    (dest / "surfaces.json").write_text(json.dumps(maps, indent=2) + "\n")
    print(
        len(ids),
        "unique tiles including zero,",
        len(indices) // 2,
        "placements,",
        len(tiles) + len(indices) + len(palette),
        "bytes",
    )
    # Decode the exact files and use the result for the contact sheet.
    tile_bytes = (dest / "tiles.4bpp").read_bytes()
    tile_pixels = bytes(p for byte in tile_bytes for p in (byte & 15, byte >> 4))
    map_bytes = (dest / "maps.bin").read_bytes()
    rebuilt = {}
    counts = {r: set() for r in "ABCD"}
    for key, m in json.loads((dest / "surfaces.json").read_text()).items():
        cols, rows = m["columns"], m["rows"]
        out = Image.new("P", (8 * cols, 8 * rows))
        out.putpalette(PALETTE)
        for n in range(cols * rows):
            at = struct.unpack_from("<H", map_bytes, m["offset_bytes"] + n * 2)[0] * 64
            if at and key[2:] not in ("left", "right"):
                counts[key[0]].add(at // 64)
            tile = Image.frombytes("P", (8, 8), tile_pixels[at : at + 64])
            out.paste(tile, (n % cols * 8, n // cols * 8))
        assert out.tobytes() == originals[key].tobytes()
        rebuilt[key] = out
    print("Unique nonblank gate/end, floor and ceiling tiles per room")
    for room, tileset in counts.items():
        print(room, len(tileset))
    print("Total across the four rooms", len(set.union(*counts.values())))
    return rebuilt


def sheet(images):
    board = Image.new("RGB", (1696, 1194), "#110f19")
    d = ImageDraw.Draw(board)
    font = {n: ImageFont.load_default(n) for n in (16, 20, 25, 40)}
    pale, dim, gold = "#fff1dc", "#beb1c6", "#ffb52e"

    def text(x, y, label, n=16, color=dim):
        d.text((x, y), label, font=font[n], fill=color, anchor="lt")

    text(36, 30, "LAVA CASTLE", 40, pale)
    text(37, 87, "DOORWAY     /     20 ASSEMBLED SURFACES", 16, gold)
    for n, c in enumerate(COLORS[1:]):
        d.rectangle((1198 + n * 31, 46, 1224 + n * 31, 72), fill="#" + c)
    columns = [
        ("GATE  /  END WALL", 0, 128),
        ("LEFT WALL", 406, 64),
        ("RIGHT WALL", 620, 64),
        ("FLOOR", 834, 128),
        ("CEILING", 1240, 128),
    ]
    # 3x nearest-neighbor pixels. Keep narrow and wide rooms on the same scale.
    for name, x, width in columns:
        text(36 + x, 144, name)
    for i, room in enumerate("ABCD"):
        y = 174 + 248 * i
        line = "#3c3348"
        d.line((36, y, 1658, y), fill=line)
        text(37, y + 13, room, 20, gold)
        text(74, y + 13, ROOMS[i], 20, pale)
        for (_, x, width), role in zip(
            columns, ("gate" if room != "D" else "end", "left", "right", "floor", "ceiling")
        ):
            img = images[room + "-" + role]
            src = img.convert("RGB").resize((img.width * 3, 192), Image.Resampling.NEAREST)
            board.paste(src, (36 + x + (width - img.width) * 3 // 2, y + 44))
    return board


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Directory for packed tiles, maps and palette")
    args = parser.parse_args()
    sheet(pack(args.output)).save(OUT / "surfaces.png")
