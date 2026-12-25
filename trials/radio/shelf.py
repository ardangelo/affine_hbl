"""Compile a trial-only Stockroom panel using the existing near/far wall format."""
from pathlib import Path
import sys

from tools.shopfront import shopfront
from tools.shop_walls import distant

out = Path(sys.argv[1])
columns = [bytearray(c) for c in shopfront()["terminal"]]
# 32 by 16 pixel boombox, two texels per pixel at the near shelf.
art = [
    "         55555555555555         ",
    "         5            5         ",
    "  66     5            5  55555  ",
    "77777777777777777777777777777777",
    "65555555555555555555555555555554",
    "61111111111BBBBBBBBBB11111111114",
    "612266622117777E7777711226662214",
    "61261116211111111111111261116214",
    "61613331611444444444411613331614",
    "6161373161141AAAAAA1411613731614",
    "61613331611414444441411613331614",
    "61261116211444444444411261116214",
    "61226662211111111111111226662214",
    "61111111111EE1666666611111111114",
    "44444444444444444444444444444444",
    "11111111111111111111111111111111",
]
for y,line in enumerate(art):
    assert len(line)==32, line
    for x,c in enumerate(line):
        for u in range(2):
            col=columns[248+2*x+u]
            col[62+2*y:64+2*y]=bytes([int(c,16) if c!=" " else 2])*2
# Screen-space samples can skip thin contours. Compile the real filtered mip too.
palette = Path("game/generated/demo_assets.gen.hpp").read_text().split("uint16_t palette[] = {")[1].split("};")[0]
rgb = [tuple(int(v)>>k&31 for k in (0,5,10)) for v in palette.split(",") if v.strip()]
far = list(distant(columns,rgb))
data, patch = [], []
for start, cols in [(248,columns[248:312]), (384+61,far[61:79])]:
    height = len(cols[0])
    unique = list(dict.fromkeys(map(bytes,cols)))
    for i,col in enumerate(cols):
        index = unique.index(bytes(col))
        address = len(data)+(index//2)*height+(index%2)*2+int(height==128)
        patch.append(f"        values[{start+i}]={address|32768};")
    if len(unique)%2:
        unique.append(unique[-1])
    for a,b in zip(unique[::2],unique[1::2]):
        data.extend(x|(y<<4) for x,y in zip(a,b))
assert len(data) < 32768
print("Shelf bytes",len(data))
bank = """static_assert(generated::assets::walls::bytes < 32768);
constexpr uint8_t shelfInk[] = {""" + ",".join(map(str,data)) + """};
struct Panel {
    uint16_t values[480]{};
    constexpr Panel() {
        for (int i=0;i<480;++i) values[i]=terminal[i];
""" + "\n".join(patch) + """
    }
};
constexpr Panel shelf{};
"""
source = Path("game/render/ElbowRaster.hpp").read_text()
for old,new in [
    ("struct Tables {",bank+"\nstruct Tables {"),
    ("gallery : terminal;", "gallery : shelf.values;"),
    ("const auto* src=(offset&4 ? textures::pixels() : textures::column(0))+(offset&~7u);",
     """const auto* src=offset&32768 ? shelfInk+(offset&32760u) :
        (offset&4 ? textures::pixels() : textures::column(0))+(offset&~7u);"""),
]:
    assert source.count(old)==1,old
    source=source.replace(old,new)
(out/"ElbowRaster.hpp").write_text(source)
