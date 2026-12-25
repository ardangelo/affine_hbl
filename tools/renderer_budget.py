"""Measure Doorway's packed graphics and tile residency without writing assets."""
from collections import Counter

try:
    from . import generate_demo_assets as assets
except ImportError:
    import generate_demo_assets as assets


def packed(words):
    return 2 * len(assets.pack_vram(words))


def report():
    world, data = assets.compile_level(assets.ROOT / "maps/doorway.json", assets.ASSET_MAP)
    faces, specs, colors = assets.artwork()
    tiles, _ = assets.compose(faces, specs)
    banks, tilemap = assets.allocate_banks(tiles, data["tilemap"], world)
    obj, palette = assets.load_obj_assets(data)
    if world.get('camera_paths') and 'side_opening' in world['camera_paths'][0]:
        blocks, ids = assets.runner_art.compile_sheet(world['sprite_patches'],
                                                      assets.ART/'runner64.png', data['obj_image_path'])
        dictionary, maps = assets.runner_art.sizes(assets.runner_art.pack(blocks, ids))
        print("Runner dictionary", dictionary, "maps", maps, "resident bytes")
    capacity = assets.allocate_portal_tiles(world, banks, tilemap, faces)
    actors = len(obj) // 16
    unique = len(Counter(tuple(obj[i:i + 16]) for i in range(0, len(obj), 16)))
    print("OBJ actors", actors, "tiles", actors * 32, "VRAM bytes", packed(obj), "packed bytes", unique, "unique")
    # Use the same plane allocation, column sharing and packing as make generate.
    assets.write_header(banks, tilemap, colors, obj, palette, faces, world, output=None)
    print("OBJ including shadow", len(obj)*2, "VRAM bytes")
    for i, bank in enumerate(banks):
        print("BG", i, "tiles including blank", len(bank),
              "free", 256 - len(bank) - (capacity + 64 if i == 3 else 0))
    size, emitted = assets.compact_affine_map(tilemap)
    print("BG shared writable tiles", capacity, "bytes", capacity * 64)
    print(f"{size}x{size} physical tilemap uses {len(emitted)} bytes in VRAM")


if __name__ == "__main__":
    report()
