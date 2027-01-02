"""Multiboot policy for decorative art. Gameplay poses use a separate encoder."""
from collections import Counter
from PIL import Image

from . import asset_catalog as assets
from .shop_lighting import PALETTE

ZONES = ("roof", "laundry", "shop", "dvd", "market", "street")


def policy():
    spec = assets.read(assets.ROOT / "assets/profiles/multiboot.json")
    validate(spec, assets.catalog())
    return spec


def validate(spec, catalog):
    if set(spec) != {"side_pairs", "props", "runner_error_limit", "runner_aim_kit", "character_poses", "wall_columns", "cover", "shop_materials", "guards"}:
        raise ValueError("invalid multiboot profile fields")
    cover = spec["cover"]
    if (cover != {"width_divisor": 4, "box_width_divisor": 8, "rows": 32, "top_size": 16}
            or any(type(value) is not int for value in cover.values())):
        raise ValueError("cover requires quarter-width cars, eighth-width boxes and 32 rows")
    pairs = spec["side_pairs"]
    if set(pairs) != set(ZONES) or any(
            not isinstance(pair, list) or len(pair) != 2 or
            any(name not in catalog["sides"]["cells"] for name in pair)
            for pair in pairs.values()):
        raise ValueError("invalid multiboot side pairs")
    counts = spec["wall_columns"]
    if set(counts) != {"near", "far"} or any(
            type(counts[key]) is not int or not 0 < counts[key] <= limit
            for key, limit in (("near", 114), ("far", 296))):
        raise ValueError("wall columns exceed fixed VRAM slots")
    from .character_selection import validate as validate_character_poses
    from .guard_art import validate_selection
    validate_character_poses(spec['character_poses'])
    validate_selection(spec['guards'])
    kit = spec["runner_aim_kit"]
    if type(kit) is not int or kit not in (1, 2, 3):
        raise ValueError("expected an armed runner sight bank")
    error = spec["runner_error_limit"]
    if type(error) is not int or not 1 <= error <= 4200:
        raise ValueError("runner error exceeds the validated range")
    decorative = set(catalog["props"]) - assets.POSES.keys()
    for name, rules in spec["props"].items():
        if name not in decorative or not isinstance(rules, dict) or not rules:
            raise ValueError(f"unknown or protected prop {name}")
        if "omit" in rules:
            if set(rules) != {"omit"} or rules["omit"] is not True:
                raise ValueError("omit must be true and used alone")
            continue
        if set(rules) - {"substitute", "scale", "max_colors"}:
            raise ValueError(f"unknown reduction for {name}")
        if "substitute" in rules and rules["substitute"] not in decorative - {name}:
            raise ValueError(f"invalid substitute for {name}")
        scale = rules.get("scale", 1)
        colors = rules.get("max_colors", 15)
        if type(scale) not in (int, float) or not 0 < scale <= 1:
            raise ValueError("expected 0 < scale <= 1")
        if type(colors) is not int or not 1 <= colors <= 15:
            raise ValueError("expected 1 to 15 opaque colors")


def pack_columns(columns, height):
    """One byte per row of a pair, with the even column in the low nibble."""
    if len(columns) % 2 or any(len(c) != height or min(c) < 1 or max(c) > 15 for c in columns):
        raise ValueError("expected pairs of opaque 4-bit columns of the same height")
    return bytes(a | b << 4 for left, right in zip(columns[::2], columns[1::2])
                 for a, b in zip(left, right))


def reduce_props(images, rules):
    """Select original sources by ID once, preserving footprint and transparent ink."""
    result = images.copy()
    for name, rule in rules.items():
        if rule.get("omit"):
            result[name] = None
            continue
        tile = images[rule.get("substitute", name)]
        if "scale" in rule:
            size = tuple(max(1, round(x*rule["scale"])) for x in tile.size)
            tile = tile.resize(size, Image.Resampling.NEAREST)
        if not tile.getbbox():
            raise ValueError(f"reduction erased {name}")
        if "max_colors" in rule:
            colors = Counter(tile.tobytes())
            colors.pop(0, None)
            keep = [i for i, _ in colors.most_common(rule["max_colors"])]
            lut = list(range(256))
            for i in colors:
                lut[i] = min(keep, key=lambda j: sum((a-b)**2 for a, b in zip(PALETTE[i], PALETTE[j])))
            tile = tile.point(lut)
        result[name] = tile
    return result
