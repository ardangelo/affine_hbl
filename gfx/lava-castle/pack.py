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
sheet.save(here / "station.png", transparency=0)
