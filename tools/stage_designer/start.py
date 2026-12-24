"""Start in a fresh Blender or run from Blender's text editor with a saved file path."""
from pathlib import Path
import sys

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools import stage_designer

bpy.context.preferences.view.show_splash = False
stage_designer.register()
if "--" in sys.argv:
    stage_designer.open_stage(sys.argv[sys.argv.index("--") + 1])
else:
    stage_designer.open_stage()
