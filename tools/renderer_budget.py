"""Measure Doorway's packed graphics and tile residency without writing assets."""
from collections import Counter

try:
    from . import generate_demo_assets as assets
except ImportError:
    import generate_demo_assets as assets


def packed(words):
    return 2 * len(assets.pack_vram(words))


def report():
    data, _ = assets.compile_assets(assets.ASSET_MAP)
    world = assets.compile_map(assets.ROOT / "maps/doorway.json", assets.ASSET_MAP)
    faces, specs, colors = assets.artwork()
    tiles, _ = assets.compose(faces, specs)
    banks, tilemap = assets.allocate_banks(tiles, data["tilemap"], data["materials"])
    obj, _ = assets.load_obj_assets(data)
    capacity = assets.allocate_portal_tiles(world, banks, tilemap)
    _, remap, _ = assets.joined_palette([assets.gba_color(c) for c in colors], faces, world)
    software, _ = assets.software_textures(faces, world, remap)
    elevations = packed(assets.halfwords(software))
    tex = 0
    for i, bank in enumerate(banks):
        padded = bank if i == 3 else bank + [bytes(64)] * (256 - len(bank))
        tex += packed(assets.halfwords(b"".join(padded)))
        print("BG", i, "tiles including blank", len(bank),
              "free", 256 - len(bank) - (capacity + 64 if i == 3 else 0))
    size, emitted = assets.compact_affine_map(tilemap)
    indices = packed(assets.halfwords(emitted))
    print("BG shared writable tiles", capacity, "bytes", capacity * 64)
    print("Packed BG", tex, "map", indices, "sidewalls", elevations)
    print(f"{size}x{size} physical tilemap uses {len(emitted)} bytes in VRAM")
    print("Packed full-size map for comparison", packed(assets.halfwords(tilemap)), "bytes")

    actors = len(obj) // 16
    cost = packed(obj)
    unique = len(Counter(tuple(obj[i:i + 16]) for i in range(0, len(obj), 16)))
    print("OBJ actors", actors, "tiles", actors * 32, "VRAM bytes", cost, "packed bytes", unique, "unique")
    assets.append_shadow(obj)
    print("OBJ including shadow", len(obj) * 2, "VRAM bytes", packed(obj), "packed bytes")
    print("Total packed graphics incl. map", tex + indices + elevations + packed(obj))
    print("OBJ slots before streaming", 1024 - len(obj) // 16)


if __name__ == "__main__":
    report()
