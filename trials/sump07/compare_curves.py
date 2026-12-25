"""Drive the shared native renderer with decoded and synthetic camera offsets."""
import csv
from cmath import exp
from math import ceil, sqrt, tau
import struct
import subprocess

from PIL import Image, ImageDraw, ImageFont

from camera_tracks import FPS, OUT, UNITS, read

# Same scene, base pose and lens in each take. No Sump running gait between walk and sprint.
MODES = {"Default":0, "Walk":1, "Sprint":2, "OnAiming":4, "OnReload":3, "OnHitFromLeft":5}
NAMES = ["Standing","Walking","Sprinting","Reload","Aim entry","Hit from left"]
BG, WHITE, MUTED, GOLD, ICE = "#091421", "#f7f4ea", "#a4b6c9", "#ffb36a", "#63e5dc"


def font(size, style="Bold"):
    path = subprocess.check_output(["fc-match","-f","%{file}",f"Noto Sans:style={style}"], text=True)
    return ImageFont.truetype(path,size)


def decode(tracks):
    with (OUT/"inventory.csv").open("w") as f:
        writer = csv.writer(f)
        writer.writerow(["take","buf_offset","rate","samples","rotation_keys","position_keys",
                         "seconds","pitch_min_deg","pitch_max_deg","yaw_span_deg","roll_span_deg"])
        for clip in tracks.values():
            samples = [clip.sample(i) for i in range(clip.frames)]
            pitch, yaw, roll = list(zip(*samples))[3:]
            writer.writerow([clip.name,hex(clip.header),clip.rate,clip.frames,len(clip.rotation.times),
                             len(clip.position.times),(clip.frames-1)/clip.rate,
                             min(pitch),max(pitch),max(yaw)-min(yaw),max(roll)-min(roll)])
    rows = []
    with (OUT/"input.txt").open("w") as f:
        for name, mode in MODES.items():
            clip = tracks[name]
            duration = (clip.frames-1)/clip.rate
            for tic in range(ceil(FPS*duration)):
                x,y,z,pitch,yaw,roll = clip.sample(tic*clip.rate/FPS)
                dx,dy,dz = (round(v*256/UNITS) for v in (x,y,z))
                angle = round(pitch*65536/360)
                print(mode,tic,dx,dy,dz,angle,file=f)
                rows.append((name,tic,dx,dy,dz,angle,yaw,roll))
    return rows


def run_probe(rows):
    raw = OUT/"pixels.bin"
    with (OUT/"input.txt").open("rb") as src, raw.open("wb") as dst:
        subprocess.run([OUT/"probe"],stdin=src,stdout=dst,check=True)
    assert raw.stat().st_size == len(rows)*(36+2*240*160*4)
    groups = {name:[] for name in MODES}
    with (OUT/"comparison.csv").open("w") as log, raw.open("rb") as f:
        w = csv.writer(log)
        w.writerow("take tic x y z pitch yaw_deg roll_deg sump_x sump_y sump_pitch sump_z horizon sump_horizon sump_fov virtual_yaw virtual_roll".split())
        for row in rows:
            offsets = struct.unpack("=7i",f.read(28))
            f.seek(2*240*160*4,1)
            sample = (*row,*offsets[:4],*struct.unpack("=2i",f.read(8)),*offsets[4:])
            w.writerow(sample)
            groups[row[0]].append(sample)
    return raw,groups


def low_fraction(values):
    # Parseval over a complete take. Omit DC and sum both signs below 2 Hz.
    n = len(values)
    mean = sum(values)/n
    centered = [v-mean for v in values]
    total = n*sum(v*v for v in centered)
    if not total:
        return None
    return 2*sum(abs(sum(v*exp(-1j*tau*k*i/n) for i,v in enumerate(centered)))**2
                 for k in range(1,ceil(2*n/FPS)))/total


