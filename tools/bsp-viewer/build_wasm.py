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
           str(viewer / "viewer_core.cpp"), *(str(root / path) for path in
               (root / "game/core.sources").read_text().splitlines()),
           str(root / "game/render/SoftwareRenderer.cpp"), "-sSTANDALONE_WASM", "--no-entry",
           "-Wl,--export=previewProfileHash", "-Wl,--export=renderPreview", "-Wl,--export=previewFrameAddress",
           "-Wl,--export=previewDiagnosticsAddress",
           "-Wl,--export=previewSpriteDiagnosticsAddress", "-Wl,--export-memory",
           "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics", "-o", str(output)]
subprocess.run(command, check=True)
