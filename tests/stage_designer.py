"""Run with make stage-test. Everything including Apply operates on a disposable checkout."""
import json
from pathlib import Path
import shutil
import sys
import subprocess
import tempfile

import bpy
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.castle_fixture import prepare
from tools import stage_designer as addon
from tools.stage_designer import stage
from tools.stage_designer.sources import PRODUCT as MAP

ops = bpy.ops.stage


def checkout(root, castle=True):
    folders = ("game", "tools", "math", "system")
    if not castle:
        folders += ("maps", "gfx/lava-castle")
    for folder in folders:
        shutil.copytree(ROOT / folder, root / folder, ignore=shutil.ignore_patterns(
            "node_modules", "dist", "public", "__pycache__", "*.o", "*.su", "*.exe"))
    if castle:
        prepare(root)
    for name in ("Makefile", "event.hpp", "register.hpp"):
        shutil.copyfile(ROOT / name, root / name)


def expect_error(fn, message):
    try:
        fn()
    except ValueError as exc:
        assert message in str(exc), str(exc)
    else:
        raise AssertionError("Missing error: " + message)


def exercise_lighting(s):
    # Reach and contact weight belong to the indexed art pack. Verify that
    # changing them alone invalidates the preview, survives turn selection
    # and round trips through the same transaction as the generated map.
    scene = s.scene
    original = s.sources.surface_path.read_bytes()
    original_map = s.draft
    assert [addon.find("sector", name)["light_level"] for name in
            ("Arcade", "Gallery", "Stockroom")] == [28, 24, 20]
    assert (scene["arch_reach"],scene["shutter_reach"],scene["shadow_weight"]) == (7,5,10)
    ops.camera(active=True)
    ops.turn(index=1)
    scene.stage_camera.progress = 50
    baseline = s.validate()
    assert ops.light_chart() == {'FINISHED'}
    assert (s.good.path / "room-light.png").is_file()
    assert ops.light_chart(engine=True) == {'FINISHED'}
    scene["shutter_reach"] = 0
    scene["shadow_weight"] = 8
    expect_error(s.apply, "Preview the current revision")
    assert s.validate() != baseline and s.draft == original_map and s.edited_surfaces
    assert s.sources.surface_path.read_bytes() == original
    assert ops.apply() == {'FINISHED'}
    published = json.loads(s.sources.surface_path.read_text())["lighting"]
    assert (published["doorwayReach"], published["shadowWeight"]) == ([7,0],8)
    s.sources.check()
    assert ops.moderate() == {'FINISHED'}
    assert s.validate() == baseline and ops.apply() == {'FINISHED'}
    assert s.sources.surface_path.read_bytes() == original
    s.sources.check()
    ops.turn(index=0)
    ops.camera(active=False)
    print("Passed: lighting chart, preview, reversible transfer and contact bake",flush=True)


