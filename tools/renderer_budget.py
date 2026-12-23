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


def views(world, tilemap):
    for view in world["portal_views"]:
        side = world["sidedefs"][view["surface"]]
        mat = world["materials"][side["material"]]
        width = (mat["u1"] - mat["u0"]) // 8
        height = (mat["v1"] - mat["v0"]) // 8
        start = (view["v"] // 8) * 128 + mat["u0"] // 8
        yield [[tilemap[start + (i * height + y) * 128 + x]
                for y in range(height) for x in range(width)] for i in range(3)]


def compare_dictionaries(world, tiles, tilemap, base, palette):
    """Estimate lossy tile sharing. Never change an opaque jamb or a region label."""
    fixed = set(range(base))
    for view, stations in zip(world["portal_views"], views(world, tilemap)):
        side = world["sidedefs"][view["surface"]]
        mat = world["materials"][side["material"]]
        width = (mat["u1"] - mat["u0"]) // 8
        for station in stations:
            for i, tile in enumerate(station):
                cell = (mat["v0"] // 8 + i // width) * 128 + mat["u0"] // 8 + i % width
                if any(tiles[tilemap[cell]]):
                    fixed.add(tile)
    if len(fixed) == len(tiles):
        return
    # Use palette distance before lighting. Keep the sector and the
    # lava/stone split. Two stone surfaces may still exchange shades.
    def region(color):
        return color >> 4, (color & 15) <= 4

    rgb = [assets.gba_color(c) for c in palette]
    distance = [[sum((((a >> k) & 31) - ((b >> k) & 31)) ** 2 for k in (0, 5, 10))
                 for b in rgb] for a in rgb]
    groups = {}
    for i, tile in enumerate(tiles):
        if i not in fixed:
            groups.setdefault(tuple(map(region, tile)), []).append(i)
    weights = Counter(tilemap)
    # Weighted farthest-first traversal, using real tiles as representatives.
    best = {}
    error = {}
    differences = {}
    for group in groups.values():
        for i in group:
            for j in group:
                differences[i, j] = sum(distance[a & 15][b & 15]
                                        for a, b in zip(tiles[i], tiles[j]))
            best[i] = max(group, key=weights.get)
            error[i] = differences[i, best[i]]
    print("BG total   packed BG + map(B)   changed aperture indices    RGB5 channel RMS")
    for _ in range(len(best) + 1):
        active = sorted(fixed.union(best.values()))
        if len(active) in {len(fixed) + len(groups), 64, 80, 96, 128, 160, len(tiles)}:
            ids = {i: n for n, i in enumerate(active)}
            mapped = [ids[best.get(i, i)] for i in tilemap]
            cost = sum(bg_cost([tiles[i] for i in active], mapped))
            changed = sum(weights[i] * sum(a != b for a, b in zip(tiles[i], tiles[j]))
                          for i, j in best.items())
            total = 64 * sum(weights[i] for i in best)
            rms = (sum(weights[i] * e for i, e in error.items()) / (3 * total)) ** .5
            print(f"{len(active):8}   {cost:18}   {changed:8}/{total:<8}             {rms:.3f}")
        pick = max(error, key=lambda i: weights[i] * error[i])
        if not error[pick]:
            break
        for i in groups[tuple(map(region, tiles[pick]))]:
            if differences[i, pick] < error[i]:
                error[i], best[i] = differences[i, pick], pick


def report():
    data, _ = assets.compile_assets(assets.ASSET_MAP)
    world = assets.compile_map(assets.ROOT / "maps/doorway.json", assets.ASSET_MAP)
    tiles, palette, tilemap, *_ = assets.allocate_grouped_assets(
        *assets.load_source_tiles(), data["tilemap"], data["materials"])
    obj, _ = assets.load_obj_assets(data)
    base = len(tiles)
    original = tilemap.copy()
    print("BG                             tiles   VRAM(B)  packed(B)  map(B)")
    for count in range(1 + len(world["portal_views"])):
        # Prefix costs include compression across material boundaries.
        subset = dict(world, portal_views=world["portal_views"][:count])
        tiles = tiles[:base]
        tilemap = original.copy()
        assets.bake_portal_views(subset, tiles, tilemap)
        name = "base" if not count else f"through surface {subset['portal_views'][-1]['surface']}"
        tex, indices = bg_cost(tiles, tilemap)
        print(f"{name:28} {len(tiles):7} {len(tiles)*64:9} {tex:10} {indices:7}")

    # One fixed map, keyed by (left, center, right) tile triples. All cells
    # with the same triple can share the same physical slot for every eye.
    slots = set()
    unique = [set(), set(), set()]
    for stations in views(world, tilemap):
        slots.update(zip(*stations))
        for pool, station in zip(unique, stations):
            pool.update(station)
        print("Unique tiles per station", [len(set(s)) for s in stations])
    changes = [sum(t[i] != t[j] for t in slots) for i, j in [(0, 1), (1, 2), (0, 2)]]
    print("Base plus one station (L/C/R)", [base + len(u - set(range(base))) for u in unique])
    print("Fixed-slot BG tiles including base", base + len(slots))
    print("Changed slots L-C/C-R/L-R", changes, "transfer bytes", [n * 64 for n in changes])

    compare_dictionaries(world, tiles, tilemap, base, palette)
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
    print("Unassigned BG indices", 256 - len(tiles), "OBJ slots before streaming", 1024 - end // 16)


if __name__ == "__main__":
    report()
