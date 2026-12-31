#!/usr/bin/env python3
"""Compile authored surfaces into banked affine and software textures."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
from collections import Counter, defaultdict

from PIL import Image

try:
    from . import asset_catalog, shop_lighting, shop_planes_art, shop_sky, side_art
    from .shop_walls import shop_columns, emit_panels
    from . import runner_art
    from .compile_map import compile_level, write_outputs
    from .diagnostics import write_diagnostics
    from .portal_views import allocate_portal_tiles
except ImportError:
    import asset_catalog, shop_lighting, shop_planes_art, shop_sky, side_art
    from shop_walls import shop_columns, emit_panels
    import runner_art
    from compile_map import compile_level, write_outputs
    from diagnostics import write_diagnostics
    from portal_views import allocate_portal_tiles

if __package__:
    from . import street_props
else:
    import street_props

ROOT = Path(__file__).resolve().parents[1]
ASSET_MAP = ROOT / "maps/demo-assets.json"
ART = ROOT / "gfx/lava-castle"
PNG = ROOT / "maps/demo.png"
VIEWER_ATLAS = ROOT / "maps/demo-atlas.png"
HEADER = ROOT / "game/generated/demo_assets.gen.hpp"
MAP_WIDTH = MAP_HEIGHT = 128
TILE_SIZE = 8
MAX_TILES = 256
MAX_OBJ_BYTES = 32 * 1024
# Product counts are checked against the actual GBA layout at compile time.
SHOP_HUD_TILES = 68
WALL_TILES = 304
STREAM_TILES = WALL_TILES + 192


def resident_actors(world, tiles):
    """Retain both streamed runner banks, inspection art and all guard poses."""
    # Rise through magazine supply state IDs for runner64, never OBJ pixels.
    # Inspection still needs cover, outside the two writable pose banks.
    patches = world["sprite_patches"]
    if ([p['id'] for p in patches[25:]] !=
            ['cover', 'rise', 'plant', 'tuck', 'raise', 'sight', 'recoil', 'magazine'] or
            any(p['tile_index'] != i*16 or p['width'] != 32 or p['height'] != 32
                for i, p in enumerate(patches)) or len(tiles) != 528*16):
        raise ValueError("unexpected shop runner layout")
    for thing in world["map_things"]:
        state = world["thing_types"][thing["type"]]["spawn_state"]
        seen = set()
        while state not in seen:
            seen.add(state)
            pose = world["sprite_states"][state]
            ids = world["sprite_frames"][pose["frame"]]["patches"]
            if any(i >= 16 and i != 25 for i in ids):
                raise ValueError("inspection actor would read streamed runner or wall tiles")
            state = pose["next"]
    return tiles[:416*16]


def shop_page_layout(plan, wall_tiles=WALL_TILES):
    """Mirror the GBA Pages union member. Game.cpp checks the result against sizeof."""
    gates = max(1, len(plan["holes"]))
    # Compact profiles select tile uploads by view, independently of pageTiles.
    shared = not plan["compact"] and plan["pageTiles"] == 0
    # OAM, counters, wall tiles, three bytes per entrance, sector ID, two jamb fields.
    obj = 128*8 + 12 + wall_tiles*32 + ((3*gates + 2 + 3) & ~3) + 8
    portal = 4 + (0 if shared else 48*64)
    if not plan["compact"]:
        portal += 8*gates + 16  # GraphPage row masks and eye key
    # Two OBJ/depth/palette pages and a single fragment stream.
    return shared, 2*(obj + portal + 161*8 + 161*22) + 192*32


def obj_budget(static_bytes, shop, stream_tiles=STREAM_TILES):
    hud = SHOP_HUD_TILES if shop else 0
    stream = stream_tiles if shop else 2*192
    remaining = MAX_OBJ_BYTES - static_bytes - (stream + hud) * 32
    if remaining < 0:
        raise ValueError(f"OBJ overflow by {-remaining} bytes with {static_bytes} static bytes, "
                         f"{stream} stream tiles and {hud} HUD tiles")
    return remaining // 32


def artwork(manifest=None, art=ART):
    """Extract explicitly named rectangles. The sheet order carries no semantics."""
    manifest = manifest or json.loads((ROOT / "maps/surfaces.json").read_text())
    sheets, surfaces, materials = {}, {}, []
    occupied = set()
    palette = None
    for spec in manifest["faces"]:
        path = art / spec["sheet"]
        if path not in sheets:
            image = Image.open(path)
            if (
                image.mode != "P"
                or image.info.get("transparency") != 0
                or image.getextrema()[1] > 15
                or not image.getpalette()
            ):
                raise ValueError(f"{path}: expected indexed 4bpp artwork with transparent zero")
            colors = image.getpalette()[:48]
            if palette is None:
                palette = colors
            if palette != colors or len(colors) != 48:
                raise ValueError("surface sheets need one shared 16-color palette")
            sheets[path] = image
        src = sheets[path]
        name, kind = spec["id"], spec["kind"]
        x, y, w, h = spec["rect"]
        if (
            not name
            or name in surfaces
            or kind not in ("gate", "floor", "ceiling", "side")
            or any(type(v) is not int for v in (x, y, w, h))
            or x < 0
            or y < 0
            or h != 64
            or w <= 0
            or w > 128
            or w % 8
            or x + w > src.width
            or y + h > src.height
        ):
            raise ValueError(f"{name}: invalid or duplicate surface rectangle")
        face = src.crop((x, y, x + w, y + h))
        if kind in ("gate", "floor"):
            face = face.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
        surfaces[name] = face
        if kind != "gate" and not face.getextrema()[0]:
            raise ValueError(f"{name}: only gates may contain transparent pixels")
        if kind == "side":
            if w != 64:
                raise ValueError("side elevation must be 64 square")
            continue
        u, v = spec["atlas"]
        if (
            type(u) is not int
            or type(v) is not int
            or u < 0
            or u + w > 512
            or u % 8
            or v not in (0, 64, 128)
            or (v == 0) != (kind == "gate")
        ):
            raise ValueError(f"{name}: invalid atlas band")
        cells = {(u + j, v) for j in range(0, w, 8)}
        if cells & occupied:
            raise ValueError(f"{name}: overlapping atlas materials")
        occupied.update(cells)
        materials.append(
            dict(
                name=name,
                x=u,
                y=v,
                width=w,
                height=h,
                properties=[dict(name="lighting", value="ambient" if kind == "gate" else "horizontal")],
            )
        )
    if not materials:
        raise ValueError("empty surface set")
    return surfaces, materials, [tuple(palette[i : i + 3]) for i in range(0, 48, 3)]


def profile_data(manifest, surfaces):
    cfg = manifest["lighting"]
    for key, limit in (
        ("backdropRGB555", 32767),
        ("nearBoost", 31),
        ("horizontalBoost", 31),
        ("farSixteenths", 16),
        ("accentMinimum", 15),
        ("shadowWeight", 16),
    ):
        if type(cfg.get(key)) is not int or not 0 <= cfg[key] <= limit:
            raise ValueError(f"invalid lighting parameter {key}")
    if "doorwayReach" in cfg:
        reach = cfg["doorwayReach"]
        if not isinstance(reach, list) or len(reach) != 2 or any(
                type(r) is not int or not 0 <= r <= 7 for r in reach):
            raise ValueError("doorwayReach needs arch and shutter distances in 0..7")
    if type(cfg.get("fadeDistance")) is not int or cfg["fadeDistance"] not in (4, 8, 16, 32, 64):
        raise ValueError("fade distance must be a power of two in [4,64]")
    levels = cfg["wallLevels"]
    if (
        not 1 <= len(levels) <= 14
        or sorted(set(levels)) != levels
        or any(type(v) is not int or not 0 <= v <= 31 for v in levels)
        or any(type(v) is not int or not 1 <= v <= 15 for v in cfg["accentIndices"])
    ):
        raise ValueError("invalid wall levels or accent indices")
    holes = {}
    for spec in manifest["faces"]:
        face = surfaces[spec["id"]]
        if face.getextrema()[0]:
            continue
        x, y = spec["atlas"]
        left, top, right, bottom = face.point(lambda p: int(p == 0)).getbbox()
        if (
            any(v % 8 for v in (left, top, right, bottom))
            or left == 0
            or right == face.width
            or left + right != face.width
            or top
            or bottom >= face.height
            or face.histogram()[0] != (right - left) * bottom
        ):
            raise ValueError("expected one centered tile-aligned aperture from floor to lintel")
        holes[spec["id"]] = [x + left, x + right, y, y + bottom]
    digest = hashlib.sha256()
    for name, image in sorted(surfaces.items()):
        digest.update(name.encode())
        digest.update(bytes(image.getpalette()[:48]))
        digest.update(image.tobytes())
    # Compare actual texels in sampling orientation, even for different
    # names and opposite sides of a room. Only the small IDs enter the map.
    keys, sides = {}, {}
    for spec in manifest["faces"]:
        if spec["kind"] == "side":
            face = surfaces[spec["id"]]
            sides[spec["id"]] = [
                keys.setdefault(view.tobytes(), len(keys))
                for view in (face, face.transpose(Image.Transpose.FLIP_LEFT_RIGHT))
            ]
    return dict(
        sideKeys=sides,
        artwork=digest.hexdigest(),
        kinds={s["id"]: s["kind"] for s in manifest["faces"]},
        holes=holes,
        lighting=cfg,
    )


def compose(surfaces, materials):
    ids = {bytes(64): 1}
    data = [1] * (MAP_WIDTH * MAP_HEIGHT)
    for mat in materials:
        img = surfaces[mat["name"]]
        for y in range(0, 64, 8):
            for x in range(0, img.width, 8):
                tile = img.crop((x, y, x + 8, y + 8)).tobytes()
                cell = ((mat["y"] + y) // 8) * MAP_WIDTH + (mat["x"] + x) // 8
                data[cell] = ids.setdefault(tile, len(ids) + 1)
    return list(ids), data


def update_asset_map(materials, data, profile, output=ASSET_MAP):
    doc = json.loads((output.parent / "actors.json").read_text())
    doc["render_profile"] = profile
    if any(layer["name"] in ("affine-map", "materials") for layer in doc["layers"]):
        raise ValueError("actors.json must only contain authored layers")
    doc["layers"][:0] = [
        {
            "type": "tilelayer",
            "name": "affine-map",
            "width": MAP_WIDTH,
            "height": MAP_HEIGHT,
            "data": data,
        },
        {"type": "objectgroup", "name": "materials", "objects": materials},
    ]
    output.write_text(json.dumps(doc, indent=2) + "\n")


def material_cells(material: dict[str, object]):
    left = int(material["u0"]) // TILE_SIZE
    top = int(material["v0"]) // TILE_SIZE
    right = int(material["u1"]) // TILE_SIZE
    bottom = int(material["v1"]) // TILE_SIZE
    for tile_y in range(top, bottom):
        for tile_x in range(left, right):
            yield tile_y * MAP_WIDTH + tile_x


def allocate_banks(tiles, tilemap, world):
    banks = [{bytes(64): 0} for _ in range(3)]
    table = [0] * len(tilemap)
    plan = world["render_plan"]
    cycle = plan["lighting"].get("cycle")
    marked = 0
    if cycle is not None:
        if not isinstance(cycle, dict) or set(cycle) != {"material", "rect", "marker", "index", "colors", "tics"}:
            raise ValueError("invalid surface palette cycle")
        rect, index, marker = cycle["rect"], cycle["index"], cycle["marker"]
        colors, times = cycle["colors"], cycle["tics"]
        if (not isinstance(rect, list) or len(rect) != 4 or any(type(v) is not int or v < 0 for v in rect)
                or type(index) is not int or not 16 <= index < 256 or plan["palette"][index >> 4]
                or index >> 4 in [t >> 4 for t in plan["tints"]]
                or type(marker) is not int or not 1 <= marker <= 15
                or not isinstance(colors, list) or not isinstance(times, list)
                or not colors or len(colors) != len(times)
                or any(type(c) is not int or not 0 <= c <= 32767 for c in colors)
                or any(type(t) is not int or t <= 0 for t in times) or sum(times) > 255):
            raise ValueError("invalid or occupied surface palette cycle")
        x, y, w, h = rect
    for mat, tint in zip(world["materials"], plan["tints"]):
        animated = cycle is not None and cycle["material"] == mat["id"]
        if animated and (mat["v0"] or x+w > mat["u1"]-mat["u0"] or y+h > 64):
            raise ValueError("cycle must fit its gate")
        bank = banks[mat["v0"] // 64]
        for cell in material_cells(mat):
            encoded = bytes(tint | c if c else 0 for c in tiles[tilemap[cell] - 1])
            if animated:
                u, v = cell % MAP_WIDTH * 8 - mat["u0"], cell // MAP_WIDTH * 8
                data = bytearray(encoded)
                for i, c in enumerate(data):
                    if c == (tint | marker) and x <= u+i%8 < x+w and y <= v+i//8 < y+h:
                        data[i] = index
                        marked += 1
                encoded = bytes(data)
            table[cell] = bank.setdefault(encoded, len(bank))
        if len(bank) > MAX_TILES:
            raise ValueError(f"{mat['id']} overflows its affine character block")
    if cycle is not None and not marked:
        raise ValueError("surface palette cycle has no marked pixels")
    return [list(bank) for bank in banks], table


def write_png(tiles, palette):
    columns = 32
    rows = (len(tiles) + columns - 1) // columns
    image = Image.new("P", (columns * 8, rows * 8))
    image.putpalette(bytes(c for rgb in palette for c in rgb) + bytes(720))
    for i, tile in enumerate(tiles):
        image.paste(Image.frombytes("P", (8, 8), tile), (i % columns * 8, i // columns * 8))
    image.save(PNG, transparency=0, compress_level=9)
    PNG.with_suffix('.pal').write_bytes(bytes(image.getpalette()))
    path = PNG.with_suffix(".tsj")
    doc = dict(type="tileset", version="1.10", tiledversion="1.11.2", name=PNG.stem,
               tilewidth=TILE_SIZE, tileheight=TILE_SIZE, tilecount=columns * rows,
               columns=columns, image=PNG.name, imagewidth=image.width, imageheight=image.height)
    path.write_text(json.dumps(doc, indent=2) + "\n")


def write_viewer_atlas(
    tilemap: list[int],
    source_tiles: list[list[int]],
    palette: list[tuple[int, int, int]],
    surfaces,
    world,
) -> None:
    width = MAP_WIDTH * TILE_SIZE
    pixels = [0] * (width * MAP_HEIGHT * TILE_SIZE)
    for cell, gid in enumerate(tilemap):
        tile = source_tiles[gid - 1]
        tile_x = cell % MAP_WIDTH * TILE_SIZE
        tile_y = cell // MAP_WIDTH * TILE_SIZE
        for row in range(TILE_SIZE):
            destination = (tile_y + row) * width + tile_x
            source = row * TILE_SIZE
            pixels[destination:destination + TILE_SIZE] = \
                tile[source:source + TILE_SIZE]
    image = Image.new("P", (width, MAP_HEIGHT * TILE_SIZE))
    image.putpalette([
        component
        for color in palette
        for component in color
    ] + [0] * (768 - len(palette)*3))
    image.putdata(pixels)
    image.info["transparency"] = 0
    # The viewer has the full 1024-square atlas. Keep elevations outside
    # the 512-square hardware map and address them by compiled room.
    for room in world["render_plan"]["rooms"]:
        for name, uv in zip(room["walls"], room["sideUV"]):
            image.paste(surfaces[name], tuple(uv))
    image.save(VIEWER_ATLAS, optimize=False, compress_level=9)



def emit_array(name: str, ctype: str, values: list[int]) -> list[str]:
    lines = [f"inline constexpr {ctype} {name}[] = {{"]
    for offset in range(0, len(values), 32):
        lines.append("    " + ", ".join(str(value) for value in values[offset:offset + 32]) + ",")
    lines.append("};")
    return lines


def gba_color(rgb: tuple[int, int, int]) -> int:
    r, g, b = (component >> 3 for component in rgb)
    return r | (g << 5) | (b << 10)


def shade_color(color: int, light_level: int) -> int:
    channels = [(color >> shift) & 31 for shift in (0, 5, 10)]
    shaded = [(channel * light_level + 15) // 31 for channel in channels]
    return shaded[0] | (shaded[1] << 5) | (shaded[2] << 10)


def load_obj_assets(
    asset_data: dict[str, object],
) -> tuple[list[int], list[int]]:
    source = Image.open(Path(asset_data["obj_image_path"]))
    if source.mode != "P":
        raise ValueError("OBJ source must be an indexed PNG")
    if source.info.get("transparency") != 0:
        raise ValueError("OBJ palette index 0 must be transparent")
    pixels = list(source.get_flattened_data())
    if pixels and max(pixels) > 15:
        raise ValueError("OBJ source may use only palette indices 0 through 15")
    source_palette = source.getpalette()
    if source_palette is None:
        raise ValueError("OBJ source has no palette")

    packed: list[int] = []
    for patch in asset_data["sprite_patches"]:
        expected_offset = int(patch["tile_index"]) * 32
        if len(packed) != expected_offset:
            raise ValueError("OBJ patch tile indices are not contiguous")
        left, top = int(patch["x"]), int(patch["y"])
        width, height = int(patch["width"]), int(patch["height"])
        for tile_y in range(0, height, TILE_SIZE):
            for tile_x in range(0, width, TILE_SIZE):
                for row in range(TILE_SIZE):
                    y = top + tile_y + row
                    for column in range(0, TILE_SIZE, 2):
                        x = left + tile_x + column
                        low = source.getpixel((x, y))
                        high = source.getpixel((x + 1, y))
                        packed.append(low | (high << 4))
    if len(packed) > MAX_OBJ_BYTES:
        raise ValueError("OBJ patches exceed 32 KiB")
    if len(packed) & 1:
        raise ValueError("OBJ tile data must contain whole halfwords")
    words = [packed[i] | (packed[i + 1] << 8)
             for i in range(0, len(packed), 2)]

    source_colors = [
        gba_color(tuple(source_palette[index * 3:index * 3 + 3]))
        for index in range(16)
    ]
    obj_palette = [
        0 if index == 0 else shade_color(source_colors[index], (bank * 31 + 7) // 15)
        for bank in range(16)
        for index in range(16)
    ]
    return words, obj_palette


def pack_vram(words: list[int]) -> list[int]:
    """Halfword commands. A repeat, a short backwards copy or a literal span."""
    seen = defaultdict(list)
    stream = []
    literals = []

    def flush():
        if literals:
            stream.append(len(literals))
            stream.extend(literals)
            literals.clear()

    i = 0
    while i < len(words):
        n = 1
        while i + n < len(words) and words[i + n] == words[i] and n < 16383:
            n += 1
        length = 1
        if n >= 3:
            length = n
            flush()
            stream.extend((0x4000 | n, words[i]))
        else:
            key = tuple(words[i:i + 3])
            for j in reversed(seen[key]):
                if i - j > 1024:
                    break
                m = 3
                while m < 34 and i + m < len(words) and words[j + m] == words[i + m]:
                    m += 1
                if m > length:
                    length, distance = m, i - j
                if length == 34:
                    break
            if length > 1:
                flush()
                stream.append(0x8000 | ((length - 3) << 10) | (distance - 1))
            else:
                literals.append(words[i])
                if len(literals) == 16383:
                    flush()
        for j in range(i, min(i + length, len(words) - 2)):
            seen[tuple(words[j:j + 3])].append(j)
        i += length
    flush()
    return stream


def halfwords(data: list[int]) -> list[int]:
    assert len(data) % 2 == 0
    return [a | b << 8 for a, b in zip(data[::2], data[1::2])]


def compact_affine_map(tilemap: list[int]) -> tuple[int, list[int]]:
    """Keep UV coordinates fixed. Crop only transparent outer atlas cells."""
    if len(tilemap) != MAP_WIDTH * MAP_HEIGHT:
        raise ValueError("expected the full authored atlas")
    for i, tile in enumerate(tilemap):
        if tile and (i % MAP_WIDTH >= 64 or i // MAP_WIDTH >= 64):
            return MAP_WIDTH, tilemap
    return 64, [tilemap[y * MAP_WIDTH + x] for y in range(64) for x in range(64)]


def software_textures(surfaces, world, remap):
    # The OBJ rasterizer traverses an elevation vertically. Store columns
    # consecutively, with the right-hand U axis reversed at build time.
    plan = world["render_plan"]
    pixels, bounds = bytearray(plan["sideBytes"]), []
    for i, room in enumerate(plan["rooms"]):
        z, y = (room["start"], room["end"]), (room["low"],room["high"])
        # Q8 authored coordinates become Q12. Normalize the full
        # extent to one unsigned 32-bit turn for the 64x64 sampler.
        dz, dy = max(z) - min(z), max(y) - min(y)
        bounds += [min(z) * 16, max(y) * 16, (2**28 + dz//2) // dz,
                   (2**28 + dy//2) // dy, dy * 16]
        for side, name in enumerate(room["walls"]):
            face = surfaces[name]
            if side:
                face = face.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
            column_data = face.transpose(Image.Transpose.TRANSPOSE).tobytes()
            slot = plan["elevations"][i][side]
            start, shift = (slot // 2) * 4096, 4 * (slot % 2)
            if i in plan["joined"]:
                base = 16 * plan["joined"].index(i)
                column_data = bytes(c | (remap[base + c] << 4) for c in column_data)
            for j, color in enumerate(column_data, start):
                pixels[j] |= color << shift
    return pixels, bounds


def joined_palette(palette, surfaces, world):
    """Fit one OBJ palette to the paired elevations and their common jamb."""
    plan = world["render_plan"]
    if not plan["joined"]:
        return [0]*16, [0]*32, (0,0,0)
    weights = Counter()
    for i, rank in enumerate(plan["joined"]):
        room = plan["rooms"][rank]
        names = room["walls"]
        if not i:
            names = [world["materials"][room["gate"]]["id"], *names]
        for name in names:
            weights.update((i,c) for c in surfaces[name].tobytes() if c)
    first, second = plan["joined"]
    peak = plan["palette"][plan["gateBase"]+first]
    far, spill = plan["palette"][1+first], plan["palette"][1+second]

    def target(room, index):
        color = shade_color(palette[index], spill if room else far)
        return tuple((color >> shift) & 31 for shift in (0, 5, 10))

    colors = {key: target(*key) for key in weights}

    def fit(group):
        total = sum(weights[k] for k in group)
        center = tuple((sum(colors[k][j] * weights[k] for k in group) + total // 2) // total
                       for j in range(3))
        error = sum(weights[k] * sum((a - b)**2 for a, b in zip(colors[k], center))
                    for k in group)
        return error, center

    groups = [[k] for k in sorted(weights)]
    while len(groups) > 15:
        errors = [fit(group)[0] for group in groups]
        _, i, j = min((fit(a + b)[0] - errors[i] - errors[j], i, j)
                      for i, a in enumerate(groups) for j, b in enumerate(groups) if i < j)
        groups[i].extend(groups.pop(j))
    bank, remap = [0] * 16, [0] * 32
    for slot, group in enumerate(groups, 1):
        _, (r, g, b) = fit(group)
        bank[slot] = r | (g << 5) | (b << 10)
        for room, index in group:
            remap[16 * room + index] = slot
    return bank, remap, (peak, far, spill)


def append_shadow(obj_tiles):
    # Center the ellipse between samples. A hardware OBJ can stretch
    # each diameter up to twice its native size without cutting it off.
    for width in (16, 32, 64):
        height = width // 2
        for ty in range(0, height, 8):
            for tx in range(0, width, 8):
                for y in range(ty, ty + 8):
                    for x in (tx, tx + 4):
                        obj_tiles.append(sum(1 << (4 * k) for k in range(4)
                            if (2 * (x + k) + 1 - width)**2 +
                               4 * (2 * y + 1 - height)**2 <= width**2))


def profile_header(world):
    plan = world["render_plan"]
    cfg = plan["lighting"]
    rooms = plan["rooms"]
    lines = ["#pragma once", "#include <cstdint>", "namespace generated::profile {"]

    def emit(key, value):
        lines.append(f"inline constexpr int {key} = {value};")

    for key in (
        "backdropRGB555",
        "nearBoost",
        "farSixteenths",
        "horizontalBoost",
        "fadeDistance",
        "shadowWeight",
    ):
        emit(key, cfg[key])
    lines.append(f"inline constexpr uint32_t hash = {world['profile_hash']}u;")
    emit("actorBase", 1 + len(cfg["wallLevels"]))
    for key in ("texelShift", "gateBase", "trimV", "textureBytes", "bandLow", "bandHigh"):
        emit(key, plan[key])
    emit("rooms", len(rooms))
    emit("gates", len(plan["holes"]))
    emit("compact", int(plan["compact"]))
    emit("forks", int(any(len(e) > 1 for e in plan["visibility"]["exits"])))
    emit("graphNested", int(not plan["compact"] and plan["visibility"]["maxDepth"] == 4))
    emit("dynamicBanks", plan["dynamicBanks"])
    lines += emit_array("gateSlots", "uint8_t", plan["gateSlots"])
    lines += [
        "constexpr unsigned gateSlot(unsigned room) {",
        "    return compact ? room : gateSlots[room];",
        "}",
        'static_assert(dynamicBanks <= 4 && rooms <= 16, "published frame fields");',
    ]
    emit("packedFlats", int(plan["packedFlats"]))
    emit("firstZ", rooms[0]["start"])
    emit("lastZ", max(room["end"] for room in rooms))
    emit("vistaStart", min([v["v"] for v in world["portal_views"]] + [plan["trimV"]]))
    lines += emit_array("paletteLevels", "uint8_t", plan["palette"])
    lines += emit_array("endLines", "uint16_t", [r["endLine"] for r in rooms])
    lines += emit_array("ends", "int32_t", [r["end"] for r in rooms])
    lines += [
        "struct Copy { unsigned offset, u, v, width, transpose, reverse, block; };",
        f"inline constexpr int copyCount = {len(plan['copies'])};",
        "inline constexpr Copy copies[copyCount ? copyCount : 1] = {",
    ]
    for item in plan["copies"]:
        values = [item[k] for k in ("offset", "u", "v", "width", "transpose", "reverse", "block")]
        lines.append("    {" + ", ".join(str(int(v)) for v in values) + "},")
    lines += [
        "};",
        "struct Layout {",
        "    int left, right, top, bottom;",
        "    constexpr int width() const { return right - left; }",
        "    constexpr int height() const { return bottom - top; }",
        "    constexpr int tiles() const { return width() * height() / 64; }",
        "};",
    ]

    def rect(bounds):
        return "{" + ", ".join(map(str, bounds)) + "}"

    lines.append("inline constexpr Layout apertures[gates ? gates : 1] = {")
    lines += ["    " + rect(bounds) + "," for bounds in plan["holes"]]
    lines.append("};")
    for name, bounds in plan["layouts"].items():
        lines.append(f"inline constexpr Layout {name}{rect(bounds)};")
    for key, value in plan["portal"].items():
        emit(key, value)
    lines.append("inline constexpr uint8_t elevations[][2] = {")
    lines += ["    " + rect(pair) + "," for pair in plan["elevations"]]
    lines.append("};")
    emit("streamSlots", plan.get("streamSlots", 0))
    # Each source is a tilemap cell in one immutable affine block.
    lines.append("struct FaceSource { uint16_t slot, inverseWidth, cells[3]; };")
    lines.append("inline constexpr FaceSource sources[rooms] = {")
    for room in rooms:
        if "slot" in room:
            mats = [world["materials"][room[k]] for k in ("gate", "floor", "ceiling")]
            cells = [mat["v0"] // 8 * 64 + mat["u0"] // 8 for mat in mats]
            lines.append("    {" + str(room["slot"]) + ", " + str((65535 // room["width"]) + 1) + ", " + rect(cells) + "},")
        else:
            lines.append("    {},")
    lines.append("};")
    lines += route_header(world)
    lines += graph_header(world)
    lines.append("} // namespace generated::profile")
    return "\n".join(lines) + "\n"


def graph_header(world):
    plan = world["render_plan"]
    views = {v["edge"]: v for v in world["portal_views"] if "edge" in v}
    lines = [
        f"inline constexpr int pageTiles = {plan.get('pageTiles', 0)};",
        "struct Page { Layout area; unsigned base; };",
        "inline constexpr Page pages[gates ? gates : 1] = {",
    ]
    for i in range(len(world["openings"])):
        v = views.get(i)
        if v:
            lines.append("    {{" + ", ".join(map(str, v["layout"])) + "}, " + str(v["base"]) + "},")
        else:
            lines.append("    {},")
    lines += ["};",
              "struct Chamber { int bottom, top, width, cache, high, invHeight, wall, flat, ratio, rearBottom, rearTop, rearRatio; };",
              "inline constexpr Chamber chambers[rooms] = {"]
    for room in plan["rooms"]:
        if views and "cache" in room:
            data = [room["bottom"], room["top"], room["width"], room["cache"], room["high"],
                    (1 << 24) // (room["high"] - room["low"]), room["wallTint"], room["flatTint"],
                    (64 << 16) // (world["vertices"][room["top"]]["y"] -
                                   world["vertices"][room["bottom"]]["y"]),
                    room["rearBottom"], room["rearTop"],
                    (64 << 16) // (world["vertices"][room["rearTop"]]["y"] -
                                   world["vertices"][room["rearBottom"]]["y"])]
            lines.append("    {" + ", ".join(map(str, data)) + "},")
        else:
            lines.append("    {},")
    return lines + ["};"]


def route_header(world):
    graph = world["render_plan"]["visibility"]
    routes = graph["routes"]
    gate_by_line = [65535] * len(world["linedefs"])
    for i, gate in enumerate(world["openings"]):
        gate_by_line[gate["linedef"]] = i
    lines = emit_array("gateByLine", "uint16_t", gate_by_line)
    lines += emit_array("exitCounts", "uint8_t", [len(row) for row in graph["exits"]])
    lines += [
        "struct Route { uint8_t root, destination, depth, path[3]; };",
        f"inline constexpr int routeCount = {len(routes)};",
        "inline constexpr Route routes[routeCount ? routeCount : 1] = {",
    ]
    for route in routes:
        path = route["path"]
        edges = ", ".join(map(str, path))
        lines.append(f"    {{{route['root']}, {route['destination']}, {len(path)}, {{{edges}}}}},")
    return lines + ["};"]


def shop_planes(banks, tilemap, colors, world, *, detail=False):
    """One tile ID selects all three distances through BG2's character block."""
    # All three blocks already occupy their full 16 KiB in VRAM. Keep
    # authored tiles in place and only allocate unused slots in common.
    first = max(map(len, banks[:3]))
    plan = world["render_plan"]
    rgb = [gba_color(c) for c in colors]
    def color(index):
        level = plan["palette"][index >> 4]
        return tuple((((rgb[index & 15] >> shift) & 31)*level+15)//31 for shift in (0,5,10))
    ramp = {16*b+i:color(16*b+i) for b,level in enumerate(plan["palette"])
            if level and not plan["gateBase"] <= b < plan["gateBase"]+plan["dynamicBanks"]
            for i in range(1,16)}
    if not ramp:
        raise ValueError("no static palette for shop planes")
    if plan["palette"][7] or plan["lighting"]["cycle"]["index"] != 127:
        raise ValueError("plane ink ramp overlaps a material or animation")
    ramp.update({112+i: rgb for i,rgb in enumerate(shop_planes_art.PALETTE) if 0 < i < 15})
    slots = {}
    panel = None
    if "sales" in world:
        with Image.open("gfx/lava-castle/scenery/second-roof.png") as src:
            if src.size!=(16,16) or src.mode!="P" or min(src.tobytes())<1 or max(src.tobytes())>14:
                raise ValueError("invalid second floor roof")
            panel = src.tobytes()
    for x, y, col, group in shop_planes_art.tiles(ramp, detail, panel):
        index = slots.setdefault(group, first + len(slots))
        # Preserve the shop paving, reflections and ceiling phase after
        # the 30-unit rebase, using the same tiles in all three banks.
        if "sales" in world:
            y = (y-6) % 24
        dest = (40+y)*64+col*32+x
        if tilemap[dest]:
            raise ValueError("shop affine floor overlaps the atlas")
        tilemap[dest] = index
    if first+len(slots)>MAX_TILES:
        raise ValueError("filtered shop planes exceed common tile slots")
    shop_sky.install(banks, tilemap, first)
    if detail:
        shop_planes_art.near_floor(banks[1], tilemap, first)
    for b in range(3):
        banks[b].extend([bytes(64)]*(first-len(banks[b])))
        banks[b].extend(group[b] for group in slots)


def write_header(banks, tilemap, colors, obj_tiles, obj_palette, surfaces, world, output=HEADER, *, spectrum=True, longplay=None):
    wall_tiles = WALL_TILES if spectrum else 192
    stream_tiles = wall_tiles + 192
    plan = world["render_plan"]
    cfg = plan["lighting"]
    map_size, tilemap = compact_affine_map(tilemap)
    if map_size != 64:
        raise ValueError("physical affine tilemap must fit 64 by 64 cells")
    shop = world.get("camera_paths") and "side_opening" in world["camera_paths"][0]
    if shop:
        first_plane = max(map(len, banks[:3]))
        shop_planes(banks, tilemap, colors, world, detail=not longplay)
    tiles = [t for bank in banks[:3] for t in bank + [bytes(64)] * (256 - len(bank))] + banks[-1]
    tile_bytes = list(b"".join(tiles))
    palette = [gba_color(rgb) for rgb in colors]
    joined, remap, levels = joined_palette(palette, surfaces, world)
    software, bounds = software_textures(surfaces, world, remap)
    lines = [
        "#pragma once",
        "#include <cstdint>",
        "namespace generated::assets {",
        f"inline constexpr uint32_t profileHash = {world['profile_hash']}u;",
        f"inline constexpr unsigned affineMapSize = {map_size};",
        f"inline constexpr unsigned softwareBytes = {len(software)};",
    ]
    if shop:
        lines += emit_array("shopPalette", "uint16_t", shop_lighting.pack(shop_planes_art.PALETTE))
        lines += emit_array("skyPalette", "uint16_t", shop_lighting.pack(shop_sky.PALETTE))
        lines.append("namespace walls {")
        if "sales" in world:
            from tools.reduction import pack_columns
            root = Path("gfx/lava-castle/scenery")
            with Image.open(root / "middle-wall.png") as crt, Image.open(root / "middle-tarp.png") as tarp:
                if (crt.mode != "P" or crt.size != (64,64) or not 1 <= min(crt.tobytes()) <= max(crt.tobytes()) <= 15
                        or tarp.mode != "P" or tarp.size != (64,16) or max(tarp.tobytes()) > 15):
                    raise ValueError("invalid Middle Hall artwork")
                wall = [crt.tobytes()[i::64] for i in range(64)]
                cloth = [tarp.tobytes()[i::64] for i in range(64)]
                heights = [len(c.rstrip(bytes(1))) for c in cloth]
                if any(not h or 0 in c[:h] for c,h in zip(cloth,heights)):
                    raise ValueError("invalid fabric hem")
                for title in ("wall","shutter"):
                    with Image.open(root / f"second-{title}.png") as surface:
                        if (surface.mode!="P" or surface.size!=(64,64) or
                                not 1<=min(surface.tobytes())<=max(surface.tobytes())<=15):
                            raise ValueError("invalid second shop panel")
                        if not longplay or title=="wall":
                            wall.extend(surface.tobytes()[i::64] for i in range(64))
                for title in (("neon", "fence", "market") if longplay else ("neon", "fence", "crt", "market")):
                    with Image.open(root / f"route-{title}.png") as panel:
                        if panel.mode!="P" or panel.size!=(64,64) or not 1<=min(panel.tobytes())<=max(panel.tobytes())<=15:
                            raise ValueError("invalid approach artwork")
                        wall.extend(panel.tobytes()[i::64] for i in range(64))
                packed = pack_columns(wall,64)
                if longplay:
                    # Hem heights still clip the transparent tail of each
                    # strip. Preserve every nibble including the zero fill.
                    packed += bytes(a | b << 4 for left,right in zip(cloth[::2],cloth[1::2])
                                    for a,b in zip(left,right))
                lines += emit_array("hallInk", "uint8_t", packed)
                lines += emit_array("hem", "uint8_t", heights)
                if not longplay:
                    lines += emit_array("tarpInk", "uint8_t", list(b"".join(cloth)))
        lines += emit_array("coverInk", "uint8_t", side_art.cover_ink(bool(longplay)))
        lines += emit_array("counterTop", "uint8_t", side_art.counter_top(bool(longplay)))
        for material in ("delivery", "ice"):
            if any(b.get("cover") == material for b in world.get("market", ())):
                lines += emit_array(material+"Ink", "uint8_t", side_art.box_ink(bool(longplay), material))
                lines += emit_array(material+"Top", "uint8_t", side_art.counter_top(bool(longplay), material+"-top"))
        if not longplay:
            faces = asset_catalog.read_cover(asset_catalog.catalog())
            for style in ("case", "rack"):
                # Match the continuous front/return U domain of Hall displays.
                source = faces[style]
                side = source.crop((64, 0, 88, 20)).resize((32, 20), Image.Resampling.NEAREST)
                sheet = Image.new("P", (96, 20))
                sheet.paste(source)
                sheet.paste(side, (64, 0))
                sheet = sheet.resize((96, 64), Image.Resampling.NEAREST)
                lines += emit_array(style+"Ink", "uint8_t", list(sheet.transpose(Image.Transpose.TRANSPOSE).tobytes()))
            for name in ("header", "cafe", "court", "canopy", "balcony"):
                columns = list(faces[name].transpose(Image.Transpose.TRANSPOSE).tobytes())
                if name in ("canopy", "balcony"):
                    # A full-thickness folded return and a shadowed soffit.
                    # The two end bands continue the baked lip around the corner.
                    fabric = name == "canopy"
                    depth = 24 if fabric else 16
                    width = 64 if fabric else 96
                    if fabric:
                        # Trim the outer canvas panels, keeping the fish at full scale.
                        columns = columns[16*24:-16*24]
                    for z in range(depth):
                        for y in range(24):
                            edge = columns[y+24*(2 if z < 3 else 6)]
                            columns.append(max(1, edge-1) if z < 3 or y >= 19 else
                                           (8 if fabric else 3) if z < depth-3 else 1)
                    for x in range(width):
                        for z in range(depth):
                            beam = x < 4 or x >= width-4 or width//2-2 <= x < width//2+2
                            columns.append(1 if beam or z >= depth-3 else
                                           (9 if fabric else 4) if z < 3 else 2)
                lines += emit_array(name+"Accent", "uint8_t", columns)
        if longplay:
            from tools import reduction
            faces = asset_catalog.read_cover(asset_catalog.catalog())
            for style in ("case", "rack"):
                source = faces[style].resize((48,32), Image.Resampling.NEAREST)
                pixels = source.tobytes()
                packed = reduction.pack_columns([pixels[x::48] for x in range(48)],32)
                lines += emit_array(style+"Ink", "uint8_t", packed)
            pixels = faces["stockwall"].tobytes()
            lines += emit_array("salesInk","uint8_t",reduction.pack_columns(
                [pixels[x::64] for x in range(64)],64))
            sign = faces["header"]
            lines += emit_array("signBits", "uint16_t", [
                sum((sign.getpixel((x, y)) == 12) << y for y in range(16)) for x in range(64)])
            lines += longplay(palette, world, tile_bytes, tilemap, first_plane)
            lines.append("}")
        else:
            if spectrum:
                for prefix, name in (("", "condenser"), ("sign-", "lightbox")):
                    # Front, return and underside in column-major order.
                    faces = []
                    width, depth = 32, 16
                    for face, w, h in (("front",width,24), ("side",depth,24), ("bottom",width,depth)):
                        pixels = side_art.material(prefix+face, (w, h), 15)
                        for x in range(w):
                            faces.extend(pixels[x::w])
                    lines += emit_array(name, "uint8_t", faces)
            ids, columns, bases, panels, ink = shop_columns(palette, world)
            lines.append(f"inline constexpr unsigned bytes = {len(columns)};")
            for name, base in bases.items():
                lines.append(f"inline constexpr unsigned {name} = {base};")
            for name, values in ids.items():
                lines += emit_array(name, "uint8_t", values)
            for name, values in panels.items():
                lines += emit_panels(name, values)
            lines += ["#ifdef SYS_GBA", '__attribute__((section(".ewram")))', "#endif"]
            lines += emit_array("facadeInk", "uint8_t", ink)
            if __package__:
                from . import market_art, street_art
            else:
                import market_art, street_art
            for name, art in (("market", market_art), ("street", street_art)):
                if name not in world:
                    continue
                extra, _, _, facades, pool = shop_columns(palette, world, art, name)
                lines.append(f"namespace {name} {{")
                lines += emit_array("zone", "uint8_t", extra["zone"])
                for name, values in facades.items():
                    lines += emit_panels(name, values)
                lines += emit_array("facadeInk", "uint8_t", pool)
                lines.append("}")
            lines.append("}")
            count = sum(map(len, ids.values()))
            print(f"Wall columns logical={count} bytes={len(columns)} "
                  f"ids={count} facadeInk={len(ink)} EWRAM={len(columns)+len(ink)}")
    cycle = cfg.get("cycle")
    colors = [c for c, t in zip(cycle["colors"], cycle["tics"]) for _ in range(t)] if cycle else [0]
    lines.append(f"inline constexpr unsigned cycleIndex = {cycle['index'] if cycle else 0};")
    lines += emit_array("cycleColors", "uint16_t", colors)
    lines += emit_array("wallBounds", "int32_t", bounds)
    lines += emit_array("tiles", "uint8_t", tile_bytes)
    lines += emit_array("tilemap", "uint8_t", tilemap)
    lines += emit_array("palette", "uint16_t", palette)
    if shop and spectrum:
        obj_tiles[:] = resident_actors(world, obj_tiles)
    lines.append(f"inline constexpr unsigned shopWallTiles = {wall_tiles if shop else 192};")
    lines.append(f"inline constexpr unsigned shadowTile = {len(obj_tiles) // 16};")
    append_shadow(obj_tiles)
    free_tiles = obj_budget(len(obj_tiles) * 2, shop, stream_tiles)
    if shop:
        shared, page_bytes = shop_page_layout(plan, wall_tiles)
        if shared:
            lines.append("#define SHOP_SHARED_RAYS 1")
        lines += [f"inline constexpr unsigned shopPageBytes = {page_bytes};",
                  f"inline constexpr unsigned shopHudTiles = {SHOP_HUD_TILES};",
                  f"inline constexpr unsigned streamTiles = {stream_tiles};"]
    lines += emit_array("objTiles", "uint16_t", obj_tiles)
    # Bank zero is for joined strips. Partition the rest at compile time.
    actors = obj_palette.copy()
    base = 1 + len(cfg["wallLevels"])
    for bank in range(base, 16):
        source = (bank - base + 1) * 16 // (16 - base) - 1
        obj_palette[bank * 16 : (bank + 1) * 16] = actors[source * 16 : (source + 1) * 16]
        # Preserve the authored highlights at the darkest end of the ramp.
        for index in cfg["accentIndices"]:
            obj_palette[bank * 16 + index] = actors[max(cfg["accentMinimum"], source) * 16 + index]
    wall_banks = [
        min(range(1, base), key=lambda i: abs(cfg["wallLevels"][i - 1] - level)) for level in range(32)
    ]
    lines += emit_array("wallBanks", "uint8_t", wall_banks)
    for i, level in enumerate(cfg["wallLevels"], 1):
        obj_palette[i * 16 : i * 16 + 16] = [
            shade_color(c, level) if j else 0 for j, c in enumerate(palette)
        ]
    # Reserve bank zero for joined strips.
    obj_palette[:16] = joined
    lines += emit_array("joinedLevels", "uint8_t", levels)
    lines += emit_array("jambIndices", "uint8_t", remap[:16])
    # A single initialized aggregate can share its storage with runtime
    # pages on multiboot without retaining copies of individual streams.
    lines.append("struct BootGraphics {")
    packed = {}
    def stream(name, data):
        words = pack_vram(data)
        packed[name] = 2 * len(words)
        array = emit_array(name, "uint16_t", words)
        array[0] = f"    uint16_t {name}[{len(words)}] = {{"
        lines.extend(array)

    # Pack each character block independently for boot extraction.
    for i in range(4):
        block = tile_bytes[16384 * i : 16384 * (i + 1)]
        stream(f"packedBG{i}", halfwords(block))
    for name, data in (
        ("packedMap", halfwords(tilemap)),
        ("packedObj", obj_tiles),
        ("packedSoftware", halfwords(software)),
    ):
        if not longplay or name != "packedSoftware":
            stream(name, data)
    if shop and not longplay:
        stream("packedColumns", halfwords(columns))
    lines.append("};")
    if shop:
        total = sum(packed.values())
        lines.append(f"static_assert(sizeof(BootGraphics) == {total});")
        print("Boot streams (bytes)", " ".join(f"{k}={v}" for k,v in packed.items()))
        if longplay:
            page_bytes += 2 * 6924  # Two affine frames also displace boot streams.
        charged = max((total+3) & ~3, page_bytes)
        print(f"Shared EWRAM boot={total} live={page_bytes} "
              f"charged={charged} bootSpare={max(0, page_bytes-total)} "
              f"spill={charged-page_bytes}")
        print(f"OBJ tiles static={len(obj_tiles)//16} streams={stream_tiles} "
              f"HUD={SHOP_HUD_TILES} free={free_tiles}")
        print(f"BG common IDs authored={first_plane} planes={len(banks[0])-first_plane} "
              f"free={MAX_TILES-len(banks[0])} CPU texture bytes={plan['textureBytes']}")
    lines.append("#ifndef SYS_GBA")
    lines.append("inline constexpr BootGraphics boot{};")
    lines.append("#endif")
    if shop:
        lines += shop_lighting.Field(world).emit(emit_array, spectrum=spectrum)
        # Gameplay owns banks 10..15 only while the folded backdrop is active.
        if base != 11:
            raise ValueError("Doorway needs ten wall and five actor banks")
        play = shop_lighting.pack(shop_lighting.PALETTE)
        # Lift the two distant banks so guards remain visible in the dim aisles.
        for source in (8, 9, 10, 12, 14):
            # Separate the jacket outline from midtones under the aisle lights.
            # Keep the same palette selectors, damage ramps and sprite pixels.
            bank = actors[16*source:16*(source+1)]
            bank[1] = (1 | 2 << 10)
            for i in (4, 5, 6, 10):
                color = bank[i]
                bank[i] = sum(min(31, ((color >> shift) & 31) + gain) << shift
                              for shift, gain in ((0, 1), (5, 2), (10, 2)))
            play += bank
        lines += emit_array("roomPalette", "uint16_t", play)
    lines += emit_array("objPalette", "uint16_t", obj_palette)
    lines.append("static_assert(sizeof(objTiles) <= 32 * 1024);")
    lines.append("static_assert(sizeof(objPalette) == 256 * sizeof(uint16_t));")
    lines.append("}")
    if output is None:  # Read-only budget report
        return
    output.with_name("profile.gen.hpp").write_text(profile_header(world))
    output.write_text("\n".join(lines) + "\n")


def generate(map_path, asset_map, art, *, profile='cartridge', out=None):
    """Bake one authored profile into this build's fixed C++ binding."""
    manifest = json.loads((asset_map.parent / "surfaces.json").read_text())
    surfaces, materials, palette = artwork(manifest, art)
    tiles, data = compose(surfaces, materials)
    canonical = profile == "cartridge"
    if canonical:
        update_asset_map(materials, data, profile_data(manifest, surfaces), asset_map)
        write_png(tiles, palette)
        out = HEADER.parent
    elif profile not in ("exposure", "multiboot") or out is None:
        raise ValueError("alternate profiles require a private output directory")
    out.mkdir(parents=True, exist_ok=True)
    world, assets = compile_level(map_path, asset_map)
    data = assets["tilemap"]
    if canonical:
        write_viewer_atlas(data, tiles, palette, surfaces, world)
    banks, table = allocate_banks(tiles, data, world)
    allocate_portal_tiles(world, banks, table, surfaces)
    compact = profile == "multiboot"
    pack_walls = None
    shop = world.get("camera_paths") and "side_opening" in world["camera_paths"][0]
    if compact:
        # Keep the NumPy dependency local to the reduced bank.
        from . import longplay, runner_longplay
        pack_walls = longplay.walls
        runner = runner_longplay.build(patches=world["sprite_patches"])
    elif shop:
        runner = runner_art.compile_art(world["sprite_patches"], art / "armory.png",
                                        assets["obj_image_path"])
    if shop:
        runner_art.emit(runner, out / "runner_art.gen.hpp")
    write_header(banks, table, palette, *load_obj_assets(assets), surfaces, world,
                 out / "demo_assets.gen.hpp", spectrum=canonical, longplay=pack_walls)
    if not canonical:
        return
    if shop:
        street_props.emit(out / "streetlife.gen.hpp")
    write_outputs(
        world,
        "doorway",
        out / "doorway.json",
        out / "doorway_map.gen.hpp",
        out / "doorway.analysis.json",
    )
    write_diagnostics(ROOT)


if __name__ == "__main__":
    generate(ROOT / "maps/doorway.json", ASSET_MAP, ART)
