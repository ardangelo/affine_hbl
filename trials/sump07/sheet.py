from pathlib import Path
from PIL import Image
import subprocess, base64
from art import CLI, HERE, WORK as root

# Save the game's raw RGBA output losslessly. PhotoCraft scales the indexed poses.
subprocess.run([CLI, 'run', HERE/'art/crew.png', '--cmd', 'image.imageSize', '--params',
                '{"width":768,"height":192,"resample":"nearestNeighbor"}',
                '--out', root/'Roster.png'], check=True)
for key in ['spawn','second','aligned','reload','blocked','portal']:
    Image.frombytes('RGBA',(240,160),(root/(key+'.rgba')).read_bytes()).save(root/(key+'.png'))
s=['<svg width="864" height="756" xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"><rect width="100%" height="100%" fill="#0a1120"/>']
def pic(f,x,y,w,h):
    p=base64.b64encode((root/(f+'.png')).read_bytes()).decode()
    s.append(f'<image x="{x}" y="{y}" width="{w}" height="{h}" xlink:href="data:image/png;base64,{p}"/>')
def label(msg,x,y,c='#e4eef2',size=14):
    s.append(f'<text font-family="DejaVu Sans Mono" font-weight="bold" font-size="{size}" x="{x}" y="{y}" fill="{c}">{msg}</text>')
def line(y):
    s.append(f'<path stroke="#2d4960" d="M48 {y}h768"/>')
label('SUMP 07',48,52,'#ff9752',30)
label('NIGHT SHIFT    /    ART TRIAL',515,50,'#65e6ed',17)
line(72)
label('01    WARDEN    /    WATCH  +  RELOAD',48,100)
label('32 × 32   /   SHOWN AT 3×',605,100,'#89b9c9',13)
s.append('<rect x="48" y="116" width="768" height="192" fill="#27364b"/>')
pic('Roster',48,116,768,192)
line(328)
label('02    ENGINE FRAMES    /    NO HUD',48,355)
label('240 × 160   /   ACTUAL SIZE',602,355,'#89b9c9',13)
for i,(key,name) in enumerate([('spawn','Intake'),('aligned','Watch'),('reload','Reload'),('blocked','Behind the rail'),('portal','Gate crossing'),('second','Turbines')]):
    x=48+(i%3)*264
    y=372+(i//3)*194
    pic(key,x,y,240,160)
    label(name,x,y+177,'#aec8d3',13)
s.append('</svg>')
subprocess.run(['rsvg-convert','-o',root/'Review.png'],input=''.join(s).encode(),check=True)
