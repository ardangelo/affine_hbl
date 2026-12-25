"""Sample the original Blender poses with the shop palette, one atlas per density."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / 'gfx/lava-castle'
SHEET = ART / 'runner64.png'


def bake():
    palette = Image.open(ART/'actors.png').getpalette()[:48]
    sheet = Image.new('P', (512, 192))
    sheet.putpalette(palette)
    for i in range(17):
        with Image.open(ROOT/f'build/sump07/runner{i}.png') as src:
            pose = src.convert('RGBA').resize((64, 64), Image.Resampling.BOX)
        for y in range(64):
            for x in range(64):
                *rgb, alpha = pose.getpixel((x, y))
                if alpha < 110:
                    continue
                index = min(range(1, 16), key=lambda k:
                            sum((v-palette[k*3+j])**2 for j, v in enumerate(rgb)))
                sheet.putpixel((64*(i%8)+x, 64*(i//8)+y), index)
    sheet.save(SHEET, bits=4, transparency=0)


if __name__ == '__main__':
    bake()
