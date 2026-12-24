"""Run in Blender after 'make -f trials/sump07/Makefile check'."""
import sys
from pathlib import Path

import bpy

here = Path(__file__).resolve().parent
root = here.parents[1]
out = root / "build/sump07"
sys.path.insert(0, str(root))
from tools import stage_designer as designer

designer.register()
try:
    session = designer.open_stage(here/"shift.json")
    source = (here/"shift.json").read_bytes()
    initial = session.validate()
    assert session.draft == source
    assert initial == (out/"editor-spawn.rgba").read_bytes()
    for name, probe in designer.stage.markers(session.doc, "camera-probes"):
        bpy.ops.stage.view(role="camera-probes",source=name)
        frame = session.validate()
        assert session.good.sectors[session.stats["sector"]] == designer.stage.props(probe)["expect_sector"]
        assert not any(session.stats[k] for k in ("rejected","conflicts","dropped")), session.stats
        if name == "Left lane":
            assert frame == (out/"editor-aligned.rgba").read_bytes()
        if name == "Near portal":
            assert frame == (out/"editor-portal.rgba").read_bytes()
        if name == "Second post":
            assert frame == (out/"editor-second.rgba").read_bytes()
        print(name, session.stats, flush=True)
    bpy.ops.stage.view()
    bpy.ops.stage.move(role="things",source="Lookout",location=(0,14,-3))
    assert session.validate() != initial
    bpy.ops.stage.move(role="things",source="Lookout",location=(-3,14,-3))
    assert session.validate() == initial and session.draft == source
    print("Stage Designer agrees with gameplay at spawn, alignment, gate and second post",flush=True)
finally:
    designer.unregister()