def exercise_camera(s):
    initial = s.validate()
    original = s.draft
    worker = s.good
    assert s.draft == s.sources.map.read_bytes()
    assert ops.camera() == {'FINISHED'}
    c = s.scene.stage_camera
    c.gait = 'RUN'
    mid = s.validate()
    still = s.comparison
    assert len(worker.routes)==34 and all(r.complete for r in worker.routes.values())
    assert not worker.issues, worker.issues[:3]
    assert ops.review() == {'FINISHED'}
    view = s.review
    assert len(view.game) == len(view.reference) == len(mid) and view.game != view.reference
    assert not view.samples and view.cycles > 0 and view.entries > 0
    assert view.sine > 0 and view.x != view.eye_x
    ops.review(action="FORWARD")
    assert s.review.tic == view.tic+1
    ops.review(action="BACK")
    assert s.review == view
    ops.review(action="CLOSE")
    assert not s.review and s.validate() == mid
    print("Passed: round trips and deterministic reference review",flush=True)
    assert s.stats["turning"] and s.stats["tic"] == 5 and s.stats["duration"] == 10
    assert initial != mid and still != mid
    c.handheld = False
    assert s.validate() == still and s.comparison == mid
    c.handheld = True
    c.runner = -5
    assert s.validate() != mid
    c.runner = 0
    for index in [1,0]:
        ops.turn(index=index)
        if index:
            assert all(addon.find("rail","left.2").lock_location)
            landing = addon.find("turn","Camera")
            assert landing["east_pocket"] == 5 and landing["south_pocket"] == 9.5
            for x in (-2.5,3):
                c.runner = x
                s.validate()
                # Five sprint tics shift the runner left and leave 25 Q8 units to the line.
                assert s.stats["runner_x"] == round(x*256)-317 and s.stats["runner_z"] == 9420-25
            c.runner = 0
        for gait in ['AIM','WALK','RUN']:
            c.gait = gait
            for reverse in (True,False):
                c.reverse = reverse
                for progress in (0,25,50,75,100):
                    c.progress = progress
                    s.validate()
                    duration = 10
                    assert s.stats["duration"] == duration and s.stats["tic"] == (progress*duration+50)//100
                    assert bool(s.stats["turning"]) == (0 < progress < 100)
                    assert s.stats["runner_room"] == index
                    start = (270 if index==0 else 180) if reverse else 90*index
                    end = (180+90*index) if reverse else 90*(1-index)
                    assert s.stats["heading"] == (end if progress==100 else start)
                    if s.stats["turning"]:
                        assert s.stats["mirror"] == (reverse != bool(index))
                    assert not any(s.stats[k] for k in ("rejected","conflicts","dropped")), (index,gait,reverse,progress,s.stats)
    c.progress = 50
    c.effect = 'HIT'
    assert s.validate() != mid
    c.effect = 'NONE'
    assert s.validate() == mid and s.good is worker and s.draft == original
    ops.play()
    s.step(s.last_step + 0.035)
    s.validate()
    assert s.stats["tic"] == 6
    ops.play()
    c.progress = 50
    assert s.validate() == mid
    root = addon.find("turn","Camera")
    root["exposure"] = 14.
    expect_error(s.validate,"precede exposure")
    root["exposure"] = 19.
    assert s.validate() == mid
    print("Passed: fixed turn duration, opposite return, safe exit, all gaits and poses", flush=True)
    bpy.ops.ed.undo_push(message="Original turn")
    ops.pick_knot(source="left.2")
    ob = bpy.context.object
    assert all(ob.lock_location)
    ob.stage_right = -1.25
    ob.stage_forward = 0.75
    ob["yaw"] = 36.0
    s.poll()
    assert s.good is worker and s.showing and not s.ready and s.pixels != mid
    expect_error(s.apply, "Preview the current revision")
    live = s.pixels
    assert s.validate() == live
    ops.knot()
    assert bpy.context.object["source"] == "left.3" and all(bpy.context.object.lock_location)
    ops.knot(remove=True)
    root["end_wall"] = 26.0
    root["counter_z"] = 11.25
    for key, value in [("anchors.0",7.5), ("lane.1",4.75),
                       ("pitch.0",-17), ("height.0",0.75), ("fov.1",65)]:
        addon.find("range",key).stage_value = value
    root["duration"] = 10
    bpy.ops.ed.undo_push(message="Edit rails")
    new = s.validate()
    doc = json.loads(s.draft)
    path, second, *arms = doc.pop("camera_paths")
    assert arms == json.loads(original)["camera_paths"][2:]
    assert second["travel"] == [34.375,38.375] and s.stats["duration"] == 10
    before = json.loads(original)
    del before["camera_paths"]
    assert doc == before and new != mid and path["side_opening"]["end_wall"] == 26
    assert path["side_opening"]["counter_z"] == 11.25
    assert path["left"][2] == [-1.25,0.75,36] and len(path["left"]) == 5
    assert path["anchors"] == [7.5,17] and path["travel"] == [12,16]
    assert path["height"] == [0.75,2.75] and path["lane"] == [-6,4.75]
    assert path["pitch"] == [-17,-5] and path["fov"] == [50,65]
    bpy.ops.ed.undo()
    assert s.validate() == mid and s.draft == original
    bpy.ops.ed.redo()
    assert s.validate() == new
    bad = addon.find("rail","left.2")
    bad["yaw"] = 1.0
    expect_error(s.validate,"yaw")
    expect_error(s.apply,"yaw")
    assert s.pixels == new and s.sources.map.read_bytes() == original
    bad["yaw"] = 36.0
    assert s.validate() == new
    ops.apply()
    assert s.draft == s.sources.map.read_bytes()
    saved = json.loads((s.sources.root / "game/generated/doorway.json").read_text())
    assert saved["camera_paths"][0]["side_opening"]["end_wall"] == 26*256 and saved["profile_hash"] == s.good.hash
    reopened = addon.open_stage(root=s.sources.root)
    ops.camera()
    reopened.scene.stage_camera.gait = 'RUN'
    reopened.scene.stage_camera.progress = 50
    assert reopened.validate() == new and reopened.draft == reopened.sources.map.read_bytes()
    ops.camera(active=False)
    assert reopened.validate() == initial and not reopened.comparison
    print("Passed: knots and ranges, side opening, undo/redo, invalid yaw, Apply + Generate, reopen", flush=True)


