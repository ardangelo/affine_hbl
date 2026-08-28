#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
cd "$root"

make viewer
exec python3 tools/bsp-viewer/serve.py \
    --map "${VIEWER_MAP:-maps/doorway.json}" \
    --assets "${VIEWER_ASSETS:-maps/demo-assets.json}" \
    "$@"
