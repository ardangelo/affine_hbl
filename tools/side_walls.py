"""Generate two 1D material profiles for the wall rasterizer.

Coordinates repeat after four units (128 phases). The low two bits of each
nibble encode the stone shade, the high two modulate it with grain. The two
profiles combine by AND, so a vertical joint affects only alternate courses.
"""

from pathlib import Path


def color(y):
    phase = y % 64
    if phase < 6:
        return 0
    if phase < 10:
        return 3
    if phase < 14:
        return 2
    grain = (0, 4, 8, 12, 8, 0, 4, 12, 0, 8, 0, 4, 12, 4, 0, 8)
    return (1 if y % 128 < 64 else 2) | grain[(y // 8) % 16]


def joint(z):
    # Reflect around the joint at phase 3 so both pitch directions
    # can use the same slope table.
    distance = abs((z + 61) % 128 - 64)
    if distance <= 3:
        return 2
    if distance >= 61:
        return 1
    grain = (0, 12, 0, 4, 0, 0, 8, 0)
    return 3 | grain[distance // 8]


if __name__ == "__main__":
    lines = ["#pragma once", "#include <cstdint>", "namespace stone {"]
    for name, sample in (("course", color), ("joint", joint)):
        lines.append(f"inline constexpr uint8_t {name}[] = {{")
        for i in range(0, 128, 16):
            lines.append("    " + ", ".join(str(sample(j)) for j in range(i, i + 16)) + ",")
        lines.append("};")
    lines.append("}")
    path = Path(__file__).resolve().parents[1] / "game/generated/wall_runs.gen.hpp"
    path.write_text("\n".join(lines) + "\n")