def exercise_leak(root):
    # Inject old failure modes in the disposable build.
    checkout(root, castle=False)
    raster = root / "game/render/ElbowRaster.hpp"
    source = raster.read_text().replace("if (room!=2)", "if (gap==80 && room!=2)")
    source = source.replace("panel=&shelves[panelIndex(half+u,depth,eye.focal)];",
                            "panel=room==1 ? &sides[8][0][dz<0][0] : &shelves[panelIndex(half+u,depth,eye.focal)];")
    source = source.replace("[side][side ? 63-u : u]", "[side][u]")
    source = source.replace("maxStride=512*256", "maxStride=40*256")
    source = source.replace("bank=far ? 0 :", "bank=far ? 1 :")
    raster.write_text(source)
    encounter = root / "game/shop/Encounter.cpp"
    encounter.write_text(encounter.read_text().replace(
        "keys &= ~(Push|Back);",
        "keys = h.elapsed==3 ? Right : 0;").replace(
        "keys = controls(world,keys);", "keys = controls(world,keys); if (ticks>=28 && ticks<=32) keys=0;"))
    sprites = root / "game/render/Sprites.cpp"
    sprites.write_text(sprites.read_text().replace(
        "    if (flip) {\n        pa = -pa;",
        "    if (boxes==2 && camera.y.raw()>400) ++pb;\n    if (flip) {\n        pa = -pa;"))
    s = addon.open_stage(root=root)
    ops.camera()
    s.validate()
    defects = s.good.issues
    assert any(i.expected==7 and i.samples>10 for i in defects)
    assert any(i.flags & 16 for i in defects)
    assert any(i.flags & 32 for i in defects)
    assert any(i.flags & 128 for i in defects)
    assert any(i.flags & 512 for i in defects)
    assert any(i.flags & 1024 for i in defects)
    assert any(i.flags & 2048 for i in defects)
    projection = next(i for i in defects if i.flags & 512 and not i.samples)
    assert bytes.fromhex("ff3232ff") in s.good.review(projection.route,projection.tic).game
    expect_error(s.check_preview, "Traversal failed")
    assert ops.review() == {'FINISHED'} and s.review[:2] == defects[0][:2]
    assert s.review.samples == defects[0].samples and s.review.z == defects[0].z
    leak = next(i for i in defects if i.expected==7 and i.samples>10)
    assert bytes.fromhex("ff3232ff") in s.good.review(leak.route,leak.tic).game
    ops.review(action="NEXT")
    assert s.review[:2] == defects[1][:2]
    print("Passed: detected counter, material, movement and projection defects in", len(defects), "frames",flush=True)


