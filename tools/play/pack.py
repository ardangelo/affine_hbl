"""Embed the standalone Wasm. No server or external dependencies at play time."""
import base64
from pathlib import Path

here = Path(__file__).resolve().parent
output = here.parents[1] / "build/shop"
code = base64.b64encode((output/"shop.wasm").read_bytes()).decode()
(output/"LastCopy.html").write_text((here/"play.html").read_text().replace("@@WASM@@",code))
