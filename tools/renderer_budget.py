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
    tiles, palette, tilemap, *_ = assets.allocate_grouped_assets(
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
    _, params = assets.build_room_planes(world, tiles, tilemap, palette, obj)
    # Patch order and dimensions from build_room_planes.
    parts = [("actors", actors), ("C wall", 64), ("C floor", 32), ("C ceiling", 32),
             ("D wide", 64), ("D narrow", 32), ("B jamb", 32)]
    assert actors == params["tile"] and params["jambTile"] == actors + 224
    assert len(obj) == 16 * sum(n for _, n in parts)
    print("OBJ                            tiles   VRAM(B)  packed delta(B)  unique")
    end = cost = 0
    for name, count in parts:
        start = end
        end += 16 * count
        next_cost = packed(obj[:end])
        hist = Counter(tuple(obj[i:i + 16]) for i in range(start, end, 16))
        print(f"{name:28} {count:7} {count*32:9} {next_cost - cost:16} {len(hist):7}")
        cost = next_cost
    print("Total packed graphics incl. map", tex + indices + cost)
    print("Unassigned BG indices", 256 - len(tiles) - capacity, "OBJ slots before streaming", 1024 - end // 16)


if __name__ == "__main__":
    report()
