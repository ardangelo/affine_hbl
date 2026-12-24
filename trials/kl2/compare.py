"""Produce a synchronized diagnostic sheet from the two sets of frames."""
import json
import math
import subprocess
import sys
from PIL import Image, ImageDraw, ImageFont, ImageChops
from variant import mode, out

font = ImageFont.truetype('NotoSans-Regular.ttf',23)
bold = ImageFont.truetype('NotoSans-Bold.ttf',24)

# The slower second pass makes the 15 intermediate images easier to inspect.
def movie(source, filename):
    subprocess.run(['ffmpeg','-loglevel','error','-y','-framerate','16777216/561792',
                '-i',str(out/f'{source}%02d.png'),'-filter_complex',
                '[0:v]split[a][b];[a]tpad=start_duration=0.5:start_mode=clone:stop_duration=0.5:stop_mode=clone[c];'
                '[b]setpts=3*PTS,tpad=stop_duration=0.5:stop_mode=clone[d];[c][d]concat=n=2:v=1:a=0,fps=30',
                '-pix_fmt','yuv420p','-c:v','libx264','-crf','15','-threads','3','-movflags','+faststart',
                str(out/filename)],check=True)


def compare_planes():
    columns = [(out, 'Two planes', 'Original map', '#b9caff'),
               (out/'single', 'One plane', 'Original map', '#ffbf97'),
               (out/'aligned', 'One plane', 'Lower gallery counter', '#9ce8e4')]
    for folder, *_ in columns:
        if (folder/'verified.txt').read_bytes() != (folder/'study.txt').read_bytes():
            raise ValueError(f'Replay {folder} before comparing projections')
    for i in range(45):
        image = Image.new('RGB', (1520, 822), '#0d1626')
        draw = ImageDraw.Draw(image)
        for j, (folder, title, detail, color) in enumerate(columns):
            x = 20 + j*500
            draw.text((x, 14), title, font=bold, fill=color)
            draw.text((x, 48), detail, font=font, fill='#dce5f5')
            for y, name in [(94,'gba'), (426,'wide-gba')]:
                with Image.open(folder/f'{name}{i:02}.png') as im:
                    image.paste(im.resize((480,320),Image.Resampling.NEAREST), (x,y))
        t = min(1,max(0,(i-12)/16))
        angle = 90*t*t*(3-2*t)
        draw.text((20,766),'mGBA    /    Top 68° level    /    Bottom 78° pitched +6°',font=font,fill='#adbed7')
        draw.text((1500,768),f'Tic {i:02} of 44    /    {angle:.1f}° right',
                  font=font,anchor='ra',fill='#9ce8e4')
        image.save(out/f'planes{i:02}.png')
    movie('planes','Planes.mp4')


def compare_layouts():
    if mode != 'dual':
        raise ValueError('Run --layouts from the default output tree')
    columns = [('aligned','Paired counters'), ('open','Open floor'),
               ('canopy','Overhead beams'), ('offset','Exit counter only')]
    for layout, _ in columns:
        folder = out/layout
        for stamp in ('verified.txt','sweep.txt'):
            if (folder/stamp).read_bytes() != (folder/'study.txt').read_bytes():
                raise ValueError(f'Run stress for {layout} before comparing layouts')

    # Only the overhead profile differs between open and canopy. Where
    # their colors coincide, an individual column can hide the bottom edge.
    # Measure the last changed row in six screen pixels per side of center.
    for hand in ('left','right'):
        gaps = []
        for pose in range(70):
            for tick in (28,70):
                name = f'{hand}-{pose*84+tick:04}.png'
                with Image.open(out/'canopy'/name) as a, Image.open(out/'open'/name) as b:
                    diff = ImageChops.difference(a.convert('RGB'),b.convert('RGB'))
                    edges = [diff.crop((x,0,x+6,92)).getbbox() for x in (114,120)]
                    assert all(edges), name
                    gaps.append(abs(edges[0][3]-edges[1][3]))
        print(f'{hand} beam silhouette, {gaps.count(0)}/140 exact, maximum {max(gaps)} px')
        assert max(gaps) <= 2

    for prefix, title, lens in (('gba','Layouts','68° level'),
                                ('wide-gba','LayoutsWide','78°   /   pitch +6°   /   X +0.5')):
        for i in range(45):
            image = Image.new('RGB', (2048,800), '#0d1626')
            draw = ImageDraw.Draw(image)
            for j,(layout,label) in enumerate(columns):
                x = 96+488*j
                draw.text((x,10),label,font=bold,fill='#e4ebf8')
                for y,hand in ((56,'left-'),(392,'')):
                    with Image.open(out/layout/f'{hand}{prefix}{i:02}.png') as im:
                        image.paste(im.resize((480,320),Image.Resampling.NEAREST),(x,y))
            for y,sign,label,color in ((216,-1,'Left','#97ded9'),(552,1,'Right','#ffc49e')):
                tip = 48+sign*24
                draw.line([(48-sign*18,y),(48-sign*18,y-28),(tip,y-28)], fill=color, width=5)
                draw.polygon([(tip,y-28),(tip-sign*15,y-40),(tip-sign*15,y-16)],fill=color)
                draw.text((48,y+8),label,font=bold,anchor='ma',fill=color)
            t = min(1,max(0,(i-12)/16))
            angle = 90*t*t*(3-2*t)
            draw.text((96,738),f'mGBA    /    Single plane    /    {lens}',font=font,fill='#adbed7')
            draw.text((2040,738),f'Tic {i:02} of 44    /    {angle:.1f}°',
                      font=bold,anchor='ra',fill='#9ce8e4')
            image.save(out/f'{title}{i:02}.png')
        movie(title,title+'.mp4')