def exercise(root):
    source = (root / MAP).read_bytes()
    current = addon.open_stage(root=root)
    frame = current.validate()
    assert current.draft == source and current.good.hash == json.loads(
        (root / "game/generated/doorway.json").read_text())["profile_hash"]
    assert len(frame) == 240 * 160 * 4 and current.stats["admitted"] > 0
    for obj in current.scene.objects:
        if obj.type == 'MESH':
            assert obj.data.uv_layers.active and len(obj.data.materials)
    image = bpy.data.images[current.image]
    values = np.empty(len(frame), np.float32)
    image.pixels.foreach_get(values)
    assert np.allclose(values.reshape(160, 240, 4)[::-1],
                       addon.session._LINEAR[np.frombuffer(frame, np.uint8).reshape(160, 240, 4)])
    worker = current.good
    for probe in stage.layer(current.doc, "camera-probes"):
        assert ops.view(role="camera-probes", source=probe["name"]) == {'FINISHED'}
        assert current.validate() != frame and current.good is worker
    ops.view(role="spawns", source="start")
    eye = addon.find("eye", "Preview")
    eye["shadows"] = False
    assert current.validate() != frame
    eye["shadows"] = True
    assert current.validate() == frame
    print("Passed: textured stage, native pixels, six probes, shadows, spawn", flush=True)

    # Explicit pushes are necessary when invoking Blender from a batch script.
    bpy.ops.ed.undo_push(message="Spawn")
    ops.move(role="things", source="crossing", location=(2.25, 28, -1))
    bpy.ops.ed.undo_push(message="Move")
    moved = current.validate()
    assert moved != frame
    bpy.ops.ed.undo()
    assert current.validate() == frame
    bpy.ops.ed.redo()
    assert current.validate() == moved
    bpy.ops.ed.undo()
    assert current.validate() == frame
    worker = current.good
    print("Passed: native Blender undo and redo restore exact pixels", flush=True)

    # Abandon a pending revision before it can reach the screen.
    ops.move(role="things", source="crossing", location=(1, 28, -1))
    current.poll()
    current.deadline = 0
    current.poll()
    assert current.running and not current.ready
    ops.move(role="things", source="crossing", location=(50, 28, -1))
    expect_error(current.validate, "outside lateral bounds")
    assert current.good is worker and current.pixels == frame
    expect_error(current.apply, "outside lateral bounds")
    ops.move(role="things", source="crossing", location=(-2.75, 28, -1))
    assert current.validate() == frame and current.ready
    assert (root / MAP).read_bytes() == source
    print("Passed: superseded draft, invalid edit, stale preview, recovery", flush=True)

    ops.move(role="things", source="crossing", location=(2.25, 28, -1))
    corner = next(o for o in current.scene.objects if o["role"] == "corner"
                  and tuple(o.location) == (0, 8, 11))
    ops.move(role="corner", source=corner["source"], location=(0, 8, 11.5))
    sector = addon.find("sector", "A")
    sector["light_level"] = 17
    sector["left_wall"] = "c-left"
    assert ops.add_actor(source="extra", kind="urn", location=(2, 19, -6)) == {'FINISHED'}
    assert ops.add_actor(source="copy", duplicate=True, location=(3, 19, -6)) == {'FINISHED'}
    addon.find("things", "extra")["angle_deg"] = 90.0
    addon.find("things", "extra")["velocity_z"] = 0.125
    new = current.validate()
    assert new != frame and (root / MAP).read_bytes() == source
    draft = json.loads(current.draft)
    assert stage.layer(draft, "sectors")[0]["polygon"][3]["y"] == -11.5
    assert {o["name"] for o in stage.layer(draft, "linedefs")
            if {"x": 8, "y": -11.5} in o["polyline"]} == {"a-vault", "a-vault-up"}
    assert stage.props(stage.layer(draft, "things")[-2])["velocity_z"] == 0.125
    assert stage.props(stage.layer(draft, "things")[-1])["type"] == "urn"
    assert stage.props(stage.layer(draft, "things")[0]) == stage.props(stage.layer(current.doc, "things")[0])
    (root / MAP).write_bytes(source + b" ")
    expect_error(current.apply, "changed on disk")
    assert (root / MAP).read_bytes() == source + b" "
    (root / MAP).write_bytes(source)
    assert ops.apply() == {'FINISHED'}
    assert (root / MAP).read_bytes() == current.draft
    assert json.loads((root / "game/generated/doorway.json").read_text())["profile_hash"] == current.good.hash
    print("Passed: shared vertex, light, surface, actors, external edit guard, Apply", flush=True)
    reopened = addon.open_stage(root=root)
    assert reopened.validate() == new
    assert reopened.draft == (root / MAP).read_bytes()
    outputs = [*root.glob("maps/demo*"), *root.glob("game/generated/*"),
               root / "tools/bsp-viewer/src/diagnostics.gen.ts"]
    expected = {file: file.read_bytes() for file in outputs}
    subprocess.run(["make", "generate"], cwd=root, check=True)
    assert all(path.read_bytes() == data for path, data in expected.items())
    print("Passed: reimport and pixel-identical rebuild", flush=True)


