"""Pair two recorded mGBA releases by refresh and capture name."""
import csv
import hashlib
import json
from math import ceil
import subprocess

from PIL import Image, ImageDraw

from compare_curves import OUT, FPS, font, BG, WHITE, MUTED, ICE

build = OUT.parent
out = build/"pitch"
before = out/"before"
colors = ("#f5977b",ICE)


def captures(path,positions=False):
    report = json.loads((path/"handheld.json").read_text())
    assert report["romSha256"]==hashlib.sha256((path/"Sump07.gba").read_bytes()).hexdigest()
    directory = path/"handheld-captures"
    shots,flips = {},[]
    for line in (directory/"gba.txt").read_text().splitlines():
        _,kind,name,*fields = line.split("|")
        if kind=="SHOT":
            frame,angle = map(int,fields[:2])
            assert name not in shots
            image = directory/"movie"/(name+".png")
            if positions:
                x,y,z,fov = map(int,fields[2:])
                shots[name] = (frame,x,y,z,angle,fov,image)
            else:
                shots[name] = (frame,angle*360/65536,image)
        if kind=="FLIP":
            flips.append((name,*fields[:3]))
    return shots,flips


def draw(movie,writer):
    old,flips = captures(before)
    new,other = captures(out if (out/"handheld.json").exists() else build)
    assert flips==other and old.keys()==new.keys() and old
    title,label,text = font(30),font(22),font(19,"Regular")
    frame = 0
    for prefix,name in (("walk","Walk to cover"),("sprint","Sprint to cover"),
                        ("sweep","Lateral walk"),("steer","Turn and aim"),("","Full clear")):
        keys = [k for k in old if k[:-4]==prefix]
        assert keys==[f"{prefix}{i:04}" for i in range(len(keys))] and len(keys)>50
        values = [[shots[k][1] for k in keys] for shots in (old,new)]
        low = -ceil(-min(map(min,values)))
        high = ceil(max(map(max,values)))
        def x(i):
            return 112+round(1386*i/(len(keys)-1))
        def y(p):
            return 854-round((p-low)*174/(high-low))
        page = Image.new("RGB",(1536,896),BG)
        d = ImageDraw.Draw(page)
        d.text((36,14),name,WHITE,title)
        d.text((1500,36),"SUMP 07    /    mGBA    /    29.86 Hz",MUTED,label,anchor="rm")
        for left,color,heading in zip((36,780),colors,("Previous   /   Stride pitch","Tuned   /   Independent pitch")):
            d.text((left,64),heading,color,label)
        d.text((36,630),"Camera pitch",WHITE,label)
        d.text((1500,643),"Degrees from level    /    Same scale for both cameras",MUTED,text,anchor="rm")
        for p in (low,(low+high)/2,high):
            d.text((100,y(p)),f"{p:g}°",MUTED,text,anchor="rm")
            d.line((112,y(p),1498,y(p)),"#384b60")
        for series,color in zip(values,colors):
            d.line([(x(i),y(v)) for i,v in enumerate(series)],color,3)
        for i,k in enumerate(keys):
            assert old[k][0]==new[k][0]==old[keys[0]][0]+2*i
            frame += 1
            writer.writerow([frame,name,k,old[k][0],old[k][1],new[k][1]])
            picture = page.copy()
            pen = ImageDraw.Draw(picture)
            for left,color,shots in zip((36,780),colors,(old,new)):
                _,pitch,path = shots[k]
                with Image.open(path) as im:
                    assert im.size==(240,160)
                    picture.paste(im.resize((720,480),Image.Resampling.NEAREST),(left,102))
                pen.text((left,590),f"Pitch   {pitch:+.2f}°",color,label)
                pen.text((left+717,592),f"{i/FPS:.2f} s",MUTED,text,anchor="ra")
            pen.line((x(i),669,x(i),865),WHITE,2)
            if k in ("sweep0120","sprint0032"):
                picture.save(out/(prefix+".png"))
            movie.stdin.write(picture.tobytes())


if __name__=="__main__":
    cmd = ["ffmpeg","-v","error","-y","-f","rawvideo","-pix_fmt","rgb24","-s","1536x896",
           "-framerate","16777216/561792","-i","-","-c:v","libx264","-crf","16","-threads","4",
           "-pix_fmt","yuv420p","-movflags","+faststart",str(out/"mGBA.mp4")]
    with (out/"mGBA.csv").open("w") as log, subprocess.Popen(cmd,stdin=subprocess.PIPE) as movie:
        writer = csv.writer(log)
        writer.writerow(["frame","take","capture","refresh","previous_deg","tuned_deg"])
        draw(movie,writer)
        movie.stdin.close()
        if movie.wait():
            raise RuntimeError("ffmpeg failed")
