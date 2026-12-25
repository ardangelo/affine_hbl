"""Align release captures, test lower corners and make the Sump 07 optics reel."""
import csv
import subprocess

from PIL import Image, ImageDraw

from compare_curves import OUT, FPS, font, BG, WHITE, MUTED, ICE, GOLD
from pitch_review import captures
from translation_review import routes

out = OUT.parent/"optics"
variants = ("before","fixed","pan","tuned")
colors = ("#ff9283","#b6b1ff",GOLD,ICE)
axes = (("X   /   Shoulder",36),("Y   /   Height",18),("Z   /   Forward",12),
        ("Pitch",60),("Vertical FOV",30))


def corner(im,side):
    """Side of largest solid square touching the respective lower corner."""
    pixels = im.convert("RGB").load()
    x,y = (0 if side==1 else 239),159
    color = pixels[x,y]
    for n in range(160):
        for i in range(n+1):
            if pixels[x+side*i,y-n]!=color or pixels[x+side*n,y-i]!=color:
                return n
    return 160


def movie_frames(writer):
    shots = []
    for version in variants:
        samples,flips = captures(out/version,positions=True)
        if shots:
            assert samples.keys()==shots[0].keys() and flips==reference
        else:
            reference = flips
        shots.append(samples)
    writer.writerow(["frame","take","capture","refresh"]+
                    [v+"_"+axis for v in variants for axis in ("x","y","z","pitch","fov","left","right")])
    title,label,text = font(32),font(22),font(18,"Regular")
    frame = 0
    boxes = [(32,114),(536,114),(32,506),(536,506)]
    maxima,counts = [0]*4,[0]*4
    for prefix,name in routes:
        keys = [k for k in shots[0] if k[:-4]==prefix]
        assert keys==[f"{prefix}{i:04}" for i in range(len(keys))] and len(keys)>50
        base = Image.new("RGB",(1536,896),BG)
        pen = ImageDraw.Draw(base)
        pen.text((32,14),name,WHITE,title)
        pen.text((1500,38),"SUMP 07   /   mGBA   /   29.86 Hz",MUTED,label,anchor="rm")
        for (left,top),color,heading in zip(boxes,colors,("Previous","Gate clearance",
                                                       "Clearance + lateral pan","Selected   /   Pan + sprint bank")):
            pen.text((left,top-39),heading,color,label)
        pen.text((1054,75),"Change from gate clearance",WHITE,label)
        pen.text((1054,114),"Lateral pan",GOLD,text)
        pen.text((1214,114),"Selected",ICE,text)
        def x(i):
            return 1060+round(432*i/(len(keys)-1))
        for j,(axis,limit) in enumerate(axes,1):
            y = 118+136*j
            pen.text((1054,y-98),axis,WHITE,label)
            for h in (-48,0,48):
                pen.line((1056,y+h,1496,y+h),"#415369" if not h else "#1d3042")
            for v in ([2,3] if j==1 else [3]):
                pen.line([(x(i),y-48*(shots[v][k][j]-shots[1][k][j])/limit)
                          for i,k in enumerate(keys)],colors[v],3)
        for i,key in enumerate(keys):
            frame += 1
            data = [s[key] for s in shots]
            a,b,c,d = data
            assert all(s[0]==a[0] for s in data) and b[2:6]==c[2:6]
            assert a[0]==shots[0][keys[0]][0]+2*i
            page = base.copy()
            pen = ImageDraw.Draw(page)
            log = [frame,name,key,a[0]]
            for v,((left,top),s) in enumerate(zip(boxes,data)):
                with Image.open(s[-1]) as im:
                    assert im.size==(240,160)
                    sizes = [corner(im,side) for side in (1,-1)]
                    log.extend([*s[1:6],*sizes])
                    maxima[v] = max(maxima[v],*sizes)
                    counts[v] += max(sizes)>=32
                    page.paste(im.resize((480,320),Image.Resampling.NEAREST),(left,top))
            writer.writerow(log)
            for j in range(1,6):
                y = 118+136*j
                pen.line((x(i),y-48,x(i),y+48),WHITE,2)
                value = d[j]-b[j]
                unit = f"{value:+d} / 256" if j<=3 else f"{value*360/65536:+.3f}°"
                pen.text((1494,y-94),unit,ICE,label,anchor="rm")
            pen.text((32,850),f"Frame {frame:03d}     /     {(frame-1)/FPS:.2f} s",MUTED,text)
            if key in ("sweep0221","sprint0030","0147"):
                page.save(out/(key+".png"))
            yield page
    print("Largest uniform corners",maxima,"frames >=32",counts)
    assert counts[0] and not any(counts[1:]) and frame==846


if __name__=="__main__":
    cmd = ["ffmpeg","-v","error","-y","-f","rawvideo","-pix_fmt","rgb24","-s","1536x896",
           "-framerate","16777216/561792","-i","-","-c:v","libx264","-crf","16","-threads","4",
           "-pix_fmt","yuv420p","-movflags","+faststart",str(out/"Optics.mp4")]
    with (out/"mGBA.csv").open("w") as f, subprocess.Popen(cmd,stdin=subprocess.PIPE) as movie:
        for page in movie_frames(csv.writer(f)):
            movie.stdin.write(page.tobytes())
        movie.stdin.close()
        if movie.wait():
            raise RuntimeError("ffmpeg failed")