if '--layouts' in sys.argv:
    compare_layouts()
    sys.exit()

if '--planes' in sys.argv:
    compare_planes()
    sys.exit()

prefix = (out/'comparison-source.txt').read_text()
source = 'mGBA' if prefix=='gba' else 'Native'


def sheet(name, left, right, caption=''):
    for i in range(45):
        shot = Image.new('RGB', (1500, 608), '#0d1626')
        draw = ImageDraw.Draw(shot)
        for x, (stem, label), color in ((22, left, '#9ce8e4'), (758, right, '#ff99c6')):
            draw.text((x, 14), label, font=bold, fill=color)
            with Image.open(out/f'{stem}{i:02}.png') as im:
                shot.paste(im.resize((720, 480), Image.Resampling.NEAREST), (x, 64))
        t = min(1, max(0, (i-12)/16))
        angle = 90*t*t*(3-2*t)
        draw.text((22, 555), f'{caption}Frame {i+1:02} of 45', font=font, fill='#e2e9f2')
        draw.text((1478, 555), f'{angle:04.1f}° right', font=font, fill='#e2e9f2', anchor='ra')
        start = 605 if caption else 246
        draw.line((start, 574, 1270, 574), fill='#344863', width=4)
        x = round(start+(1270-start)*i/44)
        draw.line((start, 574, x, 574), fill='#7ceada', width=4)
        draw.ellipse((x-8, 566, x+8, 582), fill='#7ceada')
        shot.save(out/f'{name}{i:02}.png')


sheet('compare', ('eye', 'SubMarket    /    Entry bounds'),
      (prefix, f'Last Copy    /    {source}   240 × 160'))
movie('compare', 'Comparison.mp4')
if prefix == 'gba' and (out/'wide-gba44.png').exists():
    sheet('camera', ('gba', '68° vertical FOV    /    Level'),
          ('wide-gba', '78° vertical FOV    /    +6° pitch    /    X +0.5'),
          'Last Copy    /    mGBA    /    ')
    movie('camera', 'Runtime.mp4')

