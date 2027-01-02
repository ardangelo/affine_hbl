"""One Tiled map and the authored pack next to its asset_map target."""
import json
import os
from pathlib import Path
import shutil

PRODUCT = Path("maps/doorway.json")


def reference(doc, name):
    value = next((p["value"] for p in doc.get("properties", []) if p["name"] == name), None)
    if not isinstance(value, str) or not value or Path(value).is_absolute():
        raise ValueError(f"Expected a relative {name} path")
    return value


class Sources:
    def __init__(self, root, path):
        self.root = root
        self.map = (root / path).resolve()
        self.product = self.map == root / PRODUCT
        self.inputs = {}
        self.doc = self.read(self.map)
        self.assets = (self.map.parent / reference(self.doc, "asset_map")).resolve()
        pack = self.assets.parent
        if self.product and self.assets != root / "maps/demo-assets.json":
            raise ValueError("Product asset_map must match make generate")
        self.actors = self.read(pack / "actors.json")
        self.surface_path = pack / "surfaces.json"
        self.manifest = self.read(self.surface_path)
        self.room_lighting = self.product and "doorwayReach" in self.manifest["lighting"]
        self.art = root / "gfx/lava-castle" if pack == root / "maps" else pack
        self.sprite = (pack / reference(self.actors, "obj_image")).resolve()
        self.sheets = {s["sheet"]: (self.art / s["sheet"]).resolve() for s in self.manifest["faces"]}
        self.shop = any("side_opening" in segment for segment in self.doc.get("camera_paths", []))
        if self.shop:
            for path in self.art.rglob("*"):
                if path.suffix in (".png", ".json"):
                    self.inputs[path] = path.read_bytes()
            for name in ("assets/catalog.json", "assets/library/bays.json", "maps/dressing.json",
                         "game/render/Barrels.hpp"):
                self.inputs[root / name] = (root / name).read_bytes()
        for path in {*self.sheets.values(), self.sprite}:
            self.inputs[path] = path.read_bytes()

    def read(self, path):
        self.inputs[path] = path.read_bytes()
        return json.loads(self.inputs[path])

    def check(self):
        if any(path.read_bytes() != data for path, data in self.inputs.items()):
            raise ValueError("Source files changed on disk. Reload before applying.")

    def save_as(self, path, draft):
        self.check()
        doc = json.loads(draft)
        for field in doc["properties"]:
            if field["name"] == "asset_map":
                field["value"] = os.path.relpath(self.assets, path.parent)
        with path.open("x") as out:
            json.dump(doc, out, indent=2)
            out.write("\n")

    def stage(self, directory, draft):
        # Mirror relative references below an isolated data directory. Never use a
        # filename from the map to write into the build tools or the checkout.
        base = directory / "sources"

        def mirror(path):
            return base / path.relative_to(path.anchor)

        def check_ref(folder, ref, target):
            if (mirror(folder) / ref).resolve() != mirror(target):
                raise ValueError(f"Use a relative path without symlinks: {ref}")

        check_ref(self.map.parent, reference(self.doc, "asset_map"), self.assets)
        check_ref(self.assets.parent, reference(self.actors, "obj_image"), self.sprite)
        for name, path in self.sheets.items():
            check_ref(self.art, name, path)
        for path, data in self.inputs.items():
            dest = mirror(path)
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(draft if path == self.map else data)
        if self.shop:
            # The shop generators resolve these paths from their own project root.
            # The catalog verifies that resolved art paths stay under its own folder.
            shutil.copytree(mirror(self.art), directory / "gfx/lava-castle")
            for name, source in (("assets", self.root / "assets"),
                                 ("maps/dressing.json", self.root / "maps/dressing.json"),
                                 ("game/render", self.root / "game/render")):
                target = directory / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.symlink_to(mirror(source))
            (directory / "build").mkdir()
            (directory / "build/characters").symlink_to(self.root / "build/characters")
        return [mirror(p) for p in (self.map, self.assets, self.art)]
