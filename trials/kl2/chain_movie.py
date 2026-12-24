"""Side-by-side mGBA runs at the measured two-refresh cadence."""
import json
import subprocess
from PIL import Image, ImageDraw, ImageFont
from variant import chain_mode, mode, out

assert chain_mode
runs = [(name,json.loads((out/f'{name}.json').read_text())) for name in ('chain','chainwide')]
lifts = [(name,json.loads((out/f'{name}.json').read_text())) for name in ('lowwide','highwide')]
snap = json.loads((out/'snap.json').read_text())
from spacing import read
starts,end = read()
assert all(len(data)==2*end+1 for _,data in runs)
bold = ImageFont.truetype('NotoSans-Bold.ttf',30)
label = ImageFont.truetype('NotoSans-Regular.ttf',23)
small = ImageFont.truetype('NotoSans-Bold.ttf',20)
white,grey,aqua,rose = '#eef2ff','#acb9ce','#5ce2d3','#f490b3'
rooms = ['Arcade','Stacks','Lobby','Gallery']
if mode == 'terrain':
    rooms = ['Stairs','Low gate','Downhill','Uphill']
legs = list(zip([0]+[t+16 for t in starts], starts+[end]))
bends = list(zip(starts,('Right','Left','Right')))


def axis(pos):
    return round(24+1456*pos/end)


def frame(n, file):
    comparison = file == 'PoseChanges'
    vertical = file == 'Height'
    pair = lifts if vertical else runs
    pos = min(n,2*end-n)
    assert all(data[n][7]==pos for _,data in pair)
    back = n>end
    ink = rose if back else aqua
    image = Image.new('RGB',(1504,820),'#0d1525')
    draw = ImageDraw.Draw(image)
    title = 'LAST COPY    /    LAST-TIC CAMERA CHANGE' if comparison else 'LAST COPY    /    FOUR ROOMS'
    if vertical:
        title = 'LAST COPY    /    CAMERA HEIGHT'
    if mode == 'terrain':
        title = title.replace('LAST COPY','TERRAIN')
    draw.text((24,16),title,fill=white,font=bold)
    heading = next((rooms[i] for i,(a,b) in enumerate(legs) if a<=pos<=b),None)
    for t,turn in bends:
        if t<pos<t+16:
            u = (pos-t)/16
            heading = f'{turn} bend    {90*u*u*(3-2*u):.0f}°'
    direction = 'Backtracking' if back else 'Forward'
    draw.text((1480,16),f'{direction}    /    {heading}',font=bold,fill=ink,anchor='ra')
    if comparison:
        sample = snap[n]
        assert sample[7]==pos
        wide = bool(sample[9])
        cycles = (sample[1]+sample[2])*64
        pose = '78°   /   pitch +6°   /   X +0.5' if wide else '68°   /   level   /   X 0'
        turning = any(t<pos<t+16 for t in starts)
        draw.text((24,76),'mGBA    /    Reprojected' if turning else 'mGBA    /    Live view',font=label,fill=white)
        draw.text((744,76),pose,font=label,fill=aqua,anchor='ra')
        draw.text((760,76),'Host    /    Pose-specific endpoints' if turning else 'Same live view',font=label,fill=white)
        with Image.open(out/f'snap{n+2:02}.png') as im:
            a = im.convert('RGB')
        if turning:
            key = 'freshwide' if wide else 'fresh'
            b = Image.frombytes('RGBA',a.size,(out/f'{key}{n+2:02}.rgba').read_bytes()).convert('RGB')
        else:
            b = a
        for x,view in zip((24,760),(a,b)):
            image.paste(view.resize((720,480),Image.Resampling.NEAREST),(x,122))
        draw.rectangle((24,612,1479,616),fill='#263349')
        draw.rectangle((24,612,24+round(1455*cycles/561792),616),fill=ink)
        if turning:
            draw.text((1480,76),'Select at entry',font=label,fill=ink,anchor='ra')
    else:
        for x,(name,data),lens in zip((24,760),pair,('68° level','78°   /   pitch +6°   /   X +0.5')):
            sample = data[n]
            if vertical:
                y = (sample[14]-384)/256
                lens = f'Y {y:+.2f}   /   78°   /   pitch +6°   /   X +0.5'
            draw.text((x,76),lens,font=label,fill=white)
            cycles = (sample[1]+sample[2])*64
            load = f'{100*cycles/561792:.1f}%'
            draw.text((x+720,76),load if vertical else load+' of budget',font=label,fill=grey,anchor='ra')
            with Image.open(out/f'{name}{n+2:02}.png') as shot:
                image.paste(shot.resize((720,480),Image.Resampling.NEAREST),(x,122))
            draw.rectangle((x,612,x+719,616),fill='#263349')
            draw.rectangle((x,612,x+round(719*cycles/561792),616),fill=ink)
    for i,(a,b) in enumerate(legs):
        draw.rectangle((axis(a),685,axis(b),697),fill='#446078')
        draw.text(((axis(a)+axis(b))//2,641),rooms[i],font=label,fill=white,anchor='ma')
    for t,hand in bends:
        draw.rectangle((axis(t),685,axis(t+16),697),fill='#bf93f9')
        draw.text((axis(t+8),707),hand,font=small,fill='#c9adf6',anchor='ma')
    x = axis(pos)
    draw.ellipse((x-11,680,x+11,702),fill=ink,outline='white',width=2)
    draw.text((24,758),'mGBA    /    29.86 FPS    /    561,792 cycles per tic',font=label,fill=grey)
    draw.text((1480,758),f'Position {pos:03} / {end}',font=label,fill=grey,anchor='ra')
    return image


for file in ('Height','FourRooms','PoseChanges'):
    with subprocess.Popen(['ffmpeg','-v','error','-y','-f','rawvideo','-s','1504x820',
            '-pix_fmt','rgb24','-framerate','16777216/561792','-i','-','-c:v','libx264',
            '-crf','15','-pix_fmt','yuv420p','-threads','4','-movflags','+faststart',
            str(out/(file+'.mp4'))],stdin=subprocess.PIPE) as process:
        for n in range(2*end+1):
            shot = frame(n,file)
            if n==starts[int(file=='FourRooms')]+8:
                shot.save(out/(file+'.png'))
            process.stdin.write(shot.tobytes())
        process.stdin.close()
        if process.wait():
            raise RuntimeError('ffmpeg failed')
