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
    # Inspection resolves palette rows after the actor pass. Give that
    # phase the full overlay base before the turn prefix and its banks.
    lighting = ".iwram8 { *(.iwram8) . = ALIGN(4);}"
    if script.count(lighting) != 1 or script.count(".iwram2 {") != 1:
        raise ValueError("missing cartridge lighting overlay boundary")
    script = script.replace(lighting, "").replace(".iwram2 {", lighting + "\n\t\t.iwram2 {")
    # Let flat views copy just the near-floor prefix. The grade walk
    # follows at a word boundary and is loaded only on a graded view.
    floor = ".iwram6 { *(.iwram6) . = ALIGN(4);}"
    if script.count(floor) != 1:
        raise ValueError("missing cartridge floor overlay")
    script = script.replace(floor, """.iwram6 {
            *(.iwram6) . = ALIGN(4); __flat_end = .;
            *(.iwram6.grades) . = ALIGN(4);
        }""").replace("__iwram_overlay_end =", """
    __load_flat_end = LOADADDR(.iwram6) + (__flat_end - ADDR(.iwram6));
    __iwram_overlay_end =""")
    return cover_overlays(script)


def cover_overlays(script):
    # Only one bank renders per frame. The shared turn prefix stays live
    # while either cover kernel occupies the bytes immediately after it.
    anchor = ".iwram3 {"
    if script.count(anchor) != 1:
        raise ValueError("missing turn overlay boundary")
    return script.replace(anchor, """} >iwram = 0xff
    __phase_end = . ;
    __cover_start = ADDR(.iwram2) + SIZEOF(.iwram2);
    OVERLAY (ADDR(.iwram2) + SIZEOF(.iwram2)) : NOCROSSREFS AT (LOADADDR(.iwram2) + SIZEOF(.iwram2))
    {
        .iwram3 {""").replace("__iwram_overlay_end =", ". = MAX(., __phase_end);\n    __iwram_overlay_end =")


if __name__ == "__main__":
    source, output = map(Path, sys.argv[1:])
    output.mkdir(parents=True, exist_ok=True)
    (output / 'shop.ld').write_text(adapt((source/'gba_cart.ld').read_text()))
    specs = (source/'gba.specs').read_text()
    if specs.count('gba_cart.ld%s') != 1:
        raise ValueError("unsupported devkitARM gba.specs")
    (output/'shop.specs').write_text(specs.replace('gba_cart.ld%s', str(output/'shop.ld')))
