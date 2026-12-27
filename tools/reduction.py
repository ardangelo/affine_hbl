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
    if set(spec) != {"side_pairs", "props", "runner_error_limit", "wall_columns", "street_cover_scale"}:
        raise ValueError("invalid multiboot profile fields")
    if type(spec["street_cover_scale"]) is not int or spec["street_cover_scale"] != 8:
        raise ValueError("street cover requires one-eighth-size paint and a full-size silhouette")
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
