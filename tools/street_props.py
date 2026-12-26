"""Place the Blender miniatures before the shared wall mip and column passes."""
from contextvars import ContextVar
from contextlib import contextmanager
from functools import lru_cache
from PIL import Image

if __package__:
    from .asset_catalog import catalog, dressing, read_props
else:
    from asset_catalog import catalog, dressing, read_props


@lru_cache(None)
def load():
    return read_props(catalog())


@lru_cache(None)
def placements():
    # Fixture compilers import the tools without the product art library.
    return dressing(catalog())


_overrides = ContextVar("prop_images", default=None)


@contextmanager
def use_images(images):
    token = _overrides.set(images)
    try:
        yield
    finally:
        _overrides.reset(token)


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
        sprite=(_overrides.get() or load())[key]
        if sprite is None:
            continue
        if w<0:
            sprite=sprite.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
            w=-w
        if min(x,foot-h)<0 or x+w>panel.image.width or foot>panel.image.height:
            raise ValueError("prop outside elevation " + key)
        sprite=sprite.resize((w,h), Image.Resampling.NEAREST)
        mask=sprite.point([0]+[255]*255)
        panel.image.paste(1,(x+1,foot-h+2,x+w+1,foot+2),mask)
        panel.image.paste(sprite,(x,foot-h),mask)
