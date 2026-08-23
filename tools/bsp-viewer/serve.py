#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import sys
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

ROOT = Path(__file__).resolve().parents[2]
DIST = Path(__file__).parent / "dist"
sys.path.insert(0, str(ROOT))
from tools.compile_map import MapError, compile_map  # noqa: E402


class Handler(SimpleHTTPRequestHandler):
    server: "ViewerServer"

    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(DIST), **kwargs)

    def do_GET(self):
        parsed = urlparse(self.path)
        if parsed.path == "/api/map":
            requested = parse_qs(parsed.query).get("name", [self.server.default_map.stem])[0]
            candidate = self.server.default_map.parent / f"{requested}.json"
            map_path = candidate if candidate.is_file() else self.server.default_map
            try:
                payload = json.dumps(compile_map(map_path, self.server.assets), sort_keys=True).encode()
                self.send_response(200); self.send_header("Content-Type", "application/json")
            except MapError as error:
                payload = json.dumps({"error": str(error)}).encode()
                self.send_response(422); self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(payload))); self.end_headers(); self.wfile.write(payload)
            return
        if parsed.path != "/" and not (Path(self.directory) / parsed.path.lstrip("/")).is_file():
            self.path = "/index.html"
        super().do_GET()


class ViewerServer(ThreadingHTTPServer):
    def __init__(self, address, handler, default_map: Path, assets: Path):
        super().__init__(address, handler); self.default_map = default_map; self.assets = assets


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--map", type=Path, required=True)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=4173)
    args = parser.parse_args()
    missing = [path.name for path in (DIST / "index.html", DIST / "core.wasm") if not path.is_file()]
    if missing:
        parser.error(f"viewer bundle missing {', '.join(missing)}; run `make viewer` first")
    compile_map(args.map, args.assets)
    server = ViewerServer((args.host, args.port), Handler, args.map.resolve(), args.assets.resolve())
    print(f"BSP viewer http://{args.host}:{args.port} map={args.map}", flush=True)
    try: server.serve_forever()
    except KeyboardInterrupt: pass
    finally: server.server_close()


if __name__ == "__main__": main()