def alternate_map(root, *, fork=True, route=False):
    # Real compiler fixtures use their own indexed sheets, layers and material IDs.
    pack = root / ("route art" if route else "junction art" if fork else "small art")
    pack.mkdir()
    script = """
import json, sys
from pathlib import Path
from tools.test_profiles import camera_fixture, fixture, fork
pack = Path(sys.argv[1])
doc, spec = camera_fixture(pack) if sys.argv[2] == "route" else fork(pack) if sys.argv[2] == "fork" else fixture(pack, 1)
(pack / 'surfaces.json').write_text(json.dumps(spec))
print(json.dumps(doc))
"""
    doc = json.loads(subprocess.check_output(
        ["python3", "-c", script, pack, "route" if route else "fork" if fork else "single"], cwd=root))
    actors = json.loads((root / "maps/actors.json").read_bytes())
    stage.put(actors, "obj_image", "cast.png")
    shutil.copyfile(root / "gfx/lava-castle/actors.png", pack / "cast.png")
    (pack / "actors.json").write_text(json.dumps(actors))
    stage.put(doc, "asset_map", pack.name + "/assets.json")
    if route:
        path = root / "route.json"
        path.write_text(json.dumps(doc))
        return path
    spawn = stage.layer(doc, "spawns")[0]
    del spawn["properties"]
    if fork:
        stage.layer(doc, "spawns").append(dict(name="balcony", x=22, y=-4))
    else:
        # No objects array, and a Tiled line offset that compiles to the same endpoints.
        next(group for group in doc["layers"] if group["name"] == "things").pop("objects")
        line = next(r for r in stage.layer(doc, "linedefs") if r["name"] == "vault0base")
        line["x"] = 0.101
        for point in line["polyline"]:
            point["x"] -= 0.1
    sector = stage.layer(doc, "sectors")[-1]
    stage.put(sector, "id", sector.pop("name"))
    path = root / ("junction.json" if fork else "solo.json")
    path.write_text(json.dumps(doc))
    return path


def exercise_fork(root):
    pack = root / "camera fork"
    subprocess.run(["python3", "-m", "tools.test_profiles", "--fork-stage", pack], cwd=root, check=True)
    s = addon.open_stage(pack / "map.json", root=root)
    ops.camera()
    c = s.scene.stage_camera
    s.validate()
    frames, merged = [], []
    for branch, room, heading in [(0,2,-90), (1,1,90)]:
        progress = c.progress
        assert ops.turn(index=branch, branch=branch) == {'FINISHED'}
        assert c.progress == progress
        for reverse in (False,True):
            c.reverse = reverse
            for z, turn, yaw, sector in [(10,0,0,0), (18,branch+1,0,0),
                    (26,branch+3,heading,room), (34,branch+3,heading,room),
                    (42,5,0,3), (44,5,0,3), (46,0,90,3)]:
                c.progress = 100*(46-z if reverse else z-10)/36
                pixels = s.validate()
                d = s.stats
                assert (d["runner_room"],d["turning"],d["heading"]) == (sector,turn,yaw), d
                assert d["runner_z"] == z*256, d
                if z == 26 and not reverse:
                    assert pixels != s.comparison
                    frames.append(pixels)
                if z == 44 and not reverse:
                    merged.append(s.comparison)
    assert frames[0] != frames[1]
    assert merged[0] == merged[1]
    assert s.draft == s.sources.map.read_bytes()
    addon.find("range","anchors.0").stage_value = 6.25
    addon.find("range","anchors.1").stage_value = 22.25
    paths = stage.export(s.doc,stage.objects(s.scene))["camera_paths"]
    assert [p["anchors"] for p in paths] == [[6.25,22],[6.25,22.25],[22,36],[22.25,36],[36,43]]
    ops.turn(index=3)
    addon.find("range","travel.1").stage_value = 41.75
    paths = stage.export(s.doc,stage.objects(s.scene))["camera_paths"]
    assert paths[2]["travel"][1] == paths[3]["travel"][1] == paths[4]["travel"][0] == 41.75
    assert s.validate()
    print("Passed: fork selection, merge, reverse, Handicam and room-aware linked handles", flush=True)


