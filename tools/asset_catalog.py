"""Resolve authored indexed props and place them by Doorway surface ID."""
from functools import lru_cache
import json
from typing import NamedTuple
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / "gfx/lava-castle"
POSES = {"vendor": [22, 44], "hiding": [22, 28]}
COVER = {"sedan-long": (192, 80), "sedan-end": (96, 80), "sedan-rear": (96, 80),
         "counter-front": (64, 64), "counter-end": (32, 64), "counter-top": (32, 32),
         "delivery-front": (128, 64), "delivery-end": (64, 64), "delivery-top": (32, 32),
         "ice-front": (128, 64), "ice-end": (64, 64), "ice-top": (32, 32),
         "header": (64, 16), "stockwall": (64, 64), "case": (88, 20), "rack": (88, 20), "stall": (64, 48), "porter": (132, 44),
         "cafe": (64, 40), "court": (80, 48), "canopy": (96, 24), "balcony": (96, 24)}


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate key {key}")
        result[key] = value
    return result


def read(path):
    return json.loads(path.read_text(), object_pairs_hook=unique)


def art_path(name):
    path = (ART / name).resolve()
    if not path.is_relative_to(ART) or not path.is_file():
        raise ValueError(f"missing or invalid art path {name}")
    return path


def numbers(seq, count):
    return isinstance(seq, list) and len(seq) == count and all(type(n) is int for n in seq)


@lru_cache(None)
def catalog():
    data = read(ROOT / "assets/catalog.json")
    if set(data) != {"sheets", "props", "sides", "cover", "shop_materials", "shop_finishes"}:
        raise ValueError("expected sheets, props, sides, cover, shop_materials and shop_finishes in catalog")
    sides = data["sides"]
    if (set(sides) != {"image", "cells"} or len(sides["cells"]) != 24
            or len(set(sides["cells"])) != 24):
        raise ValueError("expected 24 unique side elevations")
    art_path(sides["image"])
    return data


def indexed(path):
    with Image.open(art_path(path)) as image:
        if (image.mode != "P" or image.info.get("transparency") != 0
                or image.getextrema()[1] > 15):
            raise ValueError(f"{path} requires indexed ink 0–15 with transparent zero")
        return Image.frombytes("L", image.size, image.tobytes())


def opaque(path, size, limit):
    with Image.open(art_path(path)) as image:
        if (image.mode != "P" or image.size != size or image.getextrema()[0] < 1
                or image.getextrema()[1] > limit or "transparency" in image.info):
            raise ValueError(f"{path}: expected opaque {size} material with inks 1–{limit}")
        return Image.frombytes("L", image.size, image.tobytes())


def read_cover(data, names=None):
    sources = data["cover"]
    if not isinstance(sources, dict) or sources.keys() != COVER.keys():
        raise ValueError("expected all cover faces")
    faces = {}
    for name in (COVER if names is None else names):
        size = COVER[name]
        path = sources[name]
        if not isinstance(path, str):
            raise ValueError(f"invalid cover image path for {name}")
        image = indexed(path) if name.startswith("sedan-") or name == "porter" else opaque(path, size, 15)
        if image.size != size:
            raise ValueError(f"{name}: expected {size} cover image")
        faces[name] = image
    return faces


def read_props(data):
    sheets = {}
    for name, meta in data["sheets"].items():
        if set(meta) != {"image", "regions", "size"} or not numbers(meta["size"], 2):
            raise ValueError(f"bad sheet definition {name}")
        image = indexed(meta["image"])
        if list(image.size) != meta["size"]:
            raise ValueError(f"incorrect sheet dimensions {name}")
        sheets[name] = image, read(art_path(meta["regions"]))
    result = {}
    for name, prop in data["props"].items():
        if set(prop) == {"image", "size"}:
            tile = indexed(prop["image"])
        elif set(prop) == {"sheet", "region", "size"} and prop["sheet"] in sheets:
            image, rects = sheets[prop["sheet"]]
            rect = rects.get(prop["region"])
            if not numbers(rect, 4):
                raise ValueError(f"invalid region for {name}")
            x, y, w, h = rect
            if min(x, y) < 0 or min(w, h) <= 0 or x+w > image.width or y+h > image.height:
                raise ValueError(f"crop outside sheet for {name}")
            tile = image.crop((x, y, x+w, y+h))
        else:
            raise ValueError(f"invalid source for {name}")
        if (not numbers(prop["size"], 2) or list(tile.size) != prop["size"]
                or tile.getbbox() != (0, 0, *tile.size)):
            raise ValueError(f"invalid dimensions or transparent border for {name}")
        result[name] = tile
    for name, size in POSES.items():
        if name not in result or list(result[name].size) != size:
            raise ValueError(f"required vendor pose {name} must be {size}")
    return result


class Dressing(NamedTuple):
    faces: dict
    sides: dict
    special: dict


def dressing(data, rows=None):
    world = read(ROOT / "assets/library/bays.json")
    if rows is None:
        rows = read(ROOT / "maps/dressing.json")
    faces = {k: {} for k in ("shop", "market", "street")}
    sides = {}
    special = {"terminal/exit": [], "compact/shutter": []}
    targets = {}
    for room, mapping in faces.items():
        for index, box in enumerate(world["partitions" if room == "shop" else room]):
            key = room + "/" + box["id"]
            if key in targets:
                raise ValueError(f"duplicate surface {key}")
            targets[key] = mapping, index, 192, 128
    for name in data["sides"]["cells"]:
        targets["side/"+name] = sides, name, 64, 64
    for name in special:
        targets[name] = special, name, 192, 128
    for row in rows:
        if set(row) - {"flip"} != {"surface", "prop", "x", "foot", "width", "height"}:
            raise ValueError(f"bad placement fields {row}")
        name, key = row["prop"], row["surface"]
        if name not in data["props"] or name in POSES or key not in targets:
            raise ValueError(f"unknown scenery or surface {name} on {key}")
        mapping, index, width, height = targets[key]
        coords = [row[k] for k in ("x", "foot", "width", "height")]
        flip = row.get("flip", False)
        if not numbers(coords, 4) or type(flip) is not bool:
            raise ValueError(f"invalid placement {row}")
        x, foot, w, h = coords
        if min(w, h) <= 0 or x < 0 or x+w > width or foot < h or foot > height:
            raise ValueError(f"{name} outside elevation {key}")
        mapping.setdefault(index, []).append((name, x, foot, -w if flip else w, h))
    return Dressing(faces, sides, special)
