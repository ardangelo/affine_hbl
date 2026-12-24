"""Repository-local Blender add-on. Both the sidebar and batch scripts use these operations."""
import atexit
from pathlib import Path
import textwrap

import bpy
from bpy.props import BoolProperty, EnumProperty, FloatVectorProperty, StringProperty
from mathutils import Euler, Vector

from . import stage
from .session import Session
from .sources import PRODUCT

bl_info = {"name": "Stage Designer", "version": (1, 0, 0),
           "blender": (4, 3, 0), "category": "3D View"}
ROOT = Path(__file__).resolve().parents[2]
current = None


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
    if bpy.context.scene == current.scene and bpy.context.mode == 'OBJECT' and current.poll():
        for area in bpy.context.screen.areas:
            if area.type in {'IMAGE_EDITOR', 'VIEW_3D'}:
                area.tag_redraw()
    return 0.04


def show_panel():
    if current and bpy.context.scene == current.scene:
        for area in bpy.context.screen.areas:
            if area.type == 'VIEW_3D':
                region = next(r for r in area.regions if r.type == 'UI')
                if region.width > 1:
                    region.active_panel_category = "Stage"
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
        if current.stats:
            d = current.stats
            i = d["sector"]
            sector = current.good.sectors[i] if 0 <= i < len(current.good.sectors) else "Outside"
            ui.label(text=f"{sector}   Actors {d['admitted']}   Drops {d['dropped']}")
            ui.label(text=f"Rejected {d['rejected']}   Conflicts {d['conflicts']}")
        row = ui.row()
        row.enabled = current.ready and current.draft != sources.inputs[sources.map]
        row.operator("stage.apply", text="Apply + Generate" if sources.product else "Apply to Map", icon='FILE_TICK')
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


CLASSES = StageOpen, StageSaveAs, StageMove, StageView, StageActor, StageSplit, StageApply, StagePanel


def register():
    for cls in CLASSES:
        bpy.utils.register_class(cls)
    bpy.app.handlers.load_pre.append(stop)
    bpy.app.handlers.undo_post.append(undo)
    bpy.app.handlers.redo_post.append(undo)
    atexit.register(stop)


def unregister():
    stop()
    atexit.unregister(stop)
    bpy.app.handlers.load_pre.remove(stop)
    bpy.app.handlers.undo_post.remove(undo)
    bpy.app.handlers.redo_post.remove(undo)
    for cls in reversed(CLASSES):
        bpy.utils.unregister_class(cls)
