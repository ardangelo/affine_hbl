"""Build the vocal tracker and shared effects kit, using only Python's standard library."""
from math import exp, sin, tau, tanh
from pathlib import Path
import json
from random import Random
import sys

from ..score import compile_bank, sample, midi, rate

# Stylized spectral peaks in Hz. Each target is rendered at the intended pitch
# to keep resonances in place as the melody moves.
vowels = {
    "a": (830, 1340, 2770), "e": (570, 1180, 2580),
    "i": (325, 2530, 3290), "o": (505, 925, 2750),
    "u": (350, 740, 2320), "n": (260, 1450, 2550),
    "l": (385, 1530, 2850), "ai": (650, 1780, 2650),
    "ao": (680, 1090, 2580), "ie": (560, 2190, 3070),
}
# Attack, open nucleus and coda. Times are in pairs of GBA refreshes.
phones = {
    "ni":  ("n", "i", "i"), "he": ("h", "e", "e"), "wo": ("u", "o", "o"),
    "tiao": ("t", "i", "a", "ao", "u"), "ya": ("i", "a", "a"),
    "hong": ("h", "o", "n"), "shan": ("sh", "a", "n"),
    "yao": ("i", "a", "ao", "u"), "yi": ("i", "i", "i"),
    "qi": ("q", "i", "i"), "dao": ("d", "a", "ao", "u"),
    "tian": ("t", "i", "ie", "n"), "liang": ("l", "i", "a", "n"),
    "zhan": ("zh", "a", "n"), "zhu": ("zh", "u", "u"),
    "kuai": ("k", "u", "a", "ai", "i"), "lai": ("l", "a", "ai", "i"),
}
# Original eight-bar refrain. Durations are sixteenths and '_' is a breath.
bars = [
    "ni:D4:3 he:E4:2 wo:F#4:7 _:4",
    "tiao:E4:5 ya:C#4:2 tiao:A3:7 _:2",
    "ni:C#4:4 hong:F#4:7 _:5",
    "shan:D4:5 ya:E4:2 shan:F#4:7 _:2",
    "ni:D4:3 he:E4:2 wo:F#4:7 _:4",
    "yao:A4:5 ya:F#4:2 yao:C#4:7 _:2",
    "yi:B3:3 qi:D4:4 dao:E4:6 _:3",
    "tian:C#4:4 liang:A3:10 _:2",
]


def wave(target, frequency):
    peaks = vowels[target]
    def gain(f):
        return sum(w/(1+((f-p)/b)**2) for w,p,b in zip(
            (1,.60,.28), peaks, (105,130,180))) + .055
    spectrum = [gain(frequency*k)/k**.37 for k in range(1,16)]
    if target=="n":
        spectrum = [1,.35,.1,.08]
    xs=[sum(g*sin(tau*(i+.5)*k/32) for k,g in enumerate(spectrum,1)) for i in range(32)]
    amp=7.48/max(map(abs,xs))
    v=[round(7.5+amp*x) for x in xs]
    return tuple((a<<4)|b|(c<<12)|(d<<8) for a,b,c,d in zip(*[iter(v)]*4))


def sampled(name, cycles, length, f):
    # Noise attacks precede a set of short loops. Stretch the vowel body,
    # preserving quick transitions at both ends even on long held notes.
    noise,attack={"he":(1,1),"tiao":(2,2),"hong":(1,2),"shan":(3,3),
                  "qi":(4,3),"dao":(5,1),"tian":(2,2)}.get(name,(0,0))
    rows=[(None,noise if i==0 else 0) for i in range(attack)]
    cycles=cycles[min(cycles,key=lambda k:abs(int(k)-f))]
    n=length-attack
    assert n>=5
    for i in range(n):
        t=i/(n-1)
        u=.29*(1-exp(-i/1.9))+.40*t+.31*exp(-(n-1-i)/2.1)
        index=round(u*(len(cycles)-1))
        code=cycles[index]
        assert len(code)==32
        points=[int(x,16) for x in code]
        wave=tuple((a<<4)|b|(c<<12)|(d<<8) for a,b,c,d in zip(*[iter(points)]*4))
        pitch=f*(1-.11*exp(-i/1.8)+.014*sin(i*1.09)*min(1,i/9)-.052*exp(-(n-1-i)/1.6))
        volume=3 if i==n-1 else 2 if i==0 or i==n-2 else 1
        rows.append((wave,(volume<<13)|(2048-round(65536/pitch))))
    return rows


