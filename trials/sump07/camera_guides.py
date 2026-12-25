"""Packed Sump 07 stage meshes shared by the Blender camera studies."""
from pathlib import Path

import bpy

from tools.stage_designer import geometry, stage
from tools.stage_designer.sources import Sources

here = Path(__file__).resolve().parent
root = here.parents[1]


def link(collection,name,data=None):
    obj = bpy.data.objects.new(name,data)
    collection.objects.link(obj)
    return obj


def guides():
    collection = bpy.data.collections.new("Sump 07   /   Spawn guides")
    src = Sources(root,here/"shift.json")
    handles = {}
    for group,role in (("sectors","sector"),("things","things")):
        for row in stage.layer(src.doc,group):
            name = stage.identity(row)
            obj = link(collection,name,bpy.data.meshes.new(name))
            handles[role,name] = obj
            if role == "things":
                props = stage.props(row)
                obj["type"],obj["angle_deg"] = props["type"],props["angle_deg"]
                obj.location = props["x"],row["x"],-row["y"]
    geometry.Guides(src).update(src.doc,handles)
    for im in bpy.data.images:
        if im.filepath and Path(im.filepath) in {*src.sheets.values(),src.sprite}:
            im.pack()
    return collection,handles
