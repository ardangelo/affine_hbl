#!/usr/bin/env python3
"""Audit the linked GBA image for freestanding and memory-placement invariants."""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

if __package__:
    from . import audio_budget
else:
    import audio_budget

IWRAM_LIMIT = 28 * 1024
FORBIDDEN = (
    r"(?:^|\s)-lm(?:\s|$)", r"\b(?:sinf?|cosf?|tanf?|atan2f?|sqrtf?|powf?)\b",
    r"\b__aeabi_(?:f|d)[a-z0-9_]*\b", r"\b__aeabi_(?:lmul|ldivmod|uldivmod)\b",
    r"\b(?:malloc|calloc|realloc|free|_Zn[aw]|_Zd[al]|operator new|operator delete)\b",
    r"\b(?:printf|fprintf|sprintf|snprintf|puts|putchar|iostream|locale|vformat)\b",
)
REQUIRED_IWRAM = (r"^tan_approx$", r"^sec_approx$", r"^_cordic_atan2$",
                  r"^fixedRatioQ16$", r"^normalizedRatioQ16$",
                  r"^divideSpan16$", r"World::Render", r"::onVBlank\(",
                  r"::programDisplayedFrame\(")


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
        match = re.match(r"^([0-9a-fA-F]+)\s+.*?\s(\.\S+|\*ABS\*)\s+([0-9a-fA-F]+)\s+(.+)$", line)
        if match:
            result.append((int(match.group(1), 16), match.group(2), match.group(4)))
    return result


def iwram_peak(section_total, sections, addresses):
    # The section sum omits alignment gaps before the overlay. Charge through
    # the last byte of the largest live image, including resident data.
    end = max((start + sections[name] - 0x03000000 for name, start in addresses.items()), default=0)
    return max(section_total, end)


def check_reserve(errors, memory, free, reserve):
    if reserve < 0 or free < reserve:
        errors.append(f"{memory} reserve of {reserve} bytes invalid with {free} bytes free")


