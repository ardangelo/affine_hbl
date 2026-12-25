"""Repository-local Blender add-on. Both the sidebar and batch scripts use these operations."""
import atexit
import subprocess
from pathlib import Path
import textwrap
import time

import bpy
from bpy.props import BoolProperty, EnumProperty, FloatProperty, FloatVectorProperty, IntProperty, PointerProperty, StringProperty
from mathutils import Euler, Vector

from . import camera, overlay, stage
from .session import Session
from .preview import SURFACES
from .sources import PRODUCT

bl_info = {"name": "Stage Designer", "version": (1, 0, 0),
           "blender": (4, 3, 0), "category": "3D View"}
ROOT = Path(__file__).resolve().parents[2]
current = None
_draw = _image_draw = None


def find(role, name):
    return next(o for o in current.scene.objects
                if o.get("role") == role and o.get("source") == name)


def select(obj):
    for old in bpy.context.selected_objects:
        old.select_set(False)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj


def stop(*_):
    global current
    for callback in (pump, show_panel):
        if bpy.app.timers.is_registered(callback):
            bpy.app.timers.unregister(callback)
    if current:
        current.close()
        current = None


def pump():
    if not current or current.name not in bpy.data.scenes:
        if current:
            current.close()
        return None
    if bpy.context.scene == current.scene and bpy.context.mode == 'OBJECT':
        current.step(time.monotonic())
        if not current.poll():
            return 0.01 if current.playing else 0.04
        for area in bpy.context.screen.areas:
            if area.type in {'IMAGE_EDITOR', 'VIEW_3D'}:
                area.tag_redraw()
    return 0.01 if current.playing else 0.04


def show_panel():
    if current and bpy.context.scene == current.scene:
        for area in bpy.context.screen.areas:
            if area.type == 'VIEW_3D':
                region = next(r for r in area.regions if r.type == 'UI')
                if region.width > 1:
                    region.active_panel_category = "Stage"
                if current.scene.stage_camera.active:
                    frame_turn(area)
                else:
                    frame_profile(area, region.width)


def frame_profile(area, sidebar):
    """Fit the map's projected bounds in the usable part of the viewport."""
    view = area.spaces.active.region_3d
    half = max(stage.props(r)["x_width"] for r in stage.layer(current.doc, "affine-layers")) / 2
    rotation = view.view_rotation
    points = [rotation.inverted() @ Vector((x, z, y))
              for z, y in stage.corners(current.doc) for x in (-half, half)]
    lo = Vector(tuple(map(min, zip(*points))))
    hi = Vector(tuple(map(max, zip(*points))))
    center = (lo + hi) / 2
    width = max(area.width - sidebar, 1)
    units = 1.2 * max((hi.x - lo.x) / width, (hi.y - lo.y) / area.height)
    center.x += sidebar * units / 2
    view.view_location = rotation @ center
    view.view_distance = units * max(area.width, area.height) * area.spaces.active.lens / 72


def undo(*_):
    if current:
        current.playing = False
        # Blender can restore the old meshes and the image independently of the worker.
        current.signature = current.pose = None


def open_stage(path=PRODUCT, *, root=ROOT):
    global current
    previous = current.image if current else None
    session = Session(Path(root).resolve(), Path(path))
    stop()
    current = session
    bpy.context.window.scene = current.scene
    select(find("eye", "Preview"))
    if not bpy.app.background:
        for area in bpy.context.screen.areas:
            if (area.type == 'PROPERTIES' or
                    (area.type == 'IMAGE_EDITOR' and previous and area.spaces.active.image and
                     area.spaces.active.image.name == previous)):
                area.type = 'IMAGE_EDITOR'
                area.spaces.active.image = bpy.data.images[current.image]
                area.spaces.active.show_region_ui = False
            elif area.type == 'VIEW_3D':
                view = area.spaces.active
                view.shading.type = 'SOLID'
                view.shading.color_type = 'TEXTURE'
                view.shading.light = 'FLAT'
                view.shading.show_backface_culling = True
                view.region_3d.view_rotation = Euler((0.68, 0, 0.24)).to_quaternion()
                view.region_3d.view_perspective = 'ORTHO'
                view.overlay.show_floor = False
                view.show_region_ui = True
        bpy.app.timers.register(show_panel, first_interval=0.6)
        bpy.app.timers.register(pump)
    current.poll()
    return current


