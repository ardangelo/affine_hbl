"""Compare matched releases at each Sump 07 camera mount."""
import csv
import json
import subprocess
from PIL import Image, ImageDraw
from compare_curves import OUT, BG, WHITE, MUTED, ICE, GOLD, font
from pitch_review import captures
from optics_review import corner

out = OUT.parent/"rigs"
poses = (("left","Left shoulder",6),("center","Centered",6),
         ("near","Right shoulder",5),("far","Right shoulder",7.5))
clips = (("sprint",0,56,"First sprint"),("",116,202,"Vault and sluice"),
         ("sweep",197,248,"Second rail"))


def review(log,stats):
    baseline,_ = captures(out/"default",True)
    title,heading,small = font(31),font(22),font(18,"Regular")
    log.writerow(["frame","rig","capture","refresh"]+
                 [p+"_"+k for p in ("base","original","fit") for k in ("x","y","z","pitch","fov")])
    stats.writerow(["rig","changed_poses","peak_cycles","long_intervals","max_corner"])
    frame = 0
    for key,label,distance in poses:
        original,flips = captures(out/key,True)
        fit,other = captures(out/(key+"-fit"),True)
        assert flips==other and original.keys()==fit.keys()==baseline.keys() and len(fit)==846
        assert all(fit[k][0]==original[k][0]==baseline[k][0] for k in fit)
        for name,shots in ((key,original),(key+"-fit",fit)):
            routes = json.loads((out/name/"handheld.json").read_text())["routes"]
            peak = max(r["prepCycles"]["peak"] for r in routes.values())
            # Clear aggregates intake, crossing and turbines.
            slow = sum(v for k,r in routes.items() if k!="clear"
                       for gap,v in r["refreshIntervals"].items() if int(gap)>2)
            largest = 0
            for row in shots.values():
                with Image.open(row[-1]) as im:
                    largest = max(largest,corner(im,1),corner(im,-1))
            stats.writerow([name,sum(shots[k][1:6]!=original[k][1:6] for k in fit),peak,slow,largest])
        for prefix,start,end,route in clips:
            names = [f"{prefix}{i:04d}" for i in range(start,end)]
            page = Image.new("RGB",(1536,720),BG)
            draw = ImageDraw.Draw(page)
            draw.text((28,17),f"{label}    /    {distance:g} units",WHITE,title)
            draw.text((1508,37),"SUMP 07    /    mGBA    /    "+route,MUTED,heading,anchor="rm")
            for j,(name,color) in enumerate((("Default     Right, 6 units",WHITE),
                                             ("Test mount     Original weights",GOLD),
                                             ("Test mount     Refit",ICE))):
                draw.text((28+500*j,84),name,color,heading)
            draw.text((28,469),"Refit minus original at the same mount",WHITE,heading)
            draw.text((1508,484),"Translation in Q8 steps    /    angles in degrees",MUTED,small,anchor="rm")
            for j,axis in enumerate(("Shoulder","Height","Depth","Pitch","Vertical FOV"),1):
                x = 28+(j-1)*300
                draw.text((x,521),axis,MUTED,small)
                draw.line((x,602,x+271,602),"#3e5766")
                samples = [(fit[k][j]-original[k][j]) for k in names]
                scale = 44/(16,34,24,112,80)[j-1]
                draw.line([(x+i*271/(len(names)-1),602-v*scale) for i,v in enumerate(samples)],ICE,2)
            for i,k in enumerate(names):
                frame += 1
                data = [s[k] for s in (baseline,original,fit)]
                log.writerow([frame,key,k,data[0][0],*(v for s in data for v in s[1:6])])
                panel = page.copy()
                pen = ImageDraw.Draw(panel)
                for j,row in enumerate(data):
                    with Image.open(row[-1]) as im:
                        panel.paste(im.resize((480,320),Image.Resampling.NEAREST),(28+j*500,124))
                for j in range(1,6):
                    x = 28+(j-1)*300
                    dx = x+i*271/(len(names)-1)
                    pen.line((dx,554,dx,650),WHITE,2)
                    v = fit[k][j]-original[k][j]
                    value = f"{v:+d}" if j<=3 else f"{v*360/65536:+.3f}°"
                    pen.text((x+271,521),value,ICE,small,anchor="ra")
                pen.text((28,672),f"Frame {frame:03}    /    Refresh {fit[k][0]}",MUTED,small)
                if k=="0153":
                    panel.save(out/(key+".png"))
                yield panel


if __name__=="__main__":
    command = ["ffmpeg","-v","error","-y","-f","rawvideo","-pix_fmt","rgb24","-s","1536x720",
               "-framerate","16777216/561792","-i","-","-c:v","libx264","-crf","16","-threads","2",
               "-pix_fmt","yuv420p","-movflags","+faststart",str(out/"Rigs.mp4")]
    with (out/"mGBA.csv").open("w") as log, (out/"timings.csv").open("w") as stats, \
            subprocess.Popen(command,stdin=subprocess.PIPE) as movie:
        for panel in review(csv.writer(log),csv.writer(stats)):
            movie.stdin.write(panel.tobytes())
        movie.stdin.close()
        if movie.wait():
            raise RuntimeError("ffmpeg failed")
