"""Authoring errors should fail before the wall atlas is packed."""
from copy import deepcopy
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from PIL import Image

from . import asset_catalog as assets


class CatalogTests(unittest.TestCase):
    def test_add_indexed_prop(self):
        data = deepcopy(assets.catalog())
        with TemporaryDirectory() as tmp:
            path = Path(tmp)/"new.png"
            image = Image.new("P", (4, 6), 5)
            image.putpalette(bytes(range(48)))
            image.save(path, transparency=0)
            data["props"]["new"] = {"image": "new.png", "size": [4, 6]}
            original = assets.art_path
            with patch.object(assets, "art_path", lambda p: path if p == "new.png" else original(p)):
                self.assertEqual(assets.read_props(data)["new"].size, (4, 6))
                image.save(path, transparency=1)
                with self.assertRaisesRegex(ValueError, "transparent zero"):
                    assets.read_props(data)
        faces, _, _ = assets.dressing(data, [
            dict(surface="shop/Service landing", prop="new", x=7, foot=90, width=4, height=6, flip=True)])
        self.assertEqual(faces["shop"][0], [("new", 7, 90, -4, 6)])

    def test_bad_dressing(self):
        row = dict(surface="side/vent", prop="ac", x=8, foot=62, width=12, height=16)
        for bad in (dict(prop="missing"), dict(surface="shop/typo"), dict(width=0),
                    dict(x=60), dict(flip=1), dict(foot=4), dict(height=1.5), dict(typo=0)):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                assets.dressing(assets.catalog(), [row | bad])

    def test_required_and_invalid_sources(self):
        data = deepcopy(assets.catalog())
        del data["props"]["vendor"]
        with self.assertRaisesRegex(ValueError, "required vendor"):
            assets.read_props(data)
        with self.assertRaisesRegex(ValueError, "duplicate"):
            assets.unique([("ac", {}), ("ac", {})])
        with self.assertRaisesRegex(ValueError, "invalid art path"):
            assets.art_path("../../Makefile")


class ReductionTests(unittest.TestCase):
    def test_profile_changes_are_local(self):
        from . import reduction, street_props
        full = street_props.load()
        profile = reduction.policy()
        profile["props"] = {"van": {"omit": True},
                            "boxes": {"substitute": "ac", "scale": 0.5, "max_colors": 3}}
        reduction.validate(profile, assets.catalog())
        bank = reduction.reduce_props(full, profile["props"])
        self.assertIsNone(bank["van"])
        self.assertEqual(bank["boxes"].size, (18, 17))
        self.assertLessEqual(len(set(bank["boxes"].tobytes()) - {0}), 3)
        self.assertEqual(full["boxes"].size, (32, 36))
        self.assertIs(bank["vendor"], full["vendor"])

    def test_protected_inputs(self):
        from . import reduction
        for rules in ({"vendor": {"omit": True}}, {"van": {"substitute": "hiding"}},
                      {"ac": {"scale": 0}}, {"boxes": {"omit": False}},
                      {"ac": {"max_colors": 16}}, {"typo": {"omit": True}}):
            with self.subTest(rules=rules), self.assertRaises(ValueError):
                reduction.validate(reduction.policy() | {"props": rules}, assets.catalog())
        with self.assertRaisesRegex(ValueError, "VRAM"):
            reduction.validate(reduction.policy() | {"wall_columns": {"near": 115, "far": 12}},
                               assets.catalog())