def audit(args: argparse.Namespace) -> list[str]:
    elf = Path(args.elf)
    map_path = Path(args.map)
    if not elf.is_file() or not map_path.is_file():
        return [f"missing link artifact: {elf if not elf.is_file() else map_path}"]
    errors: list[str] = []
    sections = section_sizes(args.objdump, elf)
    # GNU ld overlays occupy the same VMA. Verify the shared address
    # and all load images before charging the largest resident extent.
    sym = symbols(args.objdump, elf)
    cartridge = any(name == "_start" and addr == 0x08000000 for addr, _, name in sym)
    load_base, load_limit = (0x08000000, 0x0a000000) if cartridge else (0x02000000, 0x02040000)
    overlays = [name for name in sections if sections[name] and re.fullmatch(r"\.iwram[0-9]", name)]
    iwram = sum(size for name, size in sections.items()
                if "iwram" in name.lower() and name not in overlays)
    turn = getattr(args, "turn_overlay", False)
    longplay = getattr(args, "longplay", False)
    if longplay:
        lma = next((addr for addr, _, name in sym if name == "__iwram_lma"), None)
        for name, address in (("longplayPatches", 0x06000040), ("longplayScale", 0x0600a140),
                              ("hallInk", 0x0600c000), ("caseInk", 0x06004bc0),
                              ("rackInk", 0x060051c0), ("salesInk", 0x060057c0)):
            if not any(n == name and a == address for a, _, n in sym):
                errors.append(f"wrong VRAM slot for {name}")
        reused = sections.get(".reused", 0)
        if not lma or not (0 < reused <= sections[".iwram"]):
            errors.append("invalid resident source reuse")
        for address, section, name in sym:
            if section == ".reused" and lma and not lma <= address < lma + reused:
                errors.append(f"reused object outside resident load range: {name}")
        if any(0x08000000 <= addr < 0x0a000000 and section != "*ABS*" for addr, section, _ in sym):
            errors.append("Longplay has cartridge dependencies")
        # Slab clipping is inlined into the resident queries. Both
        # oversized sprites and cut edges still need the fast actor overlay.
        if any("::Segment::clip(" in name for _, _, name in sym):
            errors.append("expected inline segment clipping")
        for fn, target in (("projectWorldPoint(", ".ewram.slow"),
                           ("::stretch(", ".iwram1"),
                           ("::piece(", ".iwram1"), ("::boundary(", ".iwram1")):
            if not any(section == target and fn in name for _, section, name in sym):
                errors.append(f"expected {fn} in {target}")
        for fn in ("::finishRunner(", "hud::fragment(", "hud::barrel(",
                   "::Segment::test(", "::Segment::partitions(",
                   "elbow::inLane(", "elbow::constrainBoom(", "elbow::screened("):
            if not any(section == ".iwram" and fn in name for _, section, name in sym):
                errors.append(f"expected {fn} in resident IWRAM")
        if cartridge or not turn or not any(name.startswith("turns::elbow::draw(") for _, _, name in sym):
            errors.append("Longplay requires the multiboot shop renderer")
        for name in ("generated::assets::walls::rackAccent", "generated::assets::walls::shopAccent", "generated::assets::walls::cafeAccent",
                     "generated::assets::walls::courtAccent", "generated::assets::walls::balconyAccent",
                     "generated::assets::walls::canopyAccent",
                     "rasterizeView(", "appendWalls(", "textures::storage", "textures::columns",
                     "generated::assets::walls::facadeInk", "generated::assets::walls::coverInk",
                     "generated::assets::walls::counterTop",
                     "generated::assets::walls::deliveryTop"):
            if any(symbol.startswith(name) for _, _, symbol in sym):
                errors.append(f"unexpected Longplay allocation {name}")
    if turn and ".iwram2" not in overlays:
        errors.append("missing turn overlay")
    addresses = {}
    if overlays:
        for line in run(args.objdump, "-h", str(elf)).splitlines():
            fields = line.split()
            if len(fields) >= 5 and fields[1] in overlays:
                addresses[fields[1]] = int(fields[3], 16)
                load = int(fields[4], 16)
                size = sections[fields[1]]
                if load < load_base or load + size > load_limit or (load | size) & 3:
                    errors.append(f"invalid overlay load image: {fields[1]}")
                start = addresses[fields[1]]
                if start & 3 or start < 0x03000000 or start + size > 0x03000000 + IWRAM_LIMIT:
                    errors.append(f"invalid overlay destination: {fields[1]}")
        expected = {".iwram1"} if longplay else {".iwram0", ".iwram1"}
        if turn:
            expected.add(".iwram2")
        tails = {".iwram3", ".iwram6"} if any(n.startswith("turns::elbow::draw(") for _, _, n in sym) else set()
        if tails and cartridge:
            expected.update((".iwram5", ".iwram8", ".iwram9"))
            labels = {name: addr for addr, _, name in sym if name.startswith("__")}
            actors = labels.get("__play_actors", 0)
            contacts = labels.get("__contacts_start", 0)
            start = addresses.get(".iwram1", 0)
            if not start < contacts <= start + sections.get(".iwram9", 0) <= actors:
                errors.append("invalid partner, contact or inspection overlay boundary")
            for addr, section, name in sym:
                if section == ".iwram9" and any(f in name for f in ("copyKane(", "drawKane(", "clipPartner(")):
                    if addr >= contacts:
                        errors.append(f"partner helper outside partner prefix: {name}")
                if section == ".iwram9" and any(f in name for f in ("::clipRays(", "::Mask::", "::cutGuard(")):
                    if addr < contacts:
                        errors.append(f"contact helper not loaded in solo: {name}")
                if section == ".iwram1" and name.startswith(("emitActors(", "billboardRotation(")):
                    if addr < actors:
                        errors.append(f"shared actor helper in inspection prefix: {name}")
            if not any(section == ".iwram8" and n.startswith("buildLightingOutputImpl(")
                       for _, section, n in sym):
                errors.append("expected inspection palette pass in .iwram8")
            if not any(section == ".iwram6" and "::nearFloor(" in n for _, section, n in sym):
                errors.append("expected full-detail floor overlay")
            detail = labels.get("__detail_begin", 0)
            planes = labels.get("__planes_begin", 0)
            if not addresses[".iwram6"] < detail < planes < labels.get("__flat_end",0) or (detail|planes)&3:
                errors.append("invalid floor overlay boundaries")
            for addr,section,name in sym:
                if section != ".iwram6" or "(" not in name:
                    continue
                if ("::nearFloor(" in name) != (detail <= addr < planes) or (
                        ("::planes(" in name and addr < planes) or
                        ("::projectBoxes(" in name or "::Projector::" in name) and addr >= detail):
                    errors.append(f"misplaced floor overlay routine: {name}")
        if set(addresses) != expected | tails or len({addresses.get(n) for n in expected}) != 1:
            errors.append(f"expected shared IWRAM overlays {sorted(expected | tails)}")
        for name in tails:
            if addresses.get(name) != addresses.get(".iwram2", 0) + sections.get(".iwram2", 0):
                errors.append(f"{name} does not follow turn code")
        tail = max((sections.get(n, 0) for n in tails), default=0)
        iwram += max(sections[n] + (tail if n == ".iwram2" else 0) for n in overlays if n not in tails)
    peak = iwram_peak(iwram, sections, addresses)
    free = IWRAM_LIMIT - peak
    print(f"iwramPeakBytes={peak} iwramFree={free}")
    reserve = getattr(args, "iwram_reserve", 0)
    if reserve:
        print(f"iwramReserve={reserve} iwramAfterReserve={free-reserve}")
    check_reserve(errors, "IWRAM", free, reserve)
    map_text = map_path.read_text(errors="replace")
    for line in map_text.splitlines():
        if re.search(r" load address 0x[0-9a-fA-F]+$", line):
            continue  # Output section summary, not an object file.
        if re.search(r"\.(?:preinit|init|fini)_array\s+0x[0-9a-fA-F]+\s+0x[0-9a-fA-F]+\s+\S+", line) \
                and not re.search(r"crt(?:begin|end).*\.o", line):
            errors.append(f"project dynamic initializer: {line.strip()}")

    # CRT-owned empty/init sentinels are permitted; project constructors are not.
    for function, target in (("rasterizeView", ".iwram0"), ("emitActors", ".iwram1")):
        if longplay and function == "rasterizeView":
            continue
        if not any(section == target and name.startswith(function + "(")
                   for _, section, name in sym):
            errors.append(f"{function} missing from {target}")
    if turn:
        # The shop switches overlays twice per turn frame. The first
        # emitted copy of the inline loader must stay in resident IWRAM.
        shop = any(name.startswith("shop::renderCorner(") for _, _, name in sym)
        if shop:
            if not any(section == ".iwram" and name.startswith("renderCode::load(")
                       for _, section, name in sym):
                errors.append("shop overlay loader missing from resident IWRAM")
        kernels = ["sample", "pack" if shop else "predictRow", "(anonymous namespace)::span",
                   "(anonymous namespace)::staticRow", "(anonymous namespace)::project"]
        # Protected turns only cache scenery. Legacy pose capture and
        # rolling turns also sample actors during the turn overlay.
        folded = longplay or shop and any(name == "reverseView::map" for _, _, name in sym)
        actors = "(anonymous namespace)::objects"
        if shop:
            kernels.append("clearBackdrop")
            if any(name.startswith("turns::elbow::draw(") for _, _, name in sym):
                for fn in ("(anonymous namespace)::Overlay::put(",
                           "(anonymous namespace)::Overlay::publish(", "beamTile(", "trace(", "arc(", "fragment("):
                    if not any(section == ".iwram" and name.startswith("hud::" + fn)
                               for _, section, name in sym):
                        errors.append(f"expected hud::{fn} in resident IWRAM")
                if longplay:
                    for fn in ("::Geometry::clip(", "::classify(", "::clipProduct("):
                        if any(fn in name for _, _, name in sym):
                            errors.append(f"unexpected inspection clipper {fn} in Longplay")
                elif cartridge:
                    shared = next((a for a, _, name in sym if name == "__play_actors"), 0)
                    prefix = [name for addr, section, name in sym if section == ".iwram1" and addr < shared]
                    if not any("::classify(" in name and "operator()" in name for name in prefix):
                        errors.append("expected sprite row loop in the .iwram1 inspection prefix")
                    if not any("::preparePaths(" in name for name in prefix):
                        errors.append("expected portal traversal in the .iwram1 inspection prefix")
                elif not any(section == ".iwram" and "::classify(" in name
                             and "operator()" in name for _, section, name in sym):
                    errors.append("inspection sprite row loop must be resident")
                if not any(section == ".iwram" and name.startswith("foldedLighting(")
                           for _, section, name in sym):
                    errors.append("folded lighting must be resident")
                if not longplay and not any(section == ".iwram1" and "::project(" in name
                                            and "operator()" in name for _, section, name in sym):
                    errors.append("expected pitched sprite projection in .iwram1")
                if any("shop::Session::step(" in name for _, _, name in sym):
                    if not any(section == ".iwram9" and "copyKane(" in name
                               for _, section, name in sym):
                        errors.append("expected copyKane in the actor overlay")
                    if not any(section == ".iwram9" and "drawKane(" in name
                               for _, section, name in sym):
                        errors.append("expected drawKane in the actor overlay")
                    if not any(section == ".iwram9" and "clipPartner(" in name for _, section, name in sym):
                        errors.append("expected clipPartner in the actor overlay")
                if not longplay:
                    for fn, target in (("World::renderInspection(", ".ewram.slow"),
                                       ("::classify(", ".ewram.slow"),
                                       ("::clipProduct(", ".iwram"),
                                       ("::finishWindows(", ".iwram0")):
                        if not any(section == target and fn in name for _, section, name in sym):
                            errors.append(f"expected {fn} in {target}")
                exposure = any(n == "turns::elbow::fullPairs" for _, _, n in sym)
                kernels = ["elbow::(anonymous namespace)::rasterElbow",
                           "elbow::(anonymous namespace)::" + ("coverStripe" if longplay else "stripe")]
                for fn, target in (("elbow::planes(", ".iwram2" if longplay else ".iwram6"),
                                   ("::marquee(", ".iwram3"),
                                   ("::projectBoxes(", ".iwram6"),
                                   ("::stairs(", ".iwram3"),
                                   ("::awning(", ".iwram3"),
                                   ("::Drapes::prepare(", ".iwram3" if exposure else ".ewram.slow"),
                                   ("::paintBoxes(", ".iwram3"),
                                   ("::Projector::clip(", ".iwram6"),
                                   ("renderCode::copy(", ".iwram"),
                                   ("hud::banners(", ".ewram.slow"),
                                   ("hud::guards(", ".ewram.slow"),
                                   ("hud::labels(", ".ewram.slow"),
                                   ("hud::barrel(", ".iwram" if longplay else ".ewram.slow"),
                                   ("::clipRays(", ".iwram1" if longplay else ".iwram9"),
                                   ("::Mask::clip(", ".iwram" if longplay else ".iwram9"),
                                   ("::Mask::write(", ".iwram" if longplay else ".iwram9"),
                                   ("::floorContacts(", ".ewram.slow"),
                                   ("chargeContact(", ".ewram.slow"),
                                   ("::repairOverhang(", ".ewram.slow"),
                                   ("::range(", ".iwram"),
                                   ("elbow::counterEdge(", ".iwram2"),
                                   ("::cutGuard(", ".iwram" if longplay else ".iwram9"),
                                   ("chargeHudEdges(", ".iwram"),
                                   ("elbow::(anonymous namespace)::Column::prepare(", ".iwram3"),
                                   ("generated::assets::rooms::ink", ".iwram")):
                    if not any(section == target and fn in name for _, section, name in sym):
                        errors.append(f"expected {fn} in {target}")
                for fn in () if longplay else ("Plan::emit(", "column<true>(", "column<false>("):
                    prefix = "(anonymous namespace)::" + fn
                    if not any(section == ".iwram0" and prefix in name
                               for _, section, name in sym):
                        errors.append(f"expected {fn} in the geometry overlay")
                for fn in ("projectClip(", "repairRunner(", "streamRunner(", "runner64::unpack("):
                    target = ".iwram2" if longplay else ".iwram5"
                    if not any(section == target and name.startswith(fn) for _, section, name in sym):
                        errors.append(f"expected {fn} in {target}")
                if not longplay:
                    if not any(section==".ewram.slow" and "::shopArt::selectBay(" in name
                               for _,section,name in sym):
                        errors.append("expected shopArt::selectBay in .ewram.slow")
                    if not any(section==".iwram2" and "::shopArt::finish(" in name
                               for _,section,name in sym):
                        errors.append("expected shopArt::finish in .iwram2")
                # Exposure retains the original paired sampling pass and loads
                # the entire cover bank. Spectrum loads only the needed prefix.
                if not longplay and not exposure:
                    for fn, target in (("splitCases", ".iwram"), ("splitWall", ".iwram"), ("corner", ".iwram"),
                                       ("axialRows", ".iwram6"), ("axialPlanes", ".iwram6"),
                                       ("allowance", ".iwram6"), ("prepareSlopes", ".ewram.slow"),
                                       ("shopArt::prepare", ".ewram.slow")):
                        if not any(section==target and "::"+fn+"(" in name for _,section,name in sym):
                            errors.append(f"expected {fn} in {target}")
                    labels = {name: addr for addr, _, name in sym if name.startswith("__")}
                    lo = labels.get("__cover_start", 0)
                    mid = labels.get("__shelf_begin", 0)
                    end = labels.get("__common_begin", 0)
                    if not (lo==addresses.get(".iwram3") and lo<mid<end<lo+sections[".iwram3"]
                            and (mid|end)&3==0):
                        errors.append("invalid cover overlay boundaries")
                    for fn in ("mounts", "recess"):
                        if not any(section==".iwram3" and "::shopArt::"+fn+"(" in name and mid<=addr<end
                                   for addr,section,name in sym):
                            errors.append(f"misplaced shopArt::{fn} in .iwram3")
                    for addr,section,name in sym:
                        if section==".iwram3" and "(" in name and (addr<mid)!=("::stairs(" in name):
                            errors.append(f"misplaced stair overlay routine: {name}")
                        if section==".iwram3" and mid<=addr<end and "(" in name and "::shopArt::" not in name:
                            errors.append(f"common routine in optional cover prefix: {name}")
                for fn in ("reserveRunnerEdge(", "publishRunnerEdges("):
                    target = ".iwram5" if cartridge else ".ewram.slow"
                    if not any(section == target and name.startswith(fn)
                               for _, section, name in sym):
                        errors.append(f"expected {fn} outside the actor overlay in {target}")
                fine = "elbow::(anonymous namespace)::fineStripe"
                if longplay:
                    if not any(section == ".iwram" and name.startswith("turns::" + fine + "(")
                               for _, section, name in sym):
                        errors.append("Longplay needs the resident stripe decoder")
                elif any(name.startswith("turns::" + fine + "(") for _, _, name in sym):
                    kernels.append(fine)
        if not folded or any(name.startswith("turns::" + actors + "(") for _, _, name in sym):
            kernels.append(actors)
        for fn in kernels:
            if not any(section == ".iwram2" and name.startswith("turns::" + fn + "(")
                       for _, section, name in sym):
                errors.append(f"{fn} missing from turn overlay")
        print(f"turnCode={sections.get('.iwram2', 0)}")
    if getattr(args, "crowd", False):
        # The actor overlay calls these routines directly. None may live in
        # the geometry or turn overlays that share its execution address.
        for fn, target in (("classify", ".iwram1"), ("Geometry::portalClip", ".ewram.slow"),
                           ("boundary", ".ewram.slow"), ("preparePaths", ".ewram.slow")):
            prefix = "(anonymous namespace)::" + fn + "("
            if not any(section == target and name.startswith(prefix) for _, section, name in sym):
                errors.append(f"crowd renderer {fn} missing from {target}")
    if not any(section == ".rodata" and name == "trig_lut" for _, section, name in sym):
        errors.append("trig table missing from read-only data")
    shop = any(name.startswith("shop::prepareCorner(") for _, _, name in sym)
    if shop and cartridge:
        for fn, target in (("::Geometry::clip(", ".iwram1"),
                           ("::shadow(", ".iwram1"),
                           ("projectWorldPoint(", ".iwram1"),
                           ("::stretch(", ".iwram1"), ("::boundary(", ".iwram1"),
                           ("::piece(", ".iwram1")):
            if not any(section == target and fn in name for _, section, name in sym):
                errors.append(f"expected {fn} in {target}")
    if shop and not longplay and not any(section == ".iwram" and name.startswith("appendWalls(")
                        for _, section, name in sym):
        errors.append("shop wall planning must be resident in IWRAM")
    for _, section, name in sym:
        if "::Writer::add(" in name and section != ".iwram1":
            errors.append("actor admission must be in the actor overlay")
        if name in ("PortalFrame::words", "turns::elbow::runner", "turns::elbow::sight",
                    "turns::elbow::(anonymous namespace)::bearings",
                    "workspace::storage") and section != (
                        ".reused" if longplay else ".sbss"):
            errors.append(f"shared ray storage must be in its audited EWRAM section: {name}")
        if name in ("turns::elbow::laserView",
                    "turns::elbow::(anonymous namespace)::distances",
                    "turns::elbow::(anonymous namespace)::headerBand") and section != ".sbss":
            errors.append(f"{name} must stay in zero-filled EWRAM")
        if name == "frames::storage" and section != ".ewram":
            errors.append("startup art must be in initialized external RAM")
        if name.startswith(("generated::assets::packed", "generated::assets::boot")):
            errors.append(f"duplicated startup stream: {name}")
        if name in ("generated::doorway::" + field for field in
                    ("nodes", "segs", "authored", "probes", "materials", "sidedefs")):
            errors.append(f"validation-only table linked: {name}")
        if section in overlays and re.search(r"World::Render|::onVBlank\(|::programDisplayedFrame\(", name):
            errors.append(f"resident code in overlay: {name}")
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

    for pattern in (r"frames::buffers", r"frames::lightingBuffers",
                    r"workspace::storage", r"frames::storage",
                    r"frames::buildIndex", r"frames::displayIndex", r"gameStorage",
                    r"rendererDiagnostics"):
        if longplay and pattern == r"frames::buffers":
            # Both affine pages are members of frames::storage, checked
            # below. Buffers.hpp asserts the exact location and size.
            continue
        matches = [(address, section) for address, section, name in sym if re.search(pattern, name)]
        if not matches:
            errors.append(f"required EWRAM symbol missing: {pattern}")
        elif any(not (0x02000000 <= address < 0x02040000) for address, _ in matches):
            errors.append(f"required symbol outside EWRAM: {pattern}")

    # The payload ends before the zero-fill pages. IWRAM overlays
    # occupy separate load images but share one execution address.
    start = next((addr for addr, _, name in sym if name == "__sbss_start__"), None)
    base = 0x02000000
    end = next((addr for addr, _, name in sym if name == "__end__"), None)
    if start is None or start < base or start + sections.get(".sbss", -1) != end:
        errors.append("initialized and zero-fill ranges disagree")
    else:
        if cartridge:
            limit = next((addr for addr, _, name in sym if name == "__rom_end__"), 0)
            if not load_base < limit <= load_limit:
                errors.append("invalid cartridge ROM end")
            image = limit - load_base
        else:
            image = start - base
        print(f"payloadBytes={image} paddedBytes={(image + 15) & ~15} "
              f"zeroFillBytes={sections['.sbss']}")
        print(f"residentCode={sections['.iwram']} geometryCode={sections['.iwram0']} "
              f"spriteCode={sections['.iwram1']}")
        if args.rom and Path(args.rom).stat().st_size != ((image + 15) & ~15):
            errors.append("ROM file size differs from aligned payload")

    # Multiboot shares external RAM between the image and zero-fill storage.
    if end is None or not 0x02000000 <= end <= 0x02040000:
        errors.append("missing or out-of-range EWRAM end")
    else:
        free = 0x02040000 - end
        print(f"ewramBytes={end - 0x02000000} ewramFree={free}")
        reserve = getattr(args, "reserve", 0)
        if reserve:
            print(f"ewramReserve={reserve} afterReserve={free-reserve}")
        check_reserve(errors, "EWRAM", free, reserve)
    print(f"iwramBytes={iwram}")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--longplay", action="store_true", help="multiboot gameplay without the inspector")
    parser.add_argument("--turn-overlay", action="store_true", help="require the cached turn renderer's third overlay")
    parser.add_argument("--crowd", action="store_true", help="verify crowd overlay and cold paths")
    parser.add_argument("--audio", action="store_true", help="reserve the product audio budgets")
    parser.add_argument("--iwram-reserve", type=int, help="require this many free peak IWRAM bytes")
    parser.add_argument("--reserve", type=int, help="require this many free EWRAM bytes")
    parser.add_argument("--rom", help="also verify the padded ROM file")
    parser.add_argument("--elf", required=True)
    parser.add_argument("--map", required=True)
    parser.add_argument("--objdump", default="arm-none-eabi-objdump")
    args = parser.parse_args()
    if args.reserve is None:
        args.reserve = audio_budget.EWRAM_BYTES if args.audio else 0
    if args.iwram_reserve is None:
        args.iwram_reserve = audio_budget.IWRAM_BYTES if args.audio else 0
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
