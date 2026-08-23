#!/usr/bin/env python3
"""Audit the linked GBA image for freestanding and memory-placement invariants."""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

IWRAM_LIMIT = 28 * 1024
FORBIDDEN = (
    r"(?:^|\s)-lm(?:\s|$)", r"\b(?:sinf?|cosf?|tanf?|atan2f?|sqrtf?|powf?)\b",
    r"\b__aeabi_(?:f|d)[a-z0-9_]*\b", r"\b__aeabi_(?:lmul|ldivmod|uldivmod)\b",
    r"\b(?:malloc|calloc|realloc|free|_Zn[aw]|_Zd[al]|operator new|operator delete)\b",
    r"\b(?:printf|fprintf|sprintf|snprintf|puts|putchar|iostream|locale|vformat)\b",
)
REQUIRED_IWRAM = (r"^tan_approx$", r"^sec_approx$", r"^_cordic_atan2$", r"isr::handler", r"World::Render", r"frames::published")


def run(*argv: str) -> str:
    proc = subprocess.run(argv, check=False, text=True, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT)
    if proc.returncode:
        raise RuntimeError(f"{' '.join(argv)} failed ({proc.returncode}):\n{proc.stdout}")
    return proc.stdout


def section_sizes(objdump: str, elf: Path) -> dict[str, int]:
    text = run(objdump, "-h", str(elf))
    result: dict[str, int] = {}
    for line in text.splitlines():
        match = re.match(r"\s*\d+\s+(\S+)\s+([0-9a-fA-F]+)\s+", line)
        if match:
            result[match.group(1)] = int(match.group(2), 16)
    return result


def symbols(objdump: str, elf: Path) -> list[tuple[int, str, str]]:
    result: list[tuple[int, str, str]] = []
    for line in run(objdump, "-t", "-C", str(elf)).splitlines():
        match = re.match(r"^([0-9a-fA-F]+)\s+.*?\s(\.\S+)\s+([0-9a-fA-F]+)\s+(.+)$", line)
        if match:
            result.append((int(match.group(1), 16), match.group(2), match.group(4)))
    return result


def instruction_cost(mnemonic: str) -> int:
    """ARM7TDMI sequential-IWRAM cost including the taken-path refill."""
    op = mnemonic.split(".", 1)[0]
    if op in {"b", "bl", "bx", "blx"} or op.startswith("b"):
        return 3
    if op.startswith(("ldm", "stm")):
        return 3
    if op.startswith(("ldr", "str", "swp")):
        return 2
    if op.startswith(("mul", "mla")):
        return 5
    return 1


def irq_overhead(objdump: str, elf: Path) -> int:
    """Derive a conservative worst linked libgba dispatcher route from its instructions."""
    dump = run(objdump, "-d", "-C", str(elf))
    functions: dict[str, list[str]] = {}
    current: str | None = None
    for line in dump.splitlines():
        header = re.match(r"^[0-9a-fA-F]+ <(.+)>:$", line)
        if header:
            current = header.group(1)
            functions[current] = []
            continue
        insn = re.match(r"^\s*[0-9a-fA-F]+:\s+(?:[0-9a-fA-F]{2,8}\s+)+([a-zA-Z][a-zA-Z0-9.]*)", line)
        if current and insn:
            functions[current].append(insn.group(1).lower())
    candidates = [(name, body) for name, body in functions.items()
                  if re.search(r"(?:^|::)(?:IntrMain|irq.*dispatcher|irq.*handler)$", name, re.I)]
    if not candidates:
        raise ValueError("linked libgba IRQ dispatcher symbol not found")
    # All instructions are charged once. This is exact for straight-line dispatchers and a
    # safe upper bound when libgba uses conditional skips; the emitted value comes from the
    # linked instructions rather than a fixed dispatcher constant.
    return max(sum(instruction_cost(op) for op in body) for _, body in candidates)


def audit(args: argparse.Namespace) -> list[str]:
    elf = Path(args.elf)
    map_path = Path(args.map)
    if not elf.is_file() or not map_path.is_file():
        return [f"missing link artifact: {elf if not elf.is_file() else map_path}"]
    errors: list[str] = []
    sections = section_sizes(args.objdump, elf)
    iwram = sum(size for name, size in sections.items() if "iwram" in name.lower())
    if iwram > IWRAM_LIMIT:
        errors.append(f"IWRAM {iwram} exceeds {IWRAM_LIMIT} bytes")
    map_text = map_path.read_text(errors="replace")
    for line in map_text.splitlines():
        if re.search(r"\.(?:preinit|init|fini)_array\s+0x[0-9a-fA-F]+\s+0x[0-9a-fA-F]+\s+\S+", line) \
                and not re.search(r"crt(?:begin|end).*\.o", line):
            errors.append(f"project dynamic initializer: {line.strip()}")

    # CRT-owned empty/init sentinels are permitted; project constructors are not.
    sym = symbols(args.objdump, elf)
    haystack = map_text + "\n" + "\n".join(name for _, _, name in sym)
    for pattern in FORBIDDEN:
        if re.search(pattern, haystack, re.I):
            errors.append(f"forbidden linked reference matches {pattern}")

    for pattern in REQUIRED_IWRAM:
        matches = [(section, name) for _, section, name in sym if re.search(pattern, name)]
        if not matches:
            errors.append(f"required symbol missing: {pattern}")
        elif any("iwram" not in section.lower() for section, _ in matches):
            errors.append(f"required symbol outside IWRAM: {pattern}")

    for pattern in (r"frames::build", r"gameStorage", r"rendererDiagnostics"):
        matches = [(address, section) for address, section, name in sym if re.search(pattern, name)]
        if not matches:
            errors.append(f"required EWRAM symbol missing: {pattern}")
        elif any(not (0x02000000 <= address < 0x02040000) for address, _ in matches):
            errors.append(f"required symbol outside EWRAM: {pattern}")

    try:
        overhead = irq_overhead(args.objdump, elf)
        print(f"hblankIrqOverheadCycles={overhead}")
    except ValueError as exc:
        errors.append(str(exc))
    print(f"iwramBytes={iwram}")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--elf", required=True)
    parser.add_argument("--map", required=True)
    parser.add_argument("--objdump", default="arm-none-eabi-objdump")
    args = parser.parse_args()
    try:
        errors = audit(args)
    except (OSError, RuntimeError, ValueError) as exc:
        print(f"check-gba-link: {exc}", file=sys.stderr)
        return 2
    for error in errors:
        print(f"check-gba-link: {error}", file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