def vocals(out, emit, spoken=False, recorded=False):
    if recorded:
        loops=json.loads(Path(__file__).with_name('sunny.json').read_text())['cycles']
    shapes = {}
    def syllable(name, f, length, shout=False):
        if name=="_":
            return [(0,0)]*length
        if recorded:
            return [(shapes.setdefault(w,len(shapes)+1) if w else 0,v)
                    for w,v in sampled(name,loops[name],length,f)]
        sequence=phones[name]
        rows=[]
        for i in range(length):
            t=i/length
            attack=2 if length>=10 else 1
            if i<attack:
                unit=sequence[0]
            elif i==attack and len(sequence)>=4 and (sequence[0] not in vowels or name=="liang"):
                unit=sequence[1]
            elif t>=.83:
                unit=sequence[-1]
            elif t>=.62 and (len(sequence)==5 or name in ("yao","dao","lai")):
                unit=sequence[-2]
            else:
                unit=sequence[-3] if len(sequence)==5 or name in ("yao","dao","lai") else sequence[-2]
            if unit not in vowels:
                noise={"h":1,"t":2,"sh":3,"q":4,"d":5,"zh":6,"k":7}[unit]
                rows.append((0,noise if i==0 else 0))
                continue
            pitch=f*(1-.094*exp(-i/1.2)+.014*sin(i*1.1)*min(1,i/8))
            if shout:
                pitch=f*(1.21-.41*t+.025*sin(i*2))
            elif i==length-1:
                pitch*=.965
            shape=wave(unit,f)
            index=shapes.setdefault(shape,len(shapes)+1)
            volume=3 if i==length-1 or unit=="n" else 2 if i==0 or i==length-2 else 1
            rows.append((index, (volume<<13) | (2048-round(65536/pitch))))
        return rows
    track=[]
    for bar in bars:
        start=len(track)
        for token in bar.split():
            name,*notes,count=token.split(':')
            f=440*2**((midi(notes[0])-69)/12) if notes else 0
            track.extend(syllable(name,f,int(count)*4))
        assert len(track)-start==64
    for label,words in [] if spoken else [('halt',[('zhan',185),('zhu',152)]),('hurry',[('kuai',225),('lai',196)])]:
        out.append(f"constexpr unsigned {label}={len(track)};")
        for word,f in words:
            track.extend(syllable(word,f,8,True))
    assert len(shapes)<256 and len(track)==(512 if spoken else 544)
    emit('uint16_t','vowel', (n for s in shapes for n in s))
    emit('uint8_t','unit',(a for a,b in track))
    emit('uint16_t','tone',(b for a,b in track))
    print("Waveforms",len(shapes),"vocal bytes",len(shapes)*16+len(track)*3)


kit=[('kick',6),('clap',6),('rim',3),('shot',10),('rifle',11),('scatter',17),
     ('flyby',9),('echo',22),('boot',5),('heel',5),('rail',8),('swell',27),('chime',10)]


def effects(kind, frames):
    if kind not in ('shot','rifle','scatter','flyby','echo','heel'):
        for v in sample(kind,frames):
            yield round(v*(.66 if kind in ('clap','kick') else 1))
        return
    rng=Random(kind)
    low=last=0
    values=[]
    for i in range(frames*96):
        t=i/rate
        r=rng.uniform(-1,1)
        low+=.24*(r-low)
        hp=r-last
        last=r
        if kind=='shot':
            y=(1.6*r+1.2*sin(tau*(135*t+1.4*(1-exp(-180*t)))))*exp(-44*t)
            y+=1.3*low*exp(-19*t)
            if t>.064: y+=.32*hp*exp(-110*(t-.064))
        elif kind=='rifle':
            y=2.6*hp*exp(-70*t)+.85*r*exp(-21*t)
            y+=.68*sin(tau*(1940*t-3100*t*t))*exp(-36*t)
            if t>.014: y+=.78*hp*exp(-62*(t-.014))
        elif kind=='scatter':
            y=(1.6*sin(tau*(57*t+.96*(1-exp(-90*t))))+2.7*low)*exp(-11*t)
            y+=r*sum(1.5*exp(-56*(t-s)) for s in (0,.012,.021,.037) if t>=s)
        elif kind=='flyby':
            # Two closely spaced transients, a brief moving resonance and a
            # separate scatter off the lip of cover.
            y=2.6*hp*exp(-155*t)+1.4*r*exp(-58*t)
            y+=.39*sin(tau*(2250*t-11300*t*t))*exp(-((t-.032)/.018)**2)
            if t>.006: y+=2.6*hp*exp(-190*(t-.006))
            if t>.042: y+=(1.65*low+.14*sin(745*tau*t))*exp(-38*(t-.042))
            if t>.077: y+=.38*hp*exp(-97*(t-.077))
        elif kind=='echo':
            y=(1.6*low+.3*r+.15*sin(tau*98*t))*sum(
                v*exp(-23*(t-s)) for s,v in ((0,1),(.093,.52),(.196,.30)) if t>=s)
        else:
            y=(.5*hp*exp(-120*t)+low+.72*sin(147*tau*t))*exp(-32*t)
        values.append(tanh(y))
    for i,y in enumerate(values):
        if kind in ('shot','rifle','scatter'):
            y+=sum(g*values[i-lag] for lag,g in [(63,.30),(131,.21),(208,.13)] if i>=lag)
        gain={'echo':64,'heel':48,'scatter':101,'flyby':94}.get(kind,103)
        yield round(gain*max(-1,min(1,y))*min(1,(len(values)-i-1)/55))


# The spoken bank trades shorter tails for two high-priority callouts.
short=[("kick",5),("clap",5),("rim",2),("shot",8),("rifle",9),("scatter",15),
       ("flyby",7),("echo",17),("boot",4),("heel",4),("rail",6),("swell",16),
       ("chime",7),("halt",22),("hurry",20)]


def spoken_effects(kind, frames):
    if kind in ("halt","hurry"):
        data=Path(__file__).with_name("guards.pcm").read_bytes()
        assert len(data)==42*96
        clip=data[:22*96] if kind=="halt" else data[22*96:]
        return (x if x<128 else x-256 for x in clip)
    return effects(kind,frames)


if __name__=='__main__':
    folder=Path(sys.argv[1])
    if folder.name in ("speech","sunny"):
        compile_bank(folder,short,spoken_effects,lambda out,emit: vocals(out,emit,True,folder.name=="sunny"))
    else:
        compile_bank(folder,kit,effects,vocals)
