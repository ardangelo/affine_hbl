"""Check the silent engine reserve and the incremental cost of a radio variant."""
from pathlib import Path
import re
import subprocess
import sys

from tools import audio_budget


def audit(name):
    root = Path("build/audio") / name
    cmd = [sys.executable, "tools/check_gba_link.py", "--turn-overlay"]
    if name == "base":
        cmd.append("--audio")
    for ext in ("gba", "elf", "map"):
        cmd.extend(["--rom" if ext == "gba" else "--"+ext, root/("main."+ext)])
    output = subprocess.check_output(cmd, text=True)
    print(name, output)
    if name != "base":
        symbols = subprocess.check_output(["arm-none-eabi-objdump", "-tC", root/"main.elf"], text=True)
        for section, names in {
            ".iwram": ("(anonymous namespace)::listen", "pearl::tick", "pearl::refill",
                       "pearl::stop", "pearl::play", "pearl::update"),
            ".ewram.slow": ("pearl::phrase", "pearl::activate"),
        }.items():
            for symbol in names:
                pattern = rf"\s{re.escape(section)}\s+[0-9a-f]+ {re.escape(symbol)}\("
                if not re.search(pattern, symbols):
                    raise SystemExit(f"expected {symbol} in {section}")
    return {key: int(value) for key, value in re.findall(r"(\w+)=(\d+)", output)}


def check_cost(base, trial):
    for field, limit in (("ewramBytes", audio_budget.EWRAM_BYTES),
                         ("iwramPeakBytes", audio_budget.IWRAM_BYTES)):
        delta = trial[field] - base[field]
        print("Radio", field, delta, "remaining", limit-delta)
        if delta > limit or (field == "ewramBytes" and delta <= 0):
            raise SystemExit(f"Radio {field} delta {delta} outside budget of {limit} bytes")


if __name__ == "__main__":
    check_cost(audit("base"), audit(sys.argv[1] if len(sys.argv) > 1 else "radio"))
