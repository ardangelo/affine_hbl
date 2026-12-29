"""Offline gunfire and mechanical synthesis for Kick. No samples, external tools or network."""
import argparse
from math import cos, exp, pi, sin, tanh, tau
from pathlib import Path
from random import Random
import struct
import wave

# Exactly eight source samples per Direct Sound timer period.
RATE = round(8 * 16777216 / 5016)
# In shop::Weapon order. Duration in refreshes, low mode, decay in ms,
# crack strength, bolt time in ms, action resonance, room send.
GUNS = {
    'shot':    (7,  164, 17, 1.10, 42,  855, .22),
    'rifle':   (9,  114, 25, 1.82, 28,  540, .34),
    'scatter': (15,  77, 48,  .94, 127, 362, .45),
    'subgun':  (3,  267,  8, 1.25, 17, 1090, .13),
}


# Mechanical samples are contiguous in the three banks. The high nibble of
# a GBA reload command identifies one of these 4 x 4 contacts.
CONTACTS = ('out', 'seat', 'pull', 'close')
RELOADS = {
    f'{gun}_{kind}': (gun, kind, frames)
    for gun, sizes in zip(GUNS, ((5,5,3,6), (6,6,7,6), (7,6,8,7), (4,5,5,5)))
    for kind, frames in zip(CONTACTS,sizes)
}


def mechanism(name):
    gun, kind, frames = RELOADS[name]
    # Short pistol latch, midrange rifle carrier, heavier shotgun action,
    # light subgun spring. Pitch, scrape density and contact spacing differ.
    pitch = dict(shot=748, rifle=491, scatter=325, subgun=884)[gun]
    stretch = 600/pitch
    length = frames * 56 * 8
    rng = Random(name)
    end = 1000*length/RATE
    # Each contact describes delay (ms), pitch ratio, level, and decay (ms).
    if kind=='out':
        hits = [(0,1.6,.97,5), (6,1.1,.72,8), (end*.56,.56,.62,9)]
        scrape = (6, end*.71, .65)
    elif kind=='seat':
        hits = [(0,.48,1.0,9), (6,.31,1.46,15), (12,1.5,1.12,6), (26,.9,.43,9)]
        scrape = (0, 9, .55)
    elif kind=='pull' and gun=='shot':
        # The slide is already locked back. Only the thumb catch moves.
        hits = [(0,1.6,.59,5), (8,1.1,.74,8)]
        scrape = (0, 5, .12)
    elif kind=='pull':
        hits = [(0,1.23,.79,5), (end*.56,.68,1.17,11), (end*.6,1.81,.84,8)]
        scrape = (1, end*.56, .92)
    else:
        travel = dict(shot=7,rifle=15,scatter=22,subgun=10)[gun]
        hits = [(0,1.36,.96,4), (travel,.53,1.47,11), (travel+3,1.14,1.21,14),
                (travel+10,1.98,.74,9)]
        scrape = (0, travel, 1.08)

    start, stop, strength = scrape
    low = mid = 0.
    data = []
    for i in range(length):
        t = i*1000/RATE
        raw = rng.uniform(-1,1)
        low += .065*(raw-low)
        mid += .33*(raw-mid)
        rasp = 3.4*(mid-low) + .55*(raw-mid)
        x = 0.
        if start <= t < stop:
            progress = (t-start)/(stop-start)
            teeth = sin(tau*(t+.004*t*t)/(4.5*stretch))
            x += strength*rasp*(.66+.33*teeth)*sin(pi*progress)**.5
        for when, ratio, drive, decay in hits:
            age = t-when
            if age < 0:
                continue
            phase = tau*age*.001*pitch*ratio
            # Two inharmonic metal modes over a much shorter broadband strike.
            ring = sin(phase) + .55*sin(1.81*phase) + .24*sin(3.07*phase)
            x += drive*(.62*ring*exp(-age/decay) + (rasp+raw)*exp(-age/2.7))
        data.append(x)
    # Quiet room bounce. Taper to silence before retiring the FIFO cursor.
    delay = round(.013*RATE)
    return [tanh(.86*(x+(.14*data[i-delay] if i>=delay else 0))) *
            min(1,(length-1-i)/180) for i,x in enumerate(data)]


