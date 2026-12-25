"""Analyze the isolated gait bench and compare four recorded Sump 07 releases."""
import csv
from math import sqrt
from statistics import mean
import subprocess

from PIL import Image, ImageDraw

from compare_curves import OUT, FPS, font, low_fraction, BG, WHITE, MUTED, ICE, GOLD
from pitch_review import captures

out = OUT.parent/"translation"
variants = ("before","xy","half","full")
colors = ("#ff9283","#b6b1ff",ICE,GOLD)
routes = (("walk","Walk to cover"),("sprint","Sprint to cover"),("sweep","Lateral walk"),
          ("steer","Turn and aim"),("","Full clear"))


def gait_metrics():
    def samples(directory):
        with (directory/"comparison.csv").open() as f:
            return [r for r in csv.DictReader(f) if r["take"] in ("Walk","Sprint")]
    old = samples(out/"before")
    new = samples(out)
    for a,b in zip(old,new,strict=True):
        assert all(a[k]==b[k] for k in a if k not in ("sump_x","sump_y","sump_z"))
    with (out/"metrics.csv").open("w") as f:
        w = csv.writer(f)
        w.writerow("take axis version min_q8 max_q8 rms_q8 step_rms_q8 fraction_below_2hz".split())
        for name in ("Walk","Sprint"):
            for axis in "xyz":
                for version,rows,key in (("KL2",new,axis),("before",old,"sump_"+axis),("half",new,"sump_"+axis)):
                    v = [int(r.get(key,0)) for r in rows if r["take"]==name]
                    w.writerow([name,axis,version,min(v),max(v),sqrt(mean(x*x for x in v)),
                                sqrt(mean((x-y)**2 for x,y in zip(v,v[1:]))),low_fraction(v)])


def movie_frames(writer):
    shots = []
    for variant in variants:
        samples,flips = captures(out/variant,positions=True)
        if shots:
            assert samples.keys()==shots[0].keys() and flips==reference
        else:
            reference = flips
        shots.append(samples)
    writer.writerow(["frame","take","capture","refresh","pitch","fov"]+
                    [v+"_"+axis for v in variants for axis in "xyz"])
    title,label,text = font(32),font(22),font(18,"Regular")
    frame = 0
    boxes = [(32,114),(536,114),(32,506),(536,506)]
    for prefix,name in routes:
        keys = [k for k in shots[0] if k[:-4]==prefix]
        assert keys==[f"{prefix}{i:04}" for i in range(len(keys))] and len(keys)>50
        base = Image.new("RGB",(1536,896),BG)
        pen = ImageDraw.Draw(base)
        pen.text((32,14),name,WHITE,title)
        pen.text((1500,38),"SUMP 07   /   mGBA   /   29.86 Hz",MUTED,label,anchor="rm")
        for (left,top),color,heading in zip(boxes,colors,("Previous","Tuned XY   /   Fixed distance",
                                                       "Tuned XY   /   Half forward","Tuned XY   /   Full forward")):
            pen.text((left,top-39),heading,color,label)
        pen.text((1054,75),"Camera displacement",WHITE,label)
        pen.text((1054,115),"From previous    /    256 steps per unit",MUTED,text)
        pen.text((1054,158),"Half forward",ICE,text)
        pen.text((1214,158),"Full forward",GOLD,text)
        def x(i):
            return 1060+round(432*i/(len(keys)-1))
        for j,axis in enumerate(("X   /   Lateral","Y   /   Vertical","Z   /   Forward"),1):
            y = 124+190*j
            pen.text((1054,y-105),axis,WHITE,label)
            for h in (-64,0,64):
                pen.line((1056,y+h,1496,y+h),"#415369" if not h else "#1d3042")
            for v in ([3,2] if j==3 else [2]):
                pen.line([(x(i),y-(shots[v][k][j]-shots[0][k][j])) for i,k in enumerate(keys)],colors[v],3)
        pen.text((1054,796),"All panels share pitch and lens.",MUTED,text)
        pen.text((1054,828),"Vertical scale    ±64 steps",MUTED,text)
        for i,key in enumerate(keys):
            frame += 1
            data = [s[key] for s in shots]
            a,b,c,d = data
            assert all(s[0]==a[0] and s[4:6]==a[4:6] for s in data)
            assert a[0]==shots[0][keys[0]][0]+2*i
            assert a[3]==b[3] and b[1:3]==c[1:3]==d[1:3]
            writer.writerow([frame,name,key,a[0],a[4],a[5],*(n for r in data for n in r[1:4])])
            page = base.copy()
            pen = ImageDraw.Draw(page)
            for (left,top),s in zip(boxes,data):
                with Image.open(s[-1]) as image:
                    assert image.size==(240,160)
                    page.paste(image.resize((480,320),Image.Resampling.NEAREST),(left,top))
            for j in range(1,4):
                y = 124+190*j
                pen.line((x(i),y-66,x(i),y+66),WHITE,2)
                pen.text((1494,y-90),f"{c[j]-a[j]:+d}",ICE,label,anchor="rm")
            pen.text((32,850),f"{i/FPS:.2f} s     /     Frame {frame:03d}",MUTED,text)
            if key in ("sprint0030","sweep0120","0147"):
                page.save(out/(key+".png"))
            yield page


if __name__=="__main__":
    gait_metrics()
    cmd = ["ffmpeg","-v","error","-y","-f","rawvideo","-pix_fmt","rgb24","-s","1536x896",
           "-framerate","16777216/561792","-i","-","-c:v","libx264","-crf","16","-threads","4",
           "-pix_fmt","yuv420p","-movflags","+faststart",str(out/"Translation.mp4")]
    with (out/"mGBA.csv").open("w") as f, subprocess.Popen(cmd,stdin=subprocess.PIPE) as movie:
        for page in movie_frames(csv.writer(f)):
            movie.stdin.write(page.tobytes())
        movie.stdin.close()
        if movie.wait():
            raise RuntimeError("ffmpeg failed")
