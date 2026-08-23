#!/usr/bin/env python3
"""Run Tiled headlessly for deterministic export or validation."""
import os
import subprocess
import sys

environment = os.environ.copy()
environment["QT_QPA_PLATFORM"] = "offscreen"
raise SystemExit(subprocess.call([environment.get("TILED", "tiled"), *sys.argv[1:]], env=environment))