def render(name):
    if name in RELOADS:
        return mechanism(name)
    frames, hz, decay, crack, bolt, metal, wet = GUNS[name]
    rng = Random(name)
    count = frames * 56 * 8
    # Use one pressure source across four noise bands. Remove subsonic drift.
    low = body = mid = air = 0.
    direct = []
    diffuse = []
    for i in range(count):
        t = i * 1000 / RATE
        x = rng.uniform(-1, 1)
        low += .012 * (x-low)
        body += .078 * (x-body)
        mid += .30 * (x-mid)
        air += .78 * (x-air)
        boom, bark, snap = 10*(body-low), 5*(mid-body), 3*(air-mid)
        phase = tau * (hz*t/1000 + 1.42*(1-exp(-t/5)))
        wavefront = sin(phase) + .44*sin(2*phase+.2)
        blast = (1.65*wavefront + .86*boom)*exp(-t/decay)
        blast += crack * (1.55*snap*exp(-t/4) + bark*exp(-t/13))
        if name == 'scatter':
            # An uneven cluster of gas pulses merging into a broad low roar.
            for delay in (3, 8, 13):
                if t >= delay:
                    blast += (.6*bark + .26*snap + .75*boom)*exp(-(t-delay)/23)
        elif name == 'rifle':
            if t >= 6:
                blast += (1.35*bark + .76*snap)*exp(-(t-6)/19)
        elif name == 'subgun':
            blast += (1.6*bark + .83*sin(tau*.6*t))*exp(-t/8)
        else:
            blast += .89*sin(tau*.448*t)*exp(-t/19)
        direct.append(blast * min(1, (i+1)/4))
        # Spring opens, then seats. The scattergun has a separate rack sound.
        action = 0.
        for delay, gain in ((bolt, 1.), (bolt+(42 if name=='scatter' else 6), .77)):
            age = t-delay
            if age >= 0:
                ring = sin(tau*metal*age/1000) + .6*sin(tau*metal*1.59*age/1000)
                action += gain*(ring + .7*bark + .92*snap)*exp(-age/4)
        if name=='scatter' and bolt<t<bolt+42:
            action += .45*bark*sin(pi*(t-bolt)/42)
        diffuse.append(action + wet*(boom + .42*bark)*exp(-t/(1.9*decay)))

    # Early indoor reflections. Progressively darken the return.
    for delay, gain, damping in ((10.7, .95, .52), (23.4, -.71, .36), (39.2, .53, .21), (66, -.36, .12)):
        j = round(delay * RATE/1000)
        wall = 0.
        for i in range(j, count):
            wall += damping*(direct[i-j]-wall)
            diffuse[i] += wet*gain*wall
    data = [a+b for a,b in zip(direct,diffuse)]
    dc = sum(data)/count
    return [tanh(.65*(x-dc))*min(1, (count-i-1)/240) for i,x in enumerate(data)]


def gba(name):
    """Low-pass the same master before decimating to the FIFO sample rate."""
    data = [0.]*48 + render(name) + [0.]*48
    def tap(i):
        sinc = sin(pi*.11*i)/(pi*i) if i else .11
        return sinc*(.42 + .5*cos(pi*i/48) + .08*cos(tau*i/48))
    taps = [tap(i) for i in range(-48,49)]
    return [sum(a*b for a,b in zip(data[i:i+97], taps)) for i in range(0,len(data)-96,8)]


def pcm(name):
    return [round(24200*x) for x in render(name)]


def raw(samples):
    return struct.pack(f'<{len(samples)}h', *samples)


def header(path):
    with path.open('w') as out:
        print('namespace fire {', f'constexpr int rate={RATE};', file=out)
        print('constexpr int16_t pcm[] = {', file=out)
        offsets = [0, 0]  # Unarmed has no samples.
        for name in (*GUNS,*RELOADS):
            data = pcm(name)
            offsets.append(offsets[-1]+len(data))
            for i in range(0,len(data),24):
                print(','.join(map(str,data[i:i+24]))+',', file=out)
        print('};\nconstexpr unsigned offset[] = {', ','.join(map(str,offsets)), '};\n}', file=out)


def preview(path):
    # Each single report followed by a burst for the two automatic weapons.
    reel = [0]*(RATE//6)
    for name in GUNS:
        data = pcm(name)
        assert data[-1]==0 and max(map(abs,data))<=24200
        assert len(gba(name))==GUNS[name][0]*56
        reel.extend(data + [0]*(RATE//2))
        if name in ('rifle','subgun'):
            for i in range(4 if name=='rifle' else 10):
                gap = 12 if name=='rifle' else (4 if not i%2 else 2)
                n = gap*56*8
                reel.extend(data[:n]+[0]*max(0,n-len(data)))
            reel.extend([0]*(RATE//2))
    with wave.open(str(path),'wb') as out:
        out.setparams((1,2,RATE,0,'NONE',''))
        out.writeframes(raw(reel))


def reload_keys():
    """Read the shared authored timeline without requiring a compiler."""
    import re
    source = (Path(__file__).resolve().parents[2]/'game/shop/Kick.hpp').read_text()
    table = source.split('reloadKeys[WeaponCount][13]',1)[1].split('};',1)[0]
    rows = [list(map(int,row.split(','))) for row in re.findall(r'\{([\d,\s]+)\}', table)]
    assert len(rows)==len(GUNS) and all(len(row)==13 for row in rows)
    return rows


def reload_preview(path):
    reel = []
    for gun,keys in zip(GUNS,reload_keys()):
        # A clean take of each reload, in weapon order. Two refreshes per tic.
        take = [0]*(keys[-1]*2*56*8)
        for kind,index in zip(CONTACTS,(2,6,8,9)):
            offset = keys[index]*2*56*8
            clip = pcm(f'{gun}_{kind}')
            assert offset+len(clip)<=len(take) and not any(take[offset:offset+len(clip)])
            take[offset:offset+len(clip)] = clip
        reel.extend(take+[0]*(RATE//3))
    with wave.open(str(path),'wb') as out:
        out.setparams((1,2,RATE,0,'NONE',''))
        out.writeframes(raw(reel))


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path,help='Preview .wav or SDL .hpp')
    parser.add_argument('--reload',action='store_true',help='Render the four timed reloads')
    args = parser.parse_args()
    (header if args.output.suffix=='.hpp' else reload_preview if args.reload else preview)(args.output)
