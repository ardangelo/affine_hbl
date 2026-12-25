"""Caption the three unmodified emulator captures, with lyric timing from the tracker."""
from functools import lru_cache
import os
from pathlib import Path
import subprocess
import wave

from PIL import Image, ImageDraw, ImageFont
from .bank import bars

root=Path("build/audio")/{"1":"vox","2":"speech","3":"sunny"}[os.environ.get("VOX","3")]
hz=16777216/280896
lyrics=[
    ("你和我","You and me"), ("跳呀跳","Dance, dance away"),
    ("霓虹","Neon lights"), ("闪呀闪","Blinking on and off"),
    ("你和我","You and me"), ("摇呀摇","Swaying side to side"),
    ("一起到","Together until"), ("天亮","Daybreak"),
]
scenes = {
    "Pearl-FM":[
        (0,"The arcade","Detuned pulses, bowed metal and a bell"),
        (282,"On foot","Heel strikes, footsteps and two vault landings"),
        (590,"Radio in the distance","The melody emerges from the drone"),
        (730,"Stockroom radio","Pulse lead, plucked chords and sampled drums"),
        (2640,"Instrumental break","The bass takes back the wave channel"),
        (2760,"Leaving the stockroom","The radio fades behind the footsteps"),
        (2920,"Back to the arcade","Low pulses drift apart again"),
    ],
    "Soundcheck":[
        (0,"Pistol","Indoor  /  short pop, slide and early reflections"),
        (104,"Rifle","Indoor  /  high crack and a second transient"),
        (165,"Shotgun","Indoor  /  staggered bursts and falling bass"),
        (243,"Pistol","Outdoor preset  /  delayed reflections"),
        (327,"Rifle","Outdoor preset  /  delayed reflections"),
        (408,"Shotgun","Outdoor preset  /  delayed reflections"),
        (490,"Incoming fire","Two passes from left to right over cover"),
        (566,"站住！   Stop!","Guard call  /  zhàn zhù"),
        (632,"快来！   Hurry over!","Guard call  /  kuài lái"),
    ],
    "Combat":[
        (0,"Arcade entrance","R + Start selects combat"),
        (88,"站住！   Stop!","The lookout challenges the player"),
        (168,"Incoming fire","A shot hits cover before the player fires"),
        (236,"Reload","Magazine out and back in"),
        (296,"Crossing","Vault landing and footsteps"),
        (408,"快来！   Hurry over!","A second guard calls for help"),
        (497,"Under cover","Listen for the snap and the stereo pass"),
        (638,"Reload","The last exchange"),
        (742,"Three shots","Seven shots in total, all three health points left"),
    ],
}
labels=["01   /   STOCKROOM", "02   /   SOUND TEST", "03   /   COMBAT"]
def font(name,size):
    path=subprocess.check_output(['fc-match',name,'-f','%{file}'],text=True)
    return ImageFont.truetype(path,size,index=2 if path.endswith('.ttc') else 0)

title=font('Noto Sans CJK SC',38)
detail=font('Noto Sans CJK SC',22)
mono=font('Source Code Pro',19)
yellow='#ffda78'
cyan='#5ff5ec'
white='#f3f5fc'
@lru_cache(maxsize=80)
def footer(part,label,note,highlight):
    panel=Image.new('RGB',(960,156),'#101221')
    draw=ImageDraw.Draw(panel)
    draw.text((30,25),'PEARL FM   /   GBA',font=mono,fill=cyan,anchor='lm')
    draw.text((930,25),labels[part],font=mono,fill=cyan,anchor='rm')
    if highlight is None:
        draw.text((30,73),label,font=title,fill=white,anchor='lm')
    else:
        for i,char in enumerate(label):
            draw.text((30+53*i,73),char,font=title,fill=yellow if i==highlight else white,anchor='lm')
    draw.text((30,123),note,font=detail,fill='#bdc2dd',anchor='lm')
    return panel.tobytes()

def caption(part,name,frame):
    if not part and 848<=frame<2640:
        bar=(frame-592)//128%8
        label,note=lyrics[bar]
        position=(frame-592)%128
        index=None
        pinyin=[]
        for i,token in enumerate(bars[bar].split()):
            syllable=token.split(':')[0]
            length=int(token.split(':')[-1])*8
            if syllable!='_':
                pinyin.append(syllable)
                if 0<=position<length:
                    index=i
            position-=length
        return footer(part,label,'  '.join(pinyin)+'     /     '+note,index)
    _,label,note=max(x for x in scenes[name] if x[0]<=frame)
    return footer(part,label,note,None)


def build():
    # The unscaled top is the original frame. Generate a separate caption strip.
    path=root/'Showcase.wav'
    cut=[]
    with wave.open(str(path),'wb') as dest:
        for name in scenes:
            with wave.open(str(root/(name+'.wav'))) as src:
                if not dest.tell(): dest.setparams(src.getparams())
                dest.writeframes(src.readframes(src.getnframes()))
                cut.append(round(dest.tell()*hz/(2*dest.getframerate())))
    cmd=['ffmpeg','-v','error','-y','-f','rawvideo','-pixel_format','rgb24',
         '-video_size','960x796','-framerate','16777216/561792','-i','-','-i',str(path),
         '-c:v','libx264','-preset','fast','-threads','5','-crf','16','-pix_fmt','yuv420p',
         '-c:a','aac','-b:a','192k','-movflags','+faststart',str(root/'Showcase.mp4')]
    with subprocess.Popen(cmd,stdin=subprocess.PIPE) as proc:
        written=0
        for part,name in enumerate(scenes):
            with (root/(name+'-frames.raw')).open('rb') as fp:
                frame=0
                while written < cut[part]:
                    data=fp.read(240*160*4)
                    src=Image.frombytes("RGBA",(240,160),data).convert('RGB')
                    proc.stdin.write(src.resize((960,640),Image.Resampling.NEAREST).tobytes())
                    proc.stdin.write(caption(part,name,frame))
                    frame+=2
                    written+=1
        proc.stdin.close()
        assert proc.wait()==0

if __name__=='__main__':
    build()