class Editing:
    @classmethod
    def poll(cls, context):
        return (current is not None and current.name in bpy.data.scenes
                and context.scene == current.scene and context.mode == 'OBJECT')


class StageFile:
    filepath: StringProperty(subtype='FILE_PATH', options={'SKIP_SAVE'})
    filter_glob: StringProperty(default="*.json", options={'HIDDEN'})

    def invoke(self, context, event):
        if current:
            self.filepath = str(current.sources.map.parent) + "/"
        else:
            self.filepath = str(ROOT / PRODUCT)
        context.window_manager.fileselect_add(self)
        return {'RUNNING_MODAL'}

    def execute(self, context):
        root = current.sources.root if current else ROOT
        path = Path(bpy.path.abspath(self.filepath)).resolve()
        try:
            if path.suffix.lower() != ".json":
                raise ValueError("Select a map JSON file")
            if isinstance(self, StageSaveAs):
                current.check_preview()
                if current.edited_surfaces:
                    raise ValueError("Apply lighting to the shared surface pack before saving a map copy")
                current.sources.save_as(path, current.draft)
            open_stage(path, root=root)
        except (OSError, ValueError, KeyError, TypeError, RuntimeError) as exc:
            self.report({'ERROR'}, str(exc))
            return {'CANCELLED'}
        return {'FINISHED'}


class StageOpen(StageFile, bpy.types.Operator):
    bl_idname = "stage.open_stage"
    bl_label = "Open Map"
    bl_description = "Open an authored Tiled map in a new scene"


class StageSaveAs(Editing, StageFile, bpy.types.Operator):
    bl_idname = "stage.save_as"
    bl_label = "Save Map As"
    bl_description = "Create a new map sharing this art pack and switch to it"


class StageMove(Editing, bpy.types.Operator):
    bl_idname = "stage.move"
    bl_label = "Set Position"
    bl_options = {'UNDO'}

    role: StringProperty()
    source: StringProperty()
    location: FloatVectorProperty(size=3, subtype='TRANSLATION')

    def invoke(self, context, event):
        obj = context.object
        self.role, self.source, self.location = obj["role"], obj["source"], obj.location
        return context.window_manager.invoke_props_dialog(self)

    def draw(self, context):
        self.layout.prop(self, "location")

    def execute(self, context):
        obj = find(self.role, self.source)
        if self.role == "sector" or (self.role == "corner" and self.location[0]):
            self.report({'ERROR'}, "Move profile corners in Blender Y/Z only")
            return {'CANCELLED'}
        obj.location = self.location
        return {'FINISHED'}


class StageView(Editing, bpy.types.Operator):
    bl_idname = "stage.view"
    bl_label = "View from Marker"
    bl_options = {'UNDO'}

    role: StringProperty(default="spawns")
    source: StringProperty()

    def execute(self, context):
        eye = find("eye", "Preview")
        marker = find(self.role, self.source or next(stage.markers(current.doc, self.role))[0])
        eye.location = marker.location
        eye["pitch_deg"] = marker.get("pitch_deg", 0.0)
        eye["fov_deg"] = marker.get("fov_deg", 60.0)
        select(eye)
        return {'FINISHED'}


def types(self, context):
    return [(name, name, "") for name in current.guides.types] if current else []


