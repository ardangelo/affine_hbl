"""Compare two mGBA captures with identical sprint inputs."""
from PIL import Image, ImageDraw, ImageFont
import subprocess
from variant import out, mode
from spacing import read

starts, end = read()
ink, rail, swing = '#edf1ff', '#ffb67c', '#52e1cc'
bold = ImageFont.truetype('NotoSans-Bold.ttf', 28)
text = ImageFont.truetype('NotoSans-Regular.ttf', 22)
small = ImageFont.truetype('NotoSans-Bold.ttf', 18)
room = 'Stepped terrain' if mode == 'terrain' else 'Flat route'
destination = out/'swing'/'Comparison.mp4'


def frame(n):
    pos = min(n, 2*end-n)
    active = next((i for i, t in enumerate(starts) if t < pos < t+16), None)
    canvas = Image.new('RGB', (1504, 692), '#101622')
    draw = ImageDraw.Draw(canvas)
    draw.text((24, 18), 'Handicam    /    Sprint', fill=ink, font=bold)
    label = 'Forward' if n <= end else 'Backtracking'
    draw.text((1480, 20), f'{room}    /    {label}', font=text, fill=ink, anchor='ra')
    shots = []
    for i, (folder, title, color) in enumerate((('handicam','Rail',rail), ('swing','Swing-out',swing))):
        x = 24 + 736*i
        draw.text((x, 76), title, font=bold, fill=color)
        with Image.open(out/folder/f'run0{n+2:02}.png') as image:
            shot = image.convert('RGB')
        shots.append(shot.tobytes())
        canvas.paste(shot.resize((720,480), Image.Resampling.NEAREST), (x, 122))
    if active is None:
        assert shots[0] == shots[1], (n, pos)
    def axis(step):
        return 24 + round(1456*step/end)
    draw.rounded_rectangle((24, 632, 1480, 640), radius=4, fill='#414f6a')
    for i, t in enumerate(starts):
        color = swing if active == i else '#8296b8'
        draw.rounded_rectangle((axis(t), 628, axis(t+16), 644), radius=6, fill=color)
        draw.text((axis(t+8), 652), ('Right','Left','Right')[i], fill=color, font=small, anchor='ma')
    x = axis(pos)
    draw.ellipse((x-10,626,x+10,646), fill=ink, outline='#101622', width=3)
    return canvas


with subprocess.Popen(['ffmpeg','-v','error','-y','-f','rawvideo','-pix_fmt','rgb24',
                       '-s','1504x692','-framerate','16777216/561792','-i','-','-an',
                       '-c:v','libx264','-threads','3','-crf','15','-pix_fmt','yuv420p',
                       '-movflags','+faststart',str(destination)], stdin=subprocess.PIPE) as encoder:
    for n in range(2*end+1):
        image = frame(n)
        if n == starts[1]+5:
            image.save(destination.with_suffix('.png'))
        encoder.stdin.write(image.tobytes())
    encoder.stdin.close()
    if encoder.wait():
        raise SystemExit('Video encoding failed')
