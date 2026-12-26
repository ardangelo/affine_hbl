"""Pack the original Last Copy sign into the shop lintel at the gate's texel density."""
from pathlib import Path
from PIL import Image

here = Path(__file__).resolve().parent
sheet = Image.open(here / "shop.png")
frames = Image.open(here / "neon.png")
# Three aligned poses. Only the lettering changes, so one palette entry
# can run the whole animation without touching tile data during scanout.
indices = {(1, 1, 1): 1, (7, 7, 7): 12, (12, 12, 12): 14, (7, 12, 6): 15}
for y in range(15):
    for x in range(36):
        key = tuple(frames.getpixel((32*i + (2*x+1)*32//72, 73 + (2*y+1)*14//30)) for i in range(3))
        sheet.putpixel((30+x, 7+y), indices[key])
# Extend the flanking shelves and their jambs by two tiles per side.
# The remaining 16 clear texels set the four-unit opening in the BSP.
for source, target in ((8, 24), (72, 56)):
    sheet.paste(sheet.crop((source, 24, source+16, 64)), (target, 24))
sheet.save(here / "station.png", transparency=0)

# Cut two shutter openings in the Gallery and pack narrow aisle ends from
# the same indexed elevations. Leave the rail's top trim intact for cover.
branches = Image.new("P", (192, 128), 1)
branches.putpalette(sheet.getpalette())
for x, source in ((0, 0), (96, 416)):
    branches.paste(sheet.crop((source, 64, source+96, 128)), (x, 0))
for i, (x, y) in enumerate(((0, 64), (416, 0), (32, 64))):
    branches.paste(sheet.crop((x, y, x+48, y+64)), (48*i, 64))
for cx, base, accent in ((48, 64, 14), (144, 64, 12), (24, 128, 14), (72, 128, 12)):
    for inset, color in ((3, 1), (2, accent), (1, 1), (0, 0)):
        branches.paste(color, (cx-8-inset, base-40-inset, cx+8+inset, base))
branches.save(here / "branches.png", transparency=0)
