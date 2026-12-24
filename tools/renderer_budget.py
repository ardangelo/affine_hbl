"""Measure Doorway's packed graphics and tile residency without writing assets."""
from collections import Counter

try:
    from . import generate_demo_assets as assets
except ImportError:
    import generate_demo_assets as assets


def packed(words):
    return 2 * len(assets.pack_vram(words))


def bg_cost(tiles, tilemap):
    _, tilemap = assets.compact_affine_map(tilemap)
    return (packed(assets.halfwords([v for t in tiles for v in t])),
            packed(assets.halfwords(tilemap)))


def report():
    data, _ = assets.compile_assets(assets.ASSET_MAP)
    world = assets.compile_map(assets.ROOT / "maps/doorway.json", assets.ASSET_MAP)
    tiles, _, tilemap, *_ = assets.allocate_grouped_assets(
        *assets.load_source_tiles(), data["tilemap"], data["materials"])
    obj, _ = assets.load_obj_assets(data)
    base = len(tiles)
    capacity = assets.allocate_portal_tiles(world, tiles, tilemap)
    tex, indices = bg_cost(tiles, tilemap)
    print("BG static tiles", len(tiles), "including", len(tiles) - base, "surround tiles")
    print("BG shared writable tiles", capacity, "resident bytes", (len(tiles) + capacity) * 64)
    print("Packed BG", tex, "map", indices)
    size, emitted = assets.compact_affine_map(tilemap)
    print(f"{size}x{size} physical tilemap uses {len(emitted)} bytes in VRAM")
    print("Packed full-size map for comparison", packed(assets.halfwords(tilemap)), "bytes")

    actors = len(obj) // 16
    cost = packed(obj)
    unique = len(Counter(tuple(obj[i:i + 16]) for i in range(0, len(obj), 16)))
    print("OBJ actors", actors, "tiles", actors * 32, "VRAM bytes", cost, "packed bytes", unique, "unique")
    print("Total packed graphics incl. map", tex + indices + cost)
    print("Unassigned BG indices", 256 - len(tiles) - capacity, "OBJ slots before streaming", 1024 - actors)


if __name__ == "__main__":
    report()
