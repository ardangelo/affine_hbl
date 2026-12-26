"""Adapt devkitARM's stock GBA cartridge linker script for the renderer."""
from pathlib import Path
import sys


def adapt(script):
    # The stock wildcard consumes all numbered overlays before OVERLAY,
    # and charges their maximum (instead of their sum) to ROM. Keep cold
    # functions in their audited EWRAM section inside the CRT copy range.
    replacements = [
        ("*iwram.*(.text* .data*)", "*iwram.*(.text*)"),
        ("*(.iwram .iwram*)", "*(.iwram)"),
        ("(__iwram_overlay_end - __iwram_overlay_start)",
         " + ".join(f"SIZEOF(.iwram{i})" for i in range(10))),
        ("*(.ewram*)", """*(.ewram)
        . = ALIGN(4);
    } >ewram = 0xff
    .ewram.slow ALIGN(4) : AT (__ewram_lma + SIZEOF(.ewram))
    {
        *(.ewram.slow)"""),
        ("__pad_lma = __ewram_lma + SIZEOF(.ewram);",
         "__pad_lma = LOADADDR(.ewram.slow) + SIZEOF(.ewram.slow);"),
    ]
    for old, new in replacements:
        if script.count(old) != 1:
            raise ValueError(f"unsupported devkitARM gba_cart.ld at {old}")
        script = script.replace(old, new)
    return script


if __name__ == "__main__":
    source, output = map(Path, sys.argv[1:])
    output.mkdir(parents=True, exist_ok=True)
    (output / 'shop.ld').write_text(adapt((source/'gba_cart.ld').read_text()))
    specs = (source/'gba.specs').read_text()
    if specs.count('gba_cart.ld%s') != 1:
        raise ValueError("unsupported devkitARM gba.specs")
    (output/'shop.specs').write_text(specs.replace('gba_cart.ld%s', str(output/'shop.ld')))
