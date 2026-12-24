"""Quantize the Blender poses into the shared actor sheet without changing guard pixels."""
from pathlib import Path
from PIL import Image

here = Path(__file__).resolve().parent
out = here.parents[1]/'build/sump07'
crew = here/'art/crew.png'


def combine(guards, runner):
    sheet = Image.new('P',(256,160))
    sheet.putpalette(guards.getpalette()[:48])
    sheet.paste(guards.crop((0,0,256,64)))
    sheet.paste(runner,(0,64))
    sheet.save(crew,bits=4,transparency=0)


if __name__ == '__main__':
    guards = Image.open(crew)
    palette = guards.getpalette()
    runner = Image.new('P',(256,96))
    for i in range(17):
        pose = Image.open(out/f'runner{i}.png').convert('RGBA').resize((32,32), Image.Resampling.BOX)
        for y in range(32):
            for x in range(32):
                *rgb,alpha = pose.getpixel((x,y))
                if alpha<110:
                    continue
                index = min(range(1,16),key=lambda n: sum((v-palette[n*3+k])**2 for k,v in enumerate(rgb)))
                runner.putpixel((32*(i%8)+x,32*(i//8)+y),index)
    combine(guards,runner)