class StageActor(Editing, bpy.types.Operator):
    bl_idname = "stage.add_actor"
    bl_label = "Add Actor"
    bl_options = {'UNDO'}

    source: StringProperty(name="Unique name")
    kind: EnumProperty(name="Type", items=types)
    location: FloatVectorProperty(size=3, subtype='TRANSLATION')
    duplicate: BoolProperty(default=False, options={'HIDDEN', 'SKIP_SAVE'})

    def invoke(self, context, event):
        self.location = context.object.location if self.duplicate else context.scene.cursor.location
        self.source = ""
        return context.window_manager.invoke_props_dialog(self)

    def draw(self, context):
        self.layout.prop(self, "source")
        if not self.duplicate:
            self.layout.prop(self, "kind")
        self.layout.prop(self, "location")

    def execute(self, context):
        handles = stage.objects(context.scene)
        if not self.source.strip() or ("things", self.source) in handles:
            self.report({'ERROR'}, "Give the actor a unique name")
            return {'CANCELLED'}
        if self.duplicate:
            doc = stage.export(current.doc, handles)
            rec = next(r for r in stage.layer(doc, "things") if stage.identity(r) == context.object["source"])
            if "id" in stage.props(rec):
                stage.put(rec, "id", self.source)
        else:
            rec = dict(properties=[dict(name="type", value=self.kind), dict(name="angle_deg", value=180)])
        x, z, y = self.location
        rec.update(name=self.source, x=z, y=-y)
        stage.put(rec, "x", x)
        order = max((o.get("order", -1) for o in handles.values()), default=-1) + 1
        obj = stage.add_thing(context.scene, rec, order)
        current.guides.actor(obj)
        select(obj)
        return {'FINISHED'}


class StageSplit(Editing, bpy.types.Operator):
    bl_idname = "stage.split"
    bl_label = "Split Edge"
    bl_description = "Split a floor or ceiling in half and select the new corner"
    bl_options = {'UNDO'}

    source: StringProperty()

    def execute(self, context):
        try:
            select(stage.split_edge(context.scene, current.doc, self.source))
        except (KeyError, ValueError) as exc:
            self.report({'ERROR'}, str(exc))
            return {'CANCELLED'}
        return {'FINISHED'}


class StageApply(Editing, bpy.types.Operator):
    bl_idname = "stage.apply"
    bl_label = "Apply to Map"
    bl_description = "Save the previewed map. Also regenerate outputs for the product map"

    def invoke(self, context, event):
        return context.window_manager.invoke_confirm(self, event)

    def execute(self, context):
        try:
            current.apply()
        except (ValueError, OSError) as exc:
            self.report({'ERROR'}, str(exc))
            return {'CANCELLED'}
        self.report({'INFO'}, f"Saved {current.sources.map}")
        return {'FINISHED'}


def frame_turn(area):
    view = area.spaces.active
    sidebar = next(r.width for r in area.regions if r.type == 'UI')
    rv = view.region_3d
    rv.view_rotation = Euler((0,0,0)).to_quaternion()
    rv.view_perspective = 'ORTHO'
    units = max(46/max(1,area.width-sidebar), 49/area.height)
    rv.view_location = (7+sidebar*units/2, 19, 1)
    rv.view_distance = units*max(area.width,area.height)*view.lens/72


class StageCamera(Editing, bpy.types.Operator):
    bl_idname = "stage.camera"
    bl_label = "Switch Camera Preview"
    bl_description = "Show the shop turn handles and play the follow camera, or restore free inspection"

    active: BoolProperty(default=True)

    def execute(self, context):
        if self.active and not camera.paths(current.doc):
            self.report({'ERROR'}, "This map has no camera path")
            return {'CANCELLED'}
        current.playing = False
        context.scene.stage_camera.active = self.active
        # Isolate the diagram so a drag cannot select a sector behind it.
        for ob in context.scene.objects:
            if ob.get("role") in camera.ROLES:
                continue
            if self.active and ob.visible_get():
                current.hidden.add(ob.name)
                ob.hide_set(True)
            elif not self.active and ob.name in current.hidden:
                ob.hide_set(False)
        if not self.active:
            current.hidden.clear()
        camera.visible(context.scene, self.active)
        if self.active:
            select(find("rail","left.1"))
        else:
            select(find("eye","Preview"))
        for area in context.screen.areas:
            if area.type != 'VIEW_3D':
                continue
            if self.active:
                frame_turn(area)
            else:
                area.spaces.active.region_3d.view_rotation = Euler((0.68,0,0.24)).to_quaternion()
                frame_profile(area,next(r.width for r in area.regions if r.type == 'UI'))
        return {'FINISHED'}


def walks(route):
    if current.good:
        return current.good.world["camera_routes"]
    return [dict(name="Main", indices=list(range(len(route))))]


