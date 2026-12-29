"""Embed the standalone Wasm. No server or external dependencies at play time."""
import base64
import json
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
sys.path.insert(0,str(here.parents[1]))
from tools.audio import fire

output = here.parents[1] / "build/shop"
code = base64.b64encode((output/"shop.wasm").read_bytes()).decode()
def clips(names):
    return json.dumps([base64.b64encode(fire.raw(fire.pcm(name))).decode() for name in names])

html = (here/"play.html").read_text().replace("@@WASM@@",code)
(output/"LastCopy.html").write_text(html.replace("@@FIRE@@",clips(fire.GUNS))
                                      .replace("@@RELOAD@@",clips(fire.RELOADS))
                                      .replace("@@RATE@@",str(fire.RATE)))
