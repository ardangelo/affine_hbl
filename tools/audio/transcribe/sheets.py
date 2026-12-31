"""Engrave the event files on a sixteenth grid and append the bass part.

Requires Verovio 6, CairoSVG, ReportLab and pypdf. Each part has a PDF
bookmark and system starts timed from the mix.
"""
import io
import json
from pathlib import Path
from xml.etree import ElementTree as ET

import cairosvg
from pypdf import PdfReader, PdfWriter
from reportlab.lib.colors import HexColor
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen.canvas import Canvas
import verovio

HERE = Path(__file__).resolve().parents[3] / "audio"
OUT = HERE.parent / "build/audio/caught"
W, H = 612, 792
LEFT, WIDTH = 32, 548
BLUE, INK, GREY = "#235A88", "#131D25", "#455861"
KIT = {36: 1, 45: 3, 38: 5, 48: 7}
TITLE = dict(lead="Instrumental lead", backing="Plucked strings", drums="Hand percussion",
             vocals="Soprano", harmony="Upper strings")
HINT = {
    "lead": "Shape each answer in one breath. Let the bowed sound come forward from bar 9.",
    "backing": "Keep the offbeats light. Let the strings ring across the longer gaps.",
    "drums": "From the bottom up    /    Bass strike, low drum, slap, high drum. Keep the replies under the voice.",
    "vocals": "Slide into the longer notes. Repeat the syllables on the repeated pitches.",
    "harmony": "Enter softly in bar 9. Keep the long notes under the lead, then bring out the answer in bar 32.",
}
# Inclusive last bar of each system.
LAYOUT = {
    "lead": [4, 8, 12, 16, 40],
    "backing": [6, 12, 18, 24, 30, 35, 40],
    "drums": [24, 28, 32, 36, 40],
    "vocals": [16, 20, 24, 28, 32, 36, 40],
    "harmony": [8, 14, 20, 26, 32, 36, 40],
}

FACES = {}
for face, family, default in (("text", "Sans-Regular", "Helvetica"),
                              ("bold", "Sans-Bold", "Helvetica-Bold"),
                              ("title", "Serif-Bold", "Times-Bold")):
    path = Path("/usr/share/fonts/google-noto") / f"Noto{family}.ttf"
    if path.is_file():
        pdfmetrics.registerFont(TTFont(face, str(path)))
    FACES[face] = face if path.is_file() else default


def quantize(song, part, grid):
    raw = json.loads((HERE / f"{song}-{part}.json").read_text())
    unit = 15 / grid["bpm"]

    def tick(t):
        return round((t - grid["zero"]) / unit)

    data = []
    for time, gate, key, velocity in raw:
        a, b = tick(time), tick(time + gate)
        if part == "drums":
            b = a + (2 if a % 2 == 0 else 1)
        data.append((a, max(b, a + 1), key, velocity))
    assert all(a < c for (a, *_), (c, *_) in zip(data, data[1:]))
    data = [(a, min(b, nxt[0]), k, v)
            for (a,b,k,v), nxt in zip(data, data[1:]+[(480,)])]
    if part in ("vocals", "harmony"):
        # A breath or short release ahead of the next syllable often
        # leaves a spurious sixteenth rest. Retain the attack and complete
        # the written eighth in those cases. Playback keeps the actual gate.
        def link(i, a, b):
            nxt = data[i+1][0] if i+1 < len(data) else 999
            if b == nxt - 1 and nxt % 2 == 0 and a % 2 == 0:
                return nxt
            return b

        data = [(a, link(i, a, b), k, v) for i, (a, b, k, v) in enumerate(data)]
    assert len(set((a, k) for a, _, k, _ in data)) == len(raw)
    return data


# Keep sustained notes intact at strong beats. Subdivide syncopations
# at beat boundaries so that the pulse stays visible.
def split(start, stop, rest):
    while start < stop:
        for length in (12, 8, 6, 4, 3, 2, 1):
            if start + length > stop:
                continue
            if length in (3, 6, 12) and rest:
                continue
            base = length * 2 // 3 if length in (3, 6, 12) else length
            if length <= 3 and start % 4 + length <= 4:
                break
            if start % base == 0 and (length != 3 or start % 4 == 0):
                break
        yield start, length
        start += length


