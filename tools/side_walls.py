"""Compile packed 4bpp material samples for the wall rasterizer.

Coordinates repeat after four units (128 phases). The low two bits of each
nibble encode the stone shade, the high two modulate it with grain. The two
tables combine by AND, so a vertical joint affects only alternate courses.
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
    # can use the same 41 slopes.
    distance = abs((z + 61) % 128 - 64)
    if distance <= 3:
        return 2
    if distance >= 61:
        return 1
    grain = (0, 12, 0, 4, 0, 0, 8, 0)
    return 3 | grain[distance // 8]


def runs(sample, maximum):
    # The center falls between the fourth and fifth samples.
    # A step is 1/128 unit, while a phase is 1/32 unit.
    for step in range(maximum + 1):
        for center in range(128):
            yield sum(sample(center + ((2 * i - 7) * step + 4) // 8) << (4 * i)
                      for i in range(8))


if __name__ == "__main__":
    lines = ["#pragma once", "#include <cstdint>", "namespace masonry {"]
    for name, sample, maximum in (("course", color, 80), ("joint", joint, 40)):
        lines.append(f"inline constexpr uint32_t {name}[] = {{")
        words = list(runs(sample, maximum))
        for i in range(0, len(words), 8):
            lines.append("    " + ", ".join(hex(n) for n in words[i:i + 8]) + ",")
        lines.append("};")
    lines.append("}")
    output = Path(__file__).resolve().parents[1] / "game/generated/wall_runs.gen.hpp"
    output.write_text("\n".join(lines) + "\n")
