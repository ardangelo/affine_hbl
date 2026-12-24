"""Apply the PhotoCraft recipes, then encode two locked, independent GBA palettes."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
from PIL import Image

HERE = Path(__file__).resolve().parent
WORK = HERE.parents[1] / "build/sump07"
CLI = os.getenv("PHOTOCRAFT") or shutil.which("photocraft-cli")
if not CLI:
    root = subprocess.check_output(["flatpak", "info", "--show-location", "ai.storyteller.photocraft"], text=True)
    CLI = str(Path(root.strip()) / "files/bin/photocraft-cli")

def render(name, source, size, actions):
    doc = (HERE / "masters" if from_documents else WORK) / (name + ".pcraft")
    if not from_documents:
        args = [CLI, "run", source, "--no-gpu"]
        for cmd, params in actions:
            args += ["--cmd", cmd, "--params", json.dumps(params)]
        subprocess.run([*args, "--out", doc], check=True)
    result = WORK / (name + ".png")
    subprocess.run([CLI, "run", doc, "--no-gpu", "--cmd", "image.imageSize", "--params",
                    json.dumps(dict(width=size[0], height=size[1], resample="bicubicSharper")),
                    "--out", result], check=True)
    return Image.open(result).convert("RGBA")

# Palette zero is always the mask. Never let nearest-colour selection spend it on black.
def encode(path, colors, size, regions, aperture=None):
    palette = [bytes.fromhex(value) for value in colors.split()]
    assert len(palette) == 16
    packed = Image.new("P", size)
    packed.putpalette(b"".join(palette))
    lut = {}
    for u,v,source in regions:
        for y in range(source.height):
            for x in range(source.width):
                *rgb,a = source.getpixel((x,y))
                if aperture and u == v == 0:
                    left,top,right,bottom = aperture
                    if left <= x < right and top <= y < bottom:
                        continue
                if a < 128:
                    continue
                key = tuple(rgb)
                if key not in lut:
                    lut[key] = min(range(1,16),key=lambda i: sum((c-d)**2 for c,d in zip(rgb,palette[i])))
                packed.putpixel((x+u,y+v),lut[key])
    if path == "crew.png":
        from bake_player import combine
        combine(packed, Image.open(HERE/"art"/path).crop((0,64,256,160)))
        return
    packed.save(HERE / "art" / path, bits=4, transparency=0)

def plate(name):
    path = WORK / (name + "-linework.png")
    if not from_documents:
        subprocess.run(["rsvg-convert", HERE / (name + ".svg"), "-o", path],check=True)
    return path

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--from-documents", action="store_true",
                        help="keep edits in the existing PhotoCraft documents and re-export them")
    from_documents = parser.parse_args().from_documents
    WORK.mkdir(exist_ok=True, parents=True)
    edges = ("filter.gallery.posterEdges", dict(edgeThickness=1,edgeIntensity=0,posterization=5))
    guard = render("Warden-ink", WORK/"reference.png", (256,64), [
        ("filter.noise.median",dict(radius=2)), edges,
        ("layer.newAdjustmentLayer.brightnessContrast",dict(brightness=37,contrast=2,name="Lift armor")),
        ("layer.newAdjustmentLayer.posterize",dict(levels=9,name="Block highlights"))])
    cover = render("Barrier",plate("cover"), (96,64), [
        ("filter.sharpen.sharpen",{}),
        ("layer.newAdjustmentLayer.posterize",dict(levels=12,name="Enamel"))])
    station = render("Substation",plate("station"), (416,128), [
        ("filter.sharpen.unsharpMask",dict(amount=110,radius=2,threshold=5)),
        ("layer.newAdjustmentLayer.vibrance",dict(vibrance=34,saturation=10,name="Cold neon")),
        ("layer.newAdjustmentLayer.brightnessContrast",dict(brightness=6,contrast=12,name="Tunnel shadows")),
        ("layer.newAdjustmentLayer.posterize",dict(levels=16,name="Paint bands"))])
    encode("crew.png", """
        000000 0a0c1c 1c2137 343e58 5c7391 9eacc7 ffeadb 681933
        b43225 f45118 ff8623 ffd557 ff2863 17637d 36e4f5 cbffff
    """,(256,64),[(0,0,guard)])
    encode("station.png","""
        000000 090d20 14172d 202945 2c405b 395c74 567d91 829eaa
        086382 16bcd6 76fff9 feead6 71204b c22760 ff4182 ffba57
    """,(512,128),[(0,0,station),(416,0,cover),(416,64,cover)],aperture=(24,24,72,64))
