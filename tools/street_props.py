"""Place the Blender miniatures before the shared wall mip and column passes."""
from functools import lru_cache
from pathlib import Path
import json
from PIL import Image

SOURCE = Path(__file__).resolve().parents[1] / "trials/streetlife"
SIZES = dict(bicycle=(42,26), ac=(36,34), boxes=(32,36), stools=(27,18),
             van=(64,40), vendor=(22,44), hiding=(22,28), fish=(36,24), scooter=(42,30))


@lru_cache(None)
def load():
    rects = json.loads((SOURCE/"props.json").read_text())
    found = {}
    with Image.open(SOURCE/"props.png") as sheet:
        if (set(rects) != set(SIZES) or sheet.mode != "P" or sheet.size != (192,144)
                or sheet.info.get("transparency") != 0 or sheet.getextrema() != (0,15)):
            raise ValueError("invalid street miniature sheet or transparency")
        for key,(x,y,w,h) in rects.items():
            if (w,h)!=SIZES[key] or min(x,y)<0 or x+w>sheet.width or y+h>sheet.height:
                raise ValueError("invalid miniature crop " + key)
            img=Image.frombytes("L",(w,h),sheet.crop((x,y,x+w,y+h)).tobytes())
            if img.getbbox()!=(0,0,w,h):
                raise ValueError("bad miniature bounds " + key)
            found[key]=img
    return found


def emit(path):
    rows=["#pragma once","#include <cstdint>","namespace streetlife {"]
    for key in ("vendor","hiding"):
        image=load()[key]
        w,h=image.size
        rows.append(f"inline constexpr uint8_t {key}[{h}][{w}] = {{")
        for y in range(h):
            rows.append("    {"+",".join(str(image.getpixel((x,y))) for x in range(w))+"},")
        rows.append("};")
    path.write_text("\n".join(rows+["}",""]))


def place(panel, *items):
    # The signed width chooses the facing. A small cast shadow separates
    # silhouettes from the building and remains stationary through a turn.
    for key,x,foot,w,h in items:
        sprite=load()[key]
        if w<0:
            sprite=sprite.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
            w=-w
        if min(x,foot-h)<0 or x+w>panel.image.width or foot>panel.image.height:
            raise ValueError("prop outside elevation " + key)
        sprite=sprite.resize((w,h), Image.Resampling.NEAREST)
        mask=sprite.point([0]+[255]*255)
        panel.image.paste(1,(x+1,foot-h+2,x+w+1,foot+2),mask)
        panel.image.paste(sprite,(x,foot-h),mask)


# Positions are in the local 192 x 128 authored face. Keep the directional
# sign and both return edges clear at each junction.
FACES = {
    "shop": {0:[("ac",47,68,24,34),("boxes",75,126,25,42)],
             1:[("stools",74,126,26,29)], 2:[("stools",124,126,-25,27)],
             3:[("bicycle",3,126,39,40)],4:[("boxes",153,127,23,40)],
             5:[("boxes",36,126,-21,34)],6:[("boxes",81,127,20,29)]},
    "market": {0:[("boxes",54,126,-22,38)],1:[("fish",56,127,33,30)],
               2:[("scooter",135,126,-44,49)],3:[("boxes",13,126,25,45)],
               5:[("fish",147,127,36,26)],6:[("fish",17,126,36,34)]},
    "street": {0:[("scooter",149,126,-40,45)],1:[("bicycle",5,126,41,42)],
               2:[("ac",150,58,24,32),("boxes",152,126,26,41)],
               4:[("boxes",60,126,28,45)],5:[("van",113,127,-76,73)],
               6:[("bicycle",4,126,41,40),("ac",36,66,26,35)]},
}

SIDES = {
    "vent": [("bicycle",9,63,22,28)], "laundry":[("ac",11,31,14,22)],
    "plant":[("boxes",28,63,14,27)], "rail":[("ac",36,27,15,24)],
    "lockup":[("scooter",23,63,25,29)], "shutter":[("bicycle",10,63,-24,26)],
    "ticket":[("boxes",37,63,13,24)], "hotel":[("ac",15,30,15,22)],
    "flats":[("bicycle",28,63,23,25)],"drying":[("ac",39,27,15,24)],
    "tram":[("van",8,63,-46,49)], "crate":[("fish",7,63,21,23)],
}