def write_voice(layer, measure, voice, t, ties, drums):
    """Expand one voice of a bar. Carry ties by pitch across systems."""
    attacks = 0
    cuts = sorted({0, 12} | {p - t for row in voice for p in row[:2] if t < p < t + 12})
    slices = []
    for x, y in zip(cuts, cuts[1:]):
        held = [row for row in voice if row[0] <= t+x < row[1]]
        for pos, length in split(x, y, not held):
            slices.append((pos, length, held))
    assert sum(d for _, d, _ in slices) == 12
    altered = set()
    beam = None
    for i, (pos, length, held) in enumerate(slices):
        base = length
        attrs = {}
        if length in (3, 6, 12):
            base = length * 2 // 3
            attrs["dots"] = "1"
        attrs["dur"] = str(16 // base)
        if not held:
            ET.SubElement(layer, "rest", attrs)
            beam = None
            continue
        if length > 3 or pos % 4 == 0:
            beam = None
        if beam is None and length <= 3 and i + 1 < len(slices):
            nxt, dur, notes = slices[i+1]
            if notes and dur <= 3 and nxt // 4 == pos // 4:
                beam = ET.SubElement(layer, "beam")
        parent = layer if beam is None else beam
        if len(held) > 1:
            parent = ET.SubElement(parent, "chord", attrs)
            attrs = {}
        for a, b, k, v in held:
            note = ET.SubElement(parent, "note", attrs)
            ident = f"n{t+pos}p{k}"
            note.set("xml:id", ident)
            if drums:
                note.set("loc", str(KIT[k]))
            else:
                name = "cddeefggaabb"[k % 12]
                note.set("pname", name)
                # Five flats, as in the low-string part. Mark the chromatic
                # G and restore G-flat if it returns within the same bar.
                assert k % 12 in (0,1,3,5,6,7,8,10)
                if k % 12 == 7:
                    note.set("accid", "n")
                    altered.add(k)
                elif k % 12 == 6 and k+1 in altered:
                    note.set("accid", "f")
                    altered.remove(k+1)
                note.set("oct", str(k // 12 - 1))
            if a == t + pos:
                attacks += 1
            else:
                prev, owner = ties.pop(k)
                ET.SubElement(owner, "tie", startid="#" + prev, endid="#" + ident)
            if b > t + pos + length:
                ties[k] = ident, measure
    return attacks


def render_mei(part, events):
    drums = part == "drums"
    clef, line = ("perc", 3) if drums else ("G", 2)
    key = "0" if drums else "5f"
    measures = LAYOUT[part]
    mei = ET.fromstring(f"""<mei meiversion="5.0">
      <meiHead/><music><body><mdiv><score><scoreDef meter.count="3" meter.unit="4">
      <staffGrp><staffDef n="1" lines="5" clef.shape="{clef}" clef.line="{line}"
       key.sig="{key}"/></staffGrp></scoreDef><section/></score></mdiv></body></music></mei>""")
    mei.set("xmlns", "http://www.music-encoding.org/ns/mei")
    section = mei.find(".//section")
    assert all(0 <= a < b <= measures[-1] * 12 for a, b, *_ in events)
    attacks = 0
    ties = {}
    bar = 1
    while bar <= measures[-1]:
        if bar - 1 in measures:
            ET.SubElement(section, "sb")
        t = (bar - 1) * 12
        active = [(a, b, k, v) for a, b, k, v in events if a < t + 12 and b > t]
        last = bar
        if not active:
            end = next(m for m in measures if m >= bar)
            while last < end and not any(a < (last + 1)*12 and b > last*12 for a,b,_,_ in events):
                last += 1
        measure = ET.SubElement(section, "measure", n=str(bar))
        if last == measures[-1]:
            measure.set("right", "end")
        staff = ET.SubElement(measure, "staff", n="1")
        layer = ET.SubElement(staff, "layer", n="1")
        if not active:
            if last > bar:
                ET.SubElement(layer, "multiRest", num=str(last - bar + 1))
            else:
                ET.SubElement(layer, "mRest")
        else:
            attacks += write_voice(layer, measure, active, t, ties, drums)
        bar = last + 1
    assert not ties and attacks == len(events)
    return ET.tostring(mei, encoding="unicode")


def engrave(tk, mei):
    if not tk.loadData(mei) or tk.getPageCount() != 1:
        raise ValueError("Expected a single continuous score from Verovio")
    svg = ET.fromstring(tk.renderToSVG(1))
    systems = svg.findall(".//*[@class='system']")
    # Cross-check all individual noteheads after layout, including the
    # continuation notes of ties and every component of a chord.
    expected = ET.fromstring(mei).findall(".//{*}note")
    assert len(svg.findall(".//*[@class='notehead']")) == len(expected)
    return svg, systems


def music_page(svg, rows, tops):
    # Verovio computes horizontal spacing and system-spanning ties for
    # the entire part. Place each system in the same frame as the bass PDF.
    page = ET.Element("svg", xmlns="http://www.w3.org/2000/svg",
                      width="612pt", height="792pt", viewBox="0 0 612 792")
    page.append(svg.find("{*}defs"))
    page.append(svg.find("{*}style"))
    page.set("id", svg.get("id"))
    block = ET.SubElement(page, "g", color=INK, fill=INK)
    scale = WIDTH / 19500
    assert len(rows) == len(tops)
    for row, top in zip(rows, tops):
        path = row.find(".//*[@class='staff']/{*}path")
        y = float(path.get("d").split()[1])
        row.set("transform", f"translate({LEFT},{top-y*scale}) scale({scale})")
        block.append(row)
    data = cairosvg.svg2pdf(bytestring=ET.tostring(page))
    return PdfReader(io.BytesIO(data)).pages[0]


def stamp(seconds):
    mins, secs = divmod(round(seconds), 60)
    return f"{mins}:{secs:02}"


def labels(part, grid, events):
    first, ends = 1, LAYOUT[part]
    out = io.BytesIO()
    c = Canvas(out, pagesize=(W, H))

    def text(x, y, s, size=9, font="text", ink=INK, right=False):
        c.setFillColor(HexColor(ink))
        c.setFont(FACES[font], size)
        (c.drawRightString if right else c.drawString)(x, H-y, str(s))

    def rule(y, color, thickness):
        c.setStrokeColor(HexColor(color))
        c.setLineWidth(thickness)
        c.line(LEFT, H-y, W-LEFT, H-y)

    text(LEFT, 31, "ANDREW D'ANGELO", 9, "bold", BLUE)
    text(W-LEFT, 31, TITLE[part].upper(), 10, "bold", BLUE, True)
    text(LEFT, 63, "Caught Brady", 25, "title")
    text(W-108, 61, f'{grid["bpm"]} BPM', 11, "bold", INK, True)
    text(W-LEFT, 61, "3/4", 10, "bold", GREY, True)
    rule(74, INK, .9)
    cue = HINT[part]
    text(LEFT, 91, cue, 8.5, "text", GREY)
    tops = []
    for j, end in enumerate(ends):
        y = 119 + j * min(120, 625 / len(ends))
        sec = grid["zero"] + (first - 1) * 180 / grid["bpm"]
        text(LEFT, y, stamp(sec), 9, "bold", BLUE)
        # Give an additional entry cue after long opening rests.
        starts = [a for a, *_ in events if (first - 1) * 12 <= a < end * 12]
        held = any(a < (first-1)*12 < b for a, b, *_ in events)
        if starts and not held and starts[0] >= first * 12:
            bar = starts[0] // 12
            at = stamp(grid["zero"] + starts[0] * 15 / grid["bpm"])
            text(W-LEFT, y, f"Enter in bar {bar+1}     /     {at}", 8.5, "bold", GREY, True)
        text(67, y, f"Bars {first}–{end}" if end > first else f"Bar {first}", 9, "bold")
        tops.append(y + 24)
        first = end + 1
    rule(741, "#91A1A2", .55)
    text(LEFT, 757, TITLE[part] + "     /     Times follow the recording", 8.5, "text", GREY)
    text(W-LEFT, 757, "3/4    /    115 BPM", 9, "bold", GREY, True)
    c.save()
    return PdfReader(out).pages[0], tops


def build(song):
    tk = verovio.toolkit()
    tk.setOptions(dict(font="Bravura", breaks="encoded", header="none", footer="none",
                       pageWidth=1950, pageHeight=10000, pageMarginLeft=0, pageMarginRight=0,
                       pageMarginTop=0, pageMarginBottom=0, mnumInterval=64,
                       minLastJustification=0.0, xmlIdSeed=41))
    grid = json.loads((HERE / f"{song}-grid.json").read_text())
    assert grid["meter"] == [3,4] and grid["bars"] == 40 and not grid["anchors"]
    book = PdfWriter()
    book.add_metadata({"/Title": "Caught Brady | Parts",
                       "/Author": "Andrew D'Angelo"})
    for part in ("lead", "backing", "drums", "vocals", "harmony"):
        events = quantize(song, part, grid)
        mei = render_mei(part, events)
        svg, rows = engrave(tk, mei)
        print(song, part, len(events), "attacks,", len(rows), "systems", flush=True)
        page, tops = labels(part, grid, events)
        book.add_page(page).merge_page(music_page(svg, rows, tops))
        book.add_outline_item(title=TITLE[part], page_number=len(book.pages) - 1)
    book.append(OUT / "Caught Brady - EADG Bass.pdf", outline_item="Electric bass and TAB")
    for page in book.pages:
        page.compress_content_streams()
    path = OUT / "Caught Brady.pdf"
    book.write(path)
    check = PdfReader(path, strict=True)
    assert len(check.pages) == len(book.pages)
    assert len(check.outline) == 6
    assert all(page.mediabox.width == W and page.mediabox.height == H for page in check.pages)


if __name__ == "__main__":
    build("caught")
