"""Pack the orthographic Blender passes into a 4-bit indexed staging atlas."""
from pathlib import Path
from PIL import Image, ImageOps, ImageFilter
from tools.shop_lighting import PALETTE

sprites = [('truck',54,93),('rear',54,93),('shop',30,87),
           ('counter',43,56),('crate',19,26)]
out = Image.new('P',(64*len(sprites),96))
out.putpalette([round(c*255/31) for rgb in PALETTE for c in rgb])
for i,(key,w,h) in enumerate(sprites):
    canvas=Image.open(Path('build/lamplight')/(key+'.png')).convert('RGBA')
    tile=canvas.crop(canvas.getbbox()).resize((w,h),Image.Resampling.LANCZOS)
    luminance=ImageOps.autocontrast(tile.convert('L'),cutoff=2,mask=tile.getchannel('A'))
    luminance=luminance.filter(ImageFilter.UnsharpMask(radius=1,percent=110,threshold=5))
    for y in range(h):
        for x in range(w):
            r,g,b,a=tile.getpixel((x,y))
            if a<128:
                continue
            strength=luminance.getpixel((x,y))
            idx=min(9,1+(strength+14)//31)
            if r-b>46 and r-g>28: idx=13+min(2,strength//89)
            if b-r>35 and g-r>25: idx=10+min(2,strength//92)
            out.putpixel((64*i+x,y+96-h),idx)
out.save('gfx/lava-castle/market/lamps.png')