class StageTurn(Editing, bpy.types.Operator):
    bl_idname = "stage.turn"
    bl_label = "Edit Turn"
    bl_options = {'UNDO'}
    index: IntProperty(min=0)
    branch: IntProperty(default=-1)

    def execute(self, context):
        scene = context.scene
        doc = stage.export(current.doc, stage.objects(scene))
        route = camera.paths(doc)
        choices = walks(route)
        preview = scene.stage_camera
        branch = self.branch if self.branch >= 0 else preview.branch
        if branch >= len(choices) or self.index not in choices[branch]["indices"]:
            return {'CANCELLED'}
        preview.branch = branch
        indices = choices[branch]["indices"]
        for ob in list(scene.objects):
            if ob.get("role") in camera.ROLES:
                scene.collection.objects.unlink(ob)
        camera.populate(scene, doc, self.index)
        camera.visible(scene, True)
        select(find("rail","left.1"))
        current.playing = False
        z = sum(route[self.index]["travel"])/2
        # Play contiguous turns together. A gap can contain a vault or combat.
        first = last = indices.index(self.index)
        spans = [route[i]["travel"] for i in indices]
        while first and spans[first-1][1] == spans[first][0]:
            first -= 1
        while last+1 < len(spans) and spans[last][1] == spans[last+1][0]:
            last += 1
        start, end = spans[first][0], spans[last][1]
        if self.branch < 0 and start < end:
            progress = 100*(z-start)/(end-start)
            scene.stage_camera.progress = 100-progress if scene.stage_camera.reverse else progress
        return {'FINISHED'}


class StagePlay(Editing, bpy.types.Operator):
    bl_idname = "stage.play"
    bl_label = "Play Crossing"

    def execute(self, context):
        current.review = None
        current.playing = not current.playing
        current.last_step = time.monotonic()
        return {'FINISHED'}


class StageKnot(Editing, bpy.types.Operator):
    bl_idname = "stage.knot"
    bl_label = "Edit Curve Knot"
    bl_description = "Insert after the selected knot or remove it. Travel is redistributed evenly"
    bl_options = {'UNDO'}

    remove: BoolProperty(default=False)

    def execute(self, context):
        if not context.object or context.object.get("role") != "rail":
            return {'CANCELLED'}
        try:
            select(camera.resize(context.scene,context.object,self.remove))
        except ValueError as exc:
            self.report({'ERROR'}, str(exc))
            return {'CANCELLED'}
        return {'FINISHED'}


class StagePick(Editing, bpy.types.Operator):
    bl_idname = "stage.pick_knot"
    bl_label = "Select Knot"
    source: StringProperty()

    def execute(self, context):
        select(find("rail",self.source))
        return {'FINISHED'}


class StageReview(Editing, bpy.types.Operator):
    bl_idname = "stage.review"
    bl_label = "Review Traversal"
    action: EnumProperty(items=[(k,k.title(),"") for k in
        ("OPEN","CLOSE","PREVIOUS","NEXT","BACK","FORWARD","ROUTE")])

    def execute(self, context):
        current.poll()
        build = current.good
        if not current.ready or not build.routes:
            return {'CANCELLED'}
        current.playing = False
        for area in context.screen.areas:
            if area.type in {'IMAGE_EDITOR','VIEW_3D'}:
                area.tag_redraw()
        if self.action == "CLOSE":
            current.review = None
            return {'FINISHED'}
        review = current.review
        route, tic = review[:2] if review else (1, 52)
        if self.action in ("OPEN", "PREVIOUS", "NEXT"):
            keys = [(i.route,i.tic) for i in build.issues]
            if keys:
                if self.action == "PREVIOUS":
                    route,tic = next((k for k in reversed(keys) if k < (route,tic)),keys[-1])
                elif self.action == "NEXT":
                    route,tic = next((k for k in keys if k > (route,tic)),keys[0])
                else:
                    route,tic = keys[0]
        elif self.action == "ROUTE":
            route = (route+1) % len(build.routes)
        else:
            tic += 1 if self.action == "FORWARD" else -1
        try:
            current.review = build.review(route,tic)
        except (OSError,ValueError) as exc:
            self.report({'ERROR'}, str(exc))
            return {'CANCELLED'}
        return {'FINISHED'}


