#!/usr/bin/env python3
import os
import subprocess
from pathlib import Path

viewer = Path(__file__).resolve().parent
root = viewer.parents[1]
output = viewer / "public" / "core.wasm"
output.parent.mkdir(exist_ok=True)
compiler = os.environ.get("EMCC", "emcc")
command = [compiler, "-std=c++17", "-O3", "-I", str(root),
           str(viewer / "viewer_core.cpp"), str(root / "game/World.cpp"),
           str(root / "game/World.iwram.cpp"), str(root / "game/BSP.iwram.cpp"),
           str(root / "game/Sprites.cpp"), str(root / "game/SideWalls.cpp"), str(root / "game/Portal.cpp"), str(root / "game/SoftwareRenderer.cpp"),
           str(root / "math/division.iwram.cpp"), "-sSTANDALONE_WASM", "--no-entry",
           "-Wl,--export=renderPreview", "-Wl,--export=previewFrameAddress",
           "-Wl,--export=previewDiagnosticsAddress",
           "-Wl,--export=previewSpriteDiagnosticsAddress", "-Wl,--export-memory",
           "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics", "-o", str(output)]
subprocess.run(command, check=True)