def exercise_route(root):
    s = addon.open_stage(alternate_map(root, route=True), root=root)
    ops.camera()
    c = s.scene.stage_camera
    for reverse in (False, True):
        c.reverse = reverse
        for z, turn, heading in [(13,0,0), (15,1,0), (19,2,90), (31,2,90), (33,0,180)]:
            c.progress = 5*(33-z if reverse else z-13)
            s.validate()
            d = s.stats
            assert (d["runner_z"], d["turning"], d["heading"]) == (z*256, turn, heading)
            assert not any(d[k] for k in ("rejected", "conflicts", "dropped"))
    ops.turn(index=1)
    assert addon.find("range","travel.1").stage_value == 33
    assert s.validate() and s.draft == s.sources.map.read_bytes()
    print("Passed: three rooms, two gates, continuous heading in both directions", flush=True)


def exercise_art_handoff(path):
    """Simulate an external sheet export without depending on a particular art editor."""
    def sample(sheet):
        current = addon.current
        ops.view(role="spawns", source="balcony")
        frame = current.validate()
        assert current.stats["admitted"] > 0
        material, _ = current.guides.sheets[sheet]
        image = bpy.data.materials[material].node_tree.nodes.active.image
        return current.good.hash, frame, np.array(image.pixels[:])

    original = path.read_bytes()
    for sheet in (None, "source.png"):
        current = addon.current
        png = current.sources.sprite if sheet is None else current.sources.sheets[sheet]
        old_hash, old_frame, old_guide = sample(sheet)
        # Use the host Pillow installation. Keep the indexed fixture's coverage mask.
        subprocess.run(["python3", "-c", """
import sys
from PIL import Image
with Image.open(sys.argv[1]) as src:
    fixture = src.copy()
fixture.putpalette([0, 0, 0] + [255, 0, 255] * 15)
fixture.save(sys.argv[1], transparency=0)
""", png], check=True)
        expect_error(current.apply, "changed on disk")
        assert ops.open_stage(filepath=str(path)) == {'FINISHED'}
        new_hash, new_frame, new_guide = sample(sheet)
        assert new_hash != old_hash and new_frame != old_frame
        assert not np.array_equal(old_guide, new_guide)
        assert addon.current.draft == path.read_bytes() == original
    print("Passed: external actor and surface PNGs update guides and native pixels", flush=True)