def draw_audit(ui):
    if not current.ready:
        return
    build = current.good
    if build.audit:
        ui.label(text="Checking round trips…", icon="TIME")
    if not build.routes:
        return
    box = ui.box()
    bad = sum(not r.complete for r in build.routes.values())
    steps = sum(r.steps for r in build.routes.values())
    box.label(text=f"{len(build.routes)} trips · {steps} tics · {len(build.issues)} flagged",
              icon="ERROR" if bad or build.issues else "CHECKMARK")
    if bad:
        box.label(text=f"{bad} incomplete trips", icon="ERROR")
    review = current.review
    if not review:
        box.operator("stage.review", text="Review traversal").action = "OPEN"
        return
    route,tic = review[:2]
    lane = ("Center","Left","Right")[route//6] if route<18 else (
        "Recoil","Arch return left","Arch return right","Shutter offset","Shutter left",
        "Shutter right","Shutter return left","Shutter return right")[(route-18)//2]
    gait = ("Walk","Run","Aim")[route//2%3] if route<20 else "Walk"
    camera = "Handicam" if route%2 else "Steady"
    box.operator("stage.review", text=f"{route+1} · {lane} {gait} · {camera}  ›").action = "ROUTE"
    row = box.row(align=True)
    row.operator("stage.review", text="‹ Tic").action = "BACK"
    row.label(text=f"{tic} / {build.routes[route].steps-1}")
    row.operator("stage.review", text="Tic ›").action = "FORWARD"
    box.label(text=f"Z {review.z/256:.2f} · {review.entries} OBJ · peak row {review.cycles}")
    if build.issues:
        row = box.row(align=True)
        row.operator("stage.review", text="‹ Issue").action = "PREVIOUS"
        row.operator("stage.review", text="Issue ›").action = "NEXT"
        for i in build.issues:
            if (route,tic) != (i.route,i.tic):
                continue
            if i.samples:
                box.label(text=f"{i.samples} samples from ({i.x}, {i.y})")
                box.label(text=f"{SURFACES[i.actual]} → expected {SURFACES[i.expected]}")
            for n,label in enumerate(("Actor dropped","No actors","Rejected hit","Composition conflict",
                                      "Terminal texture", "Uncommanded movement", "Camera clearance",
                                      "Sprite projection", "Turn discontinuity", "Plane depth or texture phase",
                                      "Atlas bounds or filter band", "Forward motion stalled")):
                if i.flags & (1<<n):
                    box.label(text=label, icon="ERROR")
            break
    box.operator("stage.review", text="Return to turn preview").action = "CLOSE"


def draw_turn(ui, context):
    draw_audit(ui)
    if current.review and current.ready:
        return
    preview = context.scene.stage_camera
    box = ui.box()
    row = box.row(align=True)
    row.operator("stage.play", text="", icon="PAUSE" if current.playing else "PLAY")
    row.prop(preview, "progress", slider=True, text="")
    row.prop(preview, "rate", text="")
    box.row().prop(preview,"gait",expand=True)
    box.prop(preview,"runner",slider=True)
    row = box.row(align=True)
    row.prop(preview,"handheld",toggle=True)
    row.prop(preview,"reverse",toggle=True)
    box.prop(preview,"effect",text="Impulse")
    d = current.stats
    if current.showing and d.get("duration"):
        yaw = d["heading"] + (-1 if d["mirror"] else 1)*camera.yaw(d)
        box.label(text=f"Tic {d['tic']} / {d['duration']}    Z {d['runner_z']/256:.2f}    Yaw {yaw:.1f}°")
        box.label(text=f"Pitch {d['pitch']*360/65536:.1f}°    FOV {d['fov']*360/65536:.1f}°    Horizon {d['horizon']}")
    try:
        handles = stage.objects(context.scene)
        root = handles["turn","Camera"]
        route = camera.paths(current.doc)
        choices = walks(route)
        indices = choices[preview.branch]["indices"]
        if len(choices) > 1:
            ui.label(text="Route through fork")
            grid = ui.grid_flow(columns=2, align=True)
            for branch, walk in enumerate(choices):
                op = grid.operator("stage.turn", text=walk["name"], depress=branch==preview.branch)
                op.branch = branch
                # Keep progress and prefer the same shared bend or the parallel arm.
                turns = walk["indices"]
                old = root["index"]
                pos = indices.index(old) if old in indices else 0
                op.index = old if old in turns else turns[min(pos,len(turns)-1)]
            if current.showing and d.get("duration"):
                ui.label(text="Runner room · " + current.good.sectors[d["runner_room"]])
        row = ui.grid_flow(columns=2, row_major=True, align=True)
        for i in indices:
            segment = route[i]
            name = segment.get("gate") or segment.get("room")
            row.operator("stage.turn",text=f"{i+1} · {name}",depress=i==root["index"]).index = i
        if "east_pocket" in root:
            ui.label(text="Planted left turn")
            ui.prop(root,'["duration"]',text="Turn tics")
            ui.prop(root,'["east_pocket"]',text="East display offset")
            ui.prop(root,'["south_pocket"]',text="South display offset")
        elif "end_wall" in root:
            ui.label(text="Planted right turn")
            ui.prop(root,'["duration"]',text="Turn tics")
            ui.prop(root,'["counter_x"]',text="Counter edge X")
            ui.prop(root,'["counter_z"]',text="Counter start Z")
            ui.prop(root,'["end_wall"]',text="Arcade end wall Z")
        else:
            ui.prop(root,'["mirror"]',text="Mirror turn to left")
            if "duration" in root:
                ui.prop(root,'["duration"]',text="Turn tics")
        if "duration" in root:
            ui.prop(root,'["exposure"]',text="Exposure Z")
            draft = camera.export(handles)[root["index"]]
            safe = draft["exposure"]-draft["travel"][1]
            if "end_wall" in root or "east_pocket" in root:
                ui.label(text=f"Center lane exit · {safe+620/256:.2f} units")
            else:
                ui.label(text=f"Safe exit · {safe:.2f} units  /  {safe/0.4375:.1f} sprint tics")
            ui.label(text="Return uses the opposite turn")
        for side in camera.SIDES:
            row = ui.row(align=True)
            row.label(text=side.title())
            for i in range(1,root[side]+1):
                name = f"{side}.{i}"
                row.operator("stage.pick_knot",text=str(i),depress=handles["rail",name] == context.object).source = name
        ob = context.object
        if ob and ob.get("role") == "rail":
            box = ui.box()
            box.label(text="Knot  ·  " + ob["source"].title())
            row = box.row(align=True)
            if "end_wall" in root or "east_pocket" in root:
                box.label(text="Planted turn uses yaw only")
                row.enabled=False
            row.prop(ob, "stage_right",text="Right")
            row.prop(ob, "stage_forward",text="Fwd")
            box.prop(ob, '["yaw"]', slider=True, text="Yaw °")
            row = box.row(align=True)
            row.operator("stage.knot",text="Insert",icon='ADD')
            row.operator("stage.knot",text="Remove",icon='REMOVE').remove = True
        ui.label(text="Ranges")
        for name in camera.RANGES:
            row = ui.row(align=True)
            row.label(text="Above floor" if name == "height" and root["stacked"] else name.title())
            for i in range(2):
                row.prop(handles["range",f"{name}.{i}"],"stage_value",text="")
        ui.label(text="G moves a knot or range endpoint")
    except (ValueError,KeyError):
        ui.label(text="Undo the missing or duplicate handle",icon='ERROR')


class StageModerate(Editing, bpy.types.Operator):
    bl_idname = "stage.moderate"
    bl_label = "Restore Moderate"
    bl_options = {"UNDO"}

    def execute(self, context):
        if not current.sources.room_lighting:
            return {'CANCELLED'}
        for room, level in zip(("Arcade", "Gallery", "Stockroom"), (28, 24, 20)):
            find("sector", room)["light_level"] = level
        scene = context.scene
        scene["arch_reach"], scene["shutter_reach"], scene["shadow_weight"] = 7, 5, 10
        return {'FINISHED'}


class StageLightChart(Editing, bpy.types.Operator):
    bl_idname = "stage.light_chart"
    bl_label = "View Bake"
    bl_description = "Compare the current target and the two baked plane maps in the Image Editor"
    engine: BoolProperty(default=False)

    def execute(self, context):
        current.poll()
        if not current.sources.room_lighting or not current.ready:
            return {'CANCELLED'}
        image = bpy.data.images[current.image]
        if not self.engine:
            folder = current.good.path
            chart = folder / "room-light.png"
            if not chart.exists():
                result = subprocess.run(["python3", Path(__file__).with_name("light_chart.py"), folder],
                                        capture_output=True, text=True)
                if result.returncode:
                    self.report({'ERROR'}, result.stderr.strip().splitlines()[-1])
                    return {'CANCELLED'}
            name = current.name + " · Room light"
            image = bpy.data.images.get(name)
            if image:
                image.filepath = str(chart)
                image.reload()
            else:
                image = bpy.data.images.load(str(chart))
                image.name = name
        for area in context.screen.areas:
            if area.type == 'IMAGE_EDITOR':
                area.spaces.active.image = image
                break
        return {'FINISHED'}


def draw_lighting(ui, scene):
    header, body = ui.panel("stage_room_lighting", default_closed=True)
    header.label(text="Room lighting")
    if not body:
        return
    for room in ("Arcade", "Gallery", "Stockroom"):
        body.prop(find("sector", room), '["light_level"]', text=room)
    for key, label in (("arch_reach", "Arch reach"), ("shutter_reach", "Shutter reach"),
                       ("shadow_weight", "Floor weight / 16")):
        body.prop(scene, f'["{key}"]', text=label)
    row = body.row(align=True)
    row.operator("stage.moderate")
    view = row.row(align=True)
    view.enabled = current.ready
    view.operator("stage.light_chart")
    view.operator("stage.light_chart", text="Engine").engine = True
    if current.edited_surfaces:
        body.label(text="Apply updates surfaces.json too", icon="INFO")


class StagePanel(bpy.types.Panel):
    bl_idname = "VIEW3D_PT_stage"
    bl_label = "Stage"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = 'Stage'

    def draw(self, context):
        ui = self.layout
        row = ui.row(align=True)
        row.operator("stage.open_stage", icon='FILE_FOLDER')
        if not Editing.poll(context):
            return
        save = row.row(align=True)
        save.enabled = current.ready
        save.operator("stage.save_as", text="Save As", icon='FILE_NEW')
        sources = current.sources
        ui.label(text=sources.map.name, icon='FILE')
        ui.label(text=current.status, icon='ERROR' if current.error else 'RENDER_STILL')
        if current.error:
            for line in textwrap.wrap(current.error, 36):
                ui.label(text=line)
        if current.stats and not context.scene.stage_camera.active:
            d = current.stats
            i = d["sector"]
            sector = current.good.sectors[i] if 0 <= i < len(current.good.sectors) else "Outside"
            ui.label(text=f"{sector}   Actors {d['admitted']}   Drops {d['dropped']}")
            ui.label(text=f"Rejected {d['rejected']}   Conflicts {d['conflicts']}")
        row = ui.row()
        row.enabled = current.ready and (current.draft != sources.inputs[sources.map] or current.edited_surfaces)
        row.operator("stage.apply", text="Apply + Generate" if sources.product else "Apply to Map", icon='FILE_TICK')
        if sources.room_lighting:
            draw_lighting(ui, context.scene)
        if camera.paths(current.doc):
            active = context.scene.stage_camera.active
            row = ui.row(align=True)
            row.operator("stage.camera",text="Free Eye",icon='CAMERA_DATA',depress=not active).active = False
            row.operator("stage.camera",text="Turn",icon='CURVE_DATA',depress=active).active = True
            if active:
                draw_turn(ui,context)
                return
        ui.operator("stage.add_actor", text="Add Actor at Cursor", icon='ADD')
        ui.label(text="Camera", icon='CAMERA_DATA')
        eye = next((o for o in current.scene.objects if o.get("role") == "eye"), None)
        if not eye:
            ui.label(text="Undo deletion of the preview eye")
            return
        ui.prop(eye, "location", text="Eye")
        for key in ("pitch_deg", "fov_deg", "shadows"):
            ui.prop(eye, f'["{key}"]', text={"pitch_deg": "Pitch °", "fov_deg": "FOV °", "shadows": "Shadows"}[key])
        doc = current.doc
        for group in ("spawns", "camera-probes"):
            layout = ui
            if len(stage.layer(doc, group)) > 6:
                header, layout = ui.panel("stage_" + group, default_closed=True)
                header.label(text=group.replace("-", " ").title())
                if not layout:
                    continue
            grid = layout.grid_flow(columns=2, row_major=True)
            for name, _ in stage.markers(doc, group):
                button = grid.operator("stage.view", text=name, icon='USER' if group == "spawns" else 'CAMERA_DATA')
                button.role, button.source = group, name
        obj = context.object
        if not obj or "role" not in obj or obj == eye:
            return
        ui.separator()
        ui.label(text=obj.name)
        if obj["role"] != "sector":
            ui.operator("stage.move")
        if obj["role"] == "things":
            ui.operator("stage.add_actor", text="Duplicate Actor").duplicate = True
        for key in ("type", "light_level", "left_wall", "right_wall", "fov_deg", "pitch_deg",
                    "angle_deg", "patrol_half_width", *stage.MOTION):
            if key in obj:
                ui.prop(obj, f'["{key}"]', text=key.replace("_", " ").title())
        if obj["role"] == "sector":
            for i, line in enumerate(stage.layer(doc, "linedefs")):
                if f"cover_{i}" in obj:
                    box = ui.box()
                    box.label(text=stage.identity(line) + " · near, far, both or none")
                    for key in stage.COVER:
                        box.prop(obj, f'["{key}_{i}"]', text=key.title())
            for i, side in enumerate(stage.layer(doc, "sidedefs")):
                if f"face_{i}" in obj:
                    p = stage.props(side)
                    row = ui.row(align=True)
                    row.prop(obj, f'["face_{i}"]', text=p["linedef"] + " " + p["side"])
                    material = current.guides.faces.get(obj[f"face_{i}"], {})
                    if material.get("kind") in {"floor", "ceiling"}:
                        row.operator("stage.split", text="", icon='ADD').source = p["linedef"]


CLASSES = (camera.Preview, StageOpen, StageSaveAs, StageMove, StageView, StageActor, StageSplit,
           StageApply, StageCamera, StageTurn, StagePlay, StageReview, StagePick, StageKnot, StageModerate, StageLightChart, StagePanel)


def draw_overlay():
    overlay.draw(current)


def draw_engine_image():
    overlay.draw_image(current)


def register():
    global _draw, _image_draw
    for cls in CLASSES:
        bpy.utils.register_class(cls)
    bpy.types.Scene.stage_camera = PointerProperty(type=camera.Preview)
    bpy.types.Object.stage_value = FloatProperty(get=camera.range_value, set=camera.set_range, precision=3)
    bpy.types.Object.stage_right = FloatProperty(
        get=lambda ob: camera.point(ob)[0], min=-2, max=4, precision=3,
        set=lambda ob,v: setattr(ob.location,"x",camera.CX+camera.SCALE*v))
    bpy.types.Object.stage_forward = FloatProperty(
        get=lambda ob: camera.point(ob)[1], min=-4, max=2, precision=3,
        set=lambda ob,v: setattr(ob.location,"y",camera.CY+camera.SCALE*v))
    if not bpy.app.background:
        _draw = bpy.types.SpaceView3D.draw_handler_add(draw_overlay, (), 'WINDOW', 'POST_PIXEL')
        _image_draw = bpy.types.SpaceImageEditor.draw_handler_add(draw_engine_image, (), 'WINDOW', 'POST_PIXEL')
    bpy.app.handlers.load_pre.append(stop)
    bpy.app.handlers.undo_post.append(undo)
    bpy.app.handlers.redo_post.append(undo)
    atexit.register(stop)


def unregister():
    global _draw, _image_draw
    stop()
    if _draw is not None:
        bpy.types.SpaceView3D.draw_handler_remove(_draw, 'WINDOW')
        bpy.types.SpaceImageEditor.draw_handler_remove(_image_draw, 'WINDOW')
        _draw = _image_draw = None
    del bpy.types.Scene.stage_camera
    del bpy.types.Object.stage_value
    del bpy.types.Object.stage_right
    del bpy.types.Object.stage_forward
    atexit.unregister(stop)
    bpy.app.handlers.load_pre.remove(stop)
    bpy.app.handlers.undo_post.remove(undo)
    bpy.app.handlers.redo_post.remove(undo)
    for cls in reversed(CLASSES):
        bpy.utils.unregister_class(cls)
