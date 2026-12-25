"""Compare matched native camera traces. Keep native pixels as Blender's reference."""
import csv
from pathlib import Path
import subprocess

from PIL import Image, ImageDraw, ImageFont

out = Path(__file__).resolve().parents[2] / "build/sump07/study"
modes = ("steady", "handheld")
tracks = []
for mode in modes:
    with (out / f"{mode}.csv").open() as f:
        rows = [{k: int(v) for k, v in r.items()} for r in csv.DictReader(f)]
    assert [r["tic"] for r in rows] == list(range(1, 300))
    tracks.append(rows)

pairs = list(zip(*tracks))
for a, b in pairs:
    for k in a.keys() - {"x", "y", "z", "pitch", "fov", "horizon", "lockY"}:
        assert a[k] == b[k], (a["tic"], k)
    if 22 <= a["tic"] <= 56 or 250 <= a["tic"] <= 270:
        assert a == b, a["tic"]
    if b["zoom"] == 8 and not b["recoil"] and not b["reload"]:
        assert a == b, a["tic"]

def delta(key):
    return [b[key]-a[key] for a,b in pairs]

for key, limit in (("x", 82), ("y", 52), ("z", 48), ("pitch", 330), ("fov", 30), ("horizon", 5), ("lockY", 3)):
    peak = max(map(abs, delta(key)))
    assert 0 < peak <= limit, (key, peak)
    print(key, "peak difference", peak)

def font(size, style="Bold"):
    path = subprocess.check_output(["fc-match", "-f", "%{file}", f"Noto Sans:style={style}"], text=True)
    return ImageFont.truetype(path, size)

title, label, data = font(27), font(19), font(18, "Regular")
white, muted, cyan, orange = "#eef4fa", "#9db1c3", "#6ceadd", "#ff9963"
base = Image.new("RGB", (1504, 870), "#0a111d")
draw = ImageDraw.Draw(base)
draw.text((24, 14), "SUMP 07    /    STEADY", white, title)
draw.text((760, 14), "HANDHELD", cyan, title)
for i,(key, unit, factor, color) in enumerate([
    ("x", "Shoulder", .30, cyan), ("y", "Eye height", .47, white),
    ("z", "Forward", .5, "#c7a5fb"), ("pitch", "Pitch", .075, orange),
    ("fov", "Vertical FOV", .8, "#ffdf99")
]):
    y = 617+i*53
    draw.text((24,y), unit, color, label, anchor="lm")
    draw.line((284,y,1476,y), "#27384a")
    draw.line([(284+j*4,y-v*factor) for j,v in enumerate(delta(key))], color, 2)

def state(r):
    if r["recoil"]:
        return "Recoil"
    if r["reload"]:
        return "Reload"
    if r["zoom"]:
        return "Aim"
    return ["Hold","Vault","Walk","Sprint"][r["motion"]]

# One lossless side-by-side sequence is shared by Blender and the review movie.
seq = out/"frames"
seq.mkdir(exist_ok=True)
with (out/"steady.rgba").open("rb") as left, (out/"handheld.rgba").open("rb") as right:
    for a, b in pairs:
        tic = a["tic"]
        frame = base.copy()
        pen = ImageDraw.Draw(frame)
        for x, source in [(24,left), (760,right)]:
            im = Image.frombytes("RGBA", (240,160), source.read(240*160*4)).convert("RGB")
            frame.paste(im.resize((720,480), Image.Resampling.NEAREST), (x,68))
        pen.text((1480,34), f'{state(b)}     /     Tic {tic:03d}    of    299', white, label, anchor="rm")
        pen.text((24,568), "Change from steady", muted, data, anchor="lm")
        pen.text((1480,568), "Native sampler    /    240 × 160    /    29.86 Hz", muted, data, anchor="rm")
        for i, (key, scale, unit) in enumerate([("x",1/256,"u"), ("y",1/256,"u"), ("z",1/256,"u"), ("pitch",360/65536,"°"), ("fov",360/65536,"°")]):
            pen.text((247,617+i*53), f"{(b[key]-a[key])*scale:+.3f} {unit}", white, data, anchor="rm")
        cursor = 284+(tic-1)*4
        pen.line((cursor,589,cursor,855), "#ffdf99", 2)
        frame.save(seq/f"pair{tic:03d}.png", compress_level=2)
    assert not left.read(1) and not right.read(1)
subprocess.run(["ffmpeg","-loglevel","error","-y","-framerate","16777216/561792",
                "-i",str(seq/"pair%03d.png"),"-frames:v","299","-c:v","libx264",
                "-crf","16","-threads","3","-pix_fmt","yuv420p","-movflags","+faststart",
                str(out/"Handheld.mp4")],check=True)