# Both runs start from power-on with Up held. Show measured work units
# rather than estimating progress from camera position.
if prefix == 'gba' and (out/'progress.json').exists():
    runs = json.loads((out/'progress.json').read_text())
    for i in range(len(runs['approach'])):
        shot = Image.new('RGB', (1500, 762), '#0d1626')
        draw = ImageDraw.Draw(shot)
        for x, name, title, color in (
            (22, 'approach', 'Uninterrupted approach', '#9ce8e4'),
            (758, 'changed', 'Camera change at turn entry', '#ff99c6')
        ):
            frame, a, b, offset, pitch, front, back, step, _, wide, _ = runs[name][i]
            draw.text((x, 14), title, font=bold, fill=color)
            draw.text((x+720, 16), f'{78 if wide else 68}° FOV   /   {pitch/182-6:+.0f}° pitch',
                      font=font, anchor='ra', fill='#e2e9f2')
            with Image.open(out/f'{name}{i:02}.png') as im:
                shot.paste(im.resize((720,480), Image.Resampling.NEAREST), (x,64))
            if step < 12:
                caption = f'Approach   {step} / 12'
            elif step == 12:
                caption = 'Turn ready' if front == back == 113 else 'Rebuilding views'
            elif step < 28:
                t = (step-12)/16
                caption = f'Turning   {90*t*t*(3-2*t):.1f}°'
            else:
                caption = 'Gallery'
            draw.text((x, 558), caption, font=bold, fill=color)
            draw.text((x+720, 560), f'{(a+b)*64:,} cycles    /    2 refreshes', font=font,
                      anchor='ra', fill='#e2e9f2')
            for y, label, count in ((623, 'Incoming', front), (670, 'Outgoing', back)):
                draw.text((x,y), label, font=font, anchor='lm', fill='#e2e9f2')
                draw.rectangle((x+145,y-5,x+615,y+5),fill='#344863')
                if count:
                    draw.rectangle((x+145,y-5,x+145+round(470*count/113),y+5),fill=color)
                draw.text((x+720,y), f'{count}/113',font=font,anchor='rm',fill=color)
        draw.text((750, 722), f'LAST COPY     /     mGBA     /     Tic {i:02}     /     {1000*i*561792/16777216:.0f} ms',
                  font=font, anchor='mm', fill='#adbed7')
        shot.save(out/f'prepare{i:02}.png')
    movie('prepare', 'Preparation.mp4')

# Optional A/B review. Keep the original emulator captures outside the ROM.
def read_track(folder):
    return [tuple(int(v)/256 for v in row.split()[:2])
            for row in (out/folder/'track.txt').read_text().splitlines()]


def motion(folder, label_before, filename):
    if prefix != 'gba' or not all((out/folder/f'gba{i:02}.png').is_file() for i in range(45)):
        return
    track = read_track('.')
    previous = (read_track(folder) if folder != 'fixed' else
                [(max(0,i-28)/4, min(0,i-12)/4) for i in range(45)])
    for i in range(45):
        shot = Image.new('RGB',(1500,756),'#0d1626')
        draw = ImageDraw.Draw(shot)
        t = min(1,max(0,(i-12)/16))
        angle = 90*t*t*(3-2*t)
        for x, path, label, stem, color in (
            (22, previous, label_before, folder+'/gba', '#ff99c6'),
            (758, track, 'Full speed    /    Map depths', 'gba', '#9ce8e4')
        ):
            draw.text((x,14),label,font=bold,fill=color)
            draw.text((x+720,15),'mGBA    /    240 × 160',font=font,fill='#aebed4',anchor='ra')
            with Image.open(out/f'{stem}{i:02}.png') as im:
                shot.paste(im.resize((720,480), Image.Resampling.NEAREST), (x,64))
            # Rotate the plan 45 degrees to fit the strip below each view.
            route = [(x+144+21*(r+f),568+21*(r-f)) for r,f in path]
            draw.line(route, '#455976',width=5)
            draw.line(route[:i+1],color,width=5)
            u,v = route[i]
            a = math.radians(angle-45)
            draw.line((u,v,u+23*math.cos(a),v+23*math.sin(a)),color,width=5)
            draw.ellipse((u-8,v-8,u+8,v+8),fill=color)
            travel = math.dist(path[max(i,1)],path[max(i,1)-1])
            draw.text((x+343,584),'Camera speed',font=font,fill='#aebed4')
            draw.text((x+720,584),f'{travel:.3f} units/tic',font=bold,fill=color,anchor='ra')
            draw.rectangle((x+343,636,x+720,643),fill='#344863')
            if travel:
                draw.rectangle((x+343,636,x+343+round(377*min(1,4*travel)),643),fill=color)
        draw.text((750,720), f'LAST COPY     /     Tic {i:02} of 44     /     {angle:04.1f}° right',
                  font=font,anchor='mm',fill='#adbed7')
        shot.save(out/f'roll{i:02}.png')
    movie('roll',filename)


motion('fixed','Fixed pivot','Rolling.mp4')
motion('slow','Previous rolling turn','FullSpeed.mp4')