def metrics(groups):
    with (OUT/"metrics.csv").open("w") as f:
        writer = csv.writer(f)
        writer.writerow(["take","source","tics","pitch_min_deg","pitch_max_deg","pitch_rms_deg",
                         "fraction_below_2hz","horizon_min","horizon_max","x_span_q8","y_span_q8","z_span_q8"])
        for name,rows in groups.items():
            for label,p,h,xyz in (("KL2",5,12,(2,3,4)),("Sump07",10,13,(8,9,11))):
                pitch = [r[p]*360/65536 for r in rows]
                horizon = [r[h] for r in rows]
                spans = [max(r[k] for r in rows)-min(r[k] for r in rows) for k in xyz]
                writer.writerow([name,label,len(rows),min(pitch),max(pitch),sqrt(sum(v*v for v in pitch)/len(rows)),
                                 low_fraction(pitch),min(horizon),max(horizon),*spans])


def draw_movie(raw,groups):
    title, label, text = font(32), font(21), font(19,"Regular")
    cmd = ["ffmpeg","-v","error","-y","-f","rawvideo","-pix_fmt","rgb24","-s","1536x896",
           "-framerate","16777216/561792","-i","-","-c:v","libx264","-crf","16","-threads","4",
           "-pix_fmt","yuv420p","-movflags","+faststart",str(OUT/"CameraComparison.mp4")]
    with raw.open("rb") as src, subprocess.Popen(cmd,stdin=subprocess.PIPE) as movie:
        for name,rows in groups.items():
            mode = MODES[name]
            # Show three seconds of the long idle. Include the complete measurement in the CSV.
            count = round(3*FPS) if mode==0 else len(rows)
            page = Image.new("RGB",(1536,896),BG)
            d = ImageDraw.Draw(page)
            d.text((36,14),NAMES[mode],WHITE,title)
            d.text((1500,35),"SUMP 07    /    FIXED VIEW    /    29.86 Hz",MUTED,label,anchor="rm")
            d.text((36,66),"KL2   /   "+name+"   •   XYZ + pitch",GOLD,label)
            d.text((780,66),"Sump 07   /   Handheld   •   XYZ + pitch + FOV",ICE,label)
            d.text((36,644),"Pitch offset",WHITE,label)
            d.text((1500,658),"Same scale   /   degrees above or below the base view",MUTED,text,anchor="rm")
            series = [[r[k]*360/65536 for r in rows] for k in (5,10)]
            extent = max(0.5,ceil(max(abs(v) for values in series for v in values[:count])*2)/2)
            print(name,len(rows),"tics, pitch min / max / RMS",
                  [[round(x,3) for x in (min(s),max(s),sqrt(sum(v*v for v in s)/len(s)))] for s in series])
            def x(i):
                return 126+round(i*1372/(count-1))
            for val in (-extent,0,extent):
                y = 780-round(val*82/extent)
                d.text((98,y),f"{val:+.1f}°",MUTED,text,anchor="rm")
                d.line((126,y,1498,y),"#486177" if val==0 else "#21374b")
            for values,color in zip(series,(GOLD,ICE)):
                d.line([(x(i),780-v*82/extent) for i,v in enumerate(values[:count])],color,3)
            for i,row in enumerate(rows):
                src.seek(28,1)
                if i>=count:
                    src.seek(2*240*160*4+8,1)
                    continue
                frame = page.copy()
                pen = ImageDraw.Draw(frame)
                for j,(left,color) in enumerate(((36,GOLD),(780,ICE))):
                    pixels = Image.frombytes("RGBA",(240,160),src.read(240*160*4))
                    frame.paste(pixels.resize((720,480),Image.Resampling.NEAREST),(left,108))
                    pen.text((left,598),f"Pitch   {series[j][i]:+.2f}°",color,label)
                    pen.text((left+714,600),f"{i/FPS:.2f} s",MUTED,text,anchor="ra")
                src.seek(8,1)
                pen.line((x(i),686,x(i),877),WHITE,2)
                if (mode,i) in [(2,60),(1,64)]:
                    frame.save(OUT/f"{name}.png")
                movie.stdin.write(frame.tobytes())
        movie.stdin.close()
        if movie.wait():
            raise RuntimeError("ffmpeg failed")


if __name__ == "__main__":
    OUT.mkdir(parents=True,exist_ok=True)
    pixels, batches = run_probe(decode(read()))
    try:
        metrics(batches)
        draw_movie(pixels,batches)
    finally:
        pixels.unlink()