def exercise_levels(root):
    product = [root / MAP, *root.glob("maps/demo*"), *root.glob("game/generated/*"),
               root / "tools/bsp-viewer/src/diagnostics.gen.ts"]
    before = {p: p.read_bytes() for p in product}
    path = alternate_map(root)
    original = path.read_bytes()
    assert ops.open_stage(filepath=str(path)) == {'FINISHED'}
    current = addon.current
    frame = current.validate()
    assert current.draft == original
    assert current.good.sectors[0] == "vault0"
    assert current.good.sectors[-1] == "vault3"
    world = json.loads((current.good.path / "game/generated/doorway.json").read_bytes())
    assert world["name"] == path.stem and len(world["openings"]) == 4
    ops.view(role="spawns", source="balcony")
    assert current.validate() != frame and current.good.sectors[current.stats["sector"]] == "vault2"
    ops.view()
    assert current.validate() == frame
    for name, record in stage.markers(current.doc, "camera-probes"):
        ops.view(role="camera-probes", source=name)
        current.validate()
        assert current.good.sectors[current.stats["sector"]] == stage.props(record)["expect_sector"]
    ops.view()
    addon.find("sector", "vault0")["light_level"] = 17
    changed = current.validate()
    assert changed != frame
    # The product binding is an exact path, independent of the file's basename.
    dest = root / "other levels" / "doorway.json"
    dest.parent.mkdir()
    assert ops.save_as(filepath=str(dest)) == {'FINISHED'}
    current = addon.current
    assert current.validate() == changed and current.sources.map == dest
    assert current.sources.assets == root / "junction art/assets.json"
    assert not current.sources.product
    try:
        ops.save_as(filepath=str(path))
    except RuntimeError as e:
        assert "File exists" in str(e)
    else:
        raise AssertionError("Save As overwrote an existing map")
    assert addon.current is current and path.read_bytes() == original
    ops.move(role="things", source="vault0prop", location=(1, 12, -2))
    revised = current.validate()
    assert revised != changed
    manifest = current.sources.art / "surfaces.json"
    data = manifest.read_bytes()
    manifest.write_bytes(data + b" ")
    expect_error(current.apply, "changed on disk")
    manifest.write_bytes(data)
    assert ops.apply() == {'FINISHED'}
    assert ops.open_stage(filepath=str(dest)) == {'FINISHED'}
    assert addon.current.validate() == revised
    assert path.read_bytes() == original and not (root / "junction art/assets.json").exists()
    print("Passed: separate art pack, fork and merge, all cameras, Save As, isolated Apply", flush=True)
    exercise_art_handoff(dest)

    single = alternate_map(root, fork=False)
    current = addon.open_stage(single, root=root)
    frame = current.validate()
    assert current.draft == single.read_bytes()
    assert len(current.good.sectors) == 1 and current.stats["admitted"] == 0
    ops.move(role="eye", source="Preview", location=(0, 6, -3))
    frame = current.validate()
    bpy.ops.ed.undo_push(message="Unsplit")
    assert ops.split(source="vault0base") == {'FINISHED'}
    corner = bpy.context.object
    assert tuple(corner.location) == (0, 9, -5.5)
    ops.move(role="corner", source=corner["source"], location=(0, 9, -4))
    bpy.ops.ed.undo_push(message="Split and lift")
    raised = current.validate()
    assert raised != frame
    sides = [stage.props(r) for r in stage.layer(json.loads(current.draft), "sidedefs")]
    assert [(s["texture_v0"], s["texture_v1"]) for s in sides
            if s["material"] == "vault0floor"] == [(0, 32), (32, 64)]
    bpy.ops.ed.undo()
    assert current.validate() == frame and current.draft == single.read_bytes()
    bpy.ops.ed.redo()
    assert current.validate() == raised
    ops.apply()
    reopened = addon.open_stage(single, root=root)
    ops.move(role="eye", source="Preview", location=(0, 6, -3))
    assert reopened.validate() == raised
    assert all(p.read_bytes() == data for p, data in before.items())
    print("Passed: single sector, no actors or probes, split, undo/redo, unchanged product files", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        checkout(root)
        addon.register()
        try:
            shop = root / "shop"
            checkout(shop, castle=False)
            current = addon.open_stage(root=shop)
            assert len(current.validate()) == 240 * 160 * 4
            assert current.good.hash == json.loads((shop / "game/generated/doorway.json").read_text())["profile_hash"]
            assert addon.find("sector", "Arcade")["cover_2"] == "both"
            gallery = addon.find("sector", "Gallery")
            assert any(k.startswith("vault_") and gallery[k] == "both" for k in gallery.keys())
            print("Passed: DVD shop profile, native preview, cover and vault", flush=True)
            exercise_lighting(current)
            exercise_camera(current)
            exercise_leak(root / "leak")
            exercise_route(shop)
            exercise_fork(shop)
            exercise(root)
            exercise_levels(root)
            trial = root / "trials/sump07"
            shutil.copytree(ROOT / "trials/sump07/art", trial / "art")
            shutil.copyfile(ROOT / "trials/sump07/shift.json", trial / "shift.json")
            current = addon.open_stage(trial / "shift.json", root=root)
            current.validate()
            sector = addon.find("sector", "Intake")
            assert sector["cover_2"] == "near" and sector["vault_2"] == "both"
            sector["cover_2"], sector["landing_2"] = "far", 1.25
            current.validate()
            tread = stage.layer(json.loads(current.draft), "linedefs")[2]
            assert stage.props(tread)["cover"] == "far" and stage.props(tread)["landing"] == 1.25
            print("Passed: Sump cover and vault editing", flush=True)
        finally:
            addon.unregister()
