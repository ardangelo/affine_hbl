"""Generate the Stage stereo mixer's coefficients for the two song charts."""
import argparse
from math import cos, exp, pi, sin, sqrt, tau, tanh
from pathlib import Path
from random import Random

from .score import (FPS, HITS, KIT, LENGTH, compile_song, dictionary, waves)
from .effects import rng, spoken_effects

# Lengths in refreshes, in the same order as the source kit. Keep both
# speech tails. The first two source refreshes in each are nearly silent.
RATE = 56
DURATION = dict(zip(KIT, (4,4,2,6,6,11,6,13,3,3,5,10,6,20,18,4,4,4,4), strict=True))
CALLS = ('halt','hurry')
# Centered material can use every code even for quiet instruments.
LEVEL = dict(kick=5, clap=2, tom=6, both=6, airkick=3, airclap=1,
             swell=5, chime=2)


def resample(signal, rate):
    """Convert 96 samples/refresh with a centered Blackman-windowed sinc."""
    ratio = rate/96
    cutoff = .91*ratio
    phases = {}
    result = []
    padded = [0]*32 + signal + [0]*32
    for i in range(len(signal)*rate//96):
        j, phase = divmod(i*96, rate)
        if phase not in phases:
            coeff = []
            for k in range(-31,33):
                x = k-phase/rate
                window = .42+.5*cos(pi*x/32)+.08*cos(tau*x/32)
                coeff.append(window*(sin(pi*x*cutoff)/(pi*x) if x else cutoff))
            total = sum(coeff)
            phases[phase] = [x/total for x in coeff]
        result.append(sum(a*b for a,b in zip(padded[j+1:j+65],phases[phase])))
    return result


def lower_voice(signal, length):
    """Compress the slowed voice in time, aligning overlapping vowel cycles."""
    # The source now has 64 samples/refresh. At 56, a 1.7 kHz resonance
    # fits at 1.49 kHz. Rejoin similar cycles, never across a word boundary.
    hop = RATE
    output = signal[:2*hop]
    weights = [.5-.5*cos(pi*(i+.5)/hop) for i in range(hop)]
    while len(output)<length:
        target = (len(output)-hop)*len(signal)//length
        tail = output[-hop:]
        def mismatch(j):
            return sum((a-b)**2 for a,b in zip(tail,signal[j:j+hop]))
        if len(output)+hop==length:
            start = len(signal)-2*hop
        else:
            start = min(range(target-11,target+12), key=mismatch)
        output[-hop:] = [a+(b-a)*w for a,b,w in zip(tail,signal[start:],weights)]
        output.extend(signal[start+hop:start+2*hop])
    return output


def quantize(data, limit, feedback):
    # Gently compress peaks before rounding. First-order error feedback
    # puts less quantization error in the low mids. Stop on exact silence.
    rms = sqrt(sum(x*x for x in data)/len(data))
    knee = 3*rms
    shaped = [tanh(x/knee) for x in data]
    scale = limit/max(map(abs,shaped))
    error = 0.
    for i,x in enumerate(shaped):
        fade = min(1,(len(data)-1-i)/12)
        target = (scale*x+feedback*error)*fade
        sample = max(-limit,min(limit,round(target)))
        yield sample
        error = target-sample


def samples(name, source, rate, peak):
    frames = DURATION[name]
    if name in CALLS:
        source = source[192:]
        if rate==RATE:
            data = lower_voice(resample(source,64), frames*rate)
        else:
            data = resample(source,rate)
    else:
        data = resample(source[:frames*96],rate)
    if name in LEVEL and peak!=127:
        peak *= LEVEL[name]
    if name in ('boot','heel','rail','rim','echo'):
        peak = max(1,(peak+1)//2)
    assert len(data)==frames*rate and len(data)%4==0
    return list(quantize(data,peak,.28 if name in CALLS else .62))


def contact(name, data):
    # A short textured sole strike followed by the lighter toe contact.
    # Keep the existing heel and boot thumps as the low-frequency body.
    floor = Random(name+' floor')
    heel = name=='heel'
    output = []
    for i,x in enumerate(data):
        t = i/(96*FPS)
        age = t-(.019 if heel else .014)
        tap = exp(-125*age) if age>=0 else 0
        grit = floor.uniform(-1,1)*(exp(-150*t)+.55*tap)
        body = sin(tau*((540 if heel else 390)*t+.65*(1-exp(-230*t))))
        sole = (exp(-84*t)+.45*tap)*body
        output.append(.77*x+19*sole+34*grit)
    return output


def sources():
    # The original percussion generator has a single shared PRNG.
    rng.seed(415)
    instruments = {}
    for name,frames in HITS:
        if name=='both':
            data = [a+.5*b for a,b in zip(instruments['kick']+[0]*96,instruments['tom'])]
        elif name=='tom':
            data = [64*sin(.18*i+7*(1-2**(-i/48)))*(1-i/576)**3 for i in range(576)]
        elif name.startswith('air'):
            data = instruments[name[3:]]
        else:
            if name=='swell':
                frames=DURATION[name]
            data = list(spoken_effects(name,frames))
        if name in ('boot','heel'):
            data = contact(name,data)
        if name=='rim':
            data = [.18*x+21*sin(.23*i+6*(1-exp(-i/16)))*exp(-i/66)
                    for i,x in enumerate(data)]
        instruments[name]=data
    return instruments


def packed_words(data):
    # One signed coefficient per base-256 digit. Multiplication and addition
    # operate on the whole word, so a negative digit borrows from its neighbor.
    for i in range(0,len(data),4):
        group = data[i:i+4]
        yield hex(sum(x<<(8*k) for k,x in enumerate(group))&0xffffffff)


def build(folder):
    dictionary.clear()
    dictionary[0] = 0
    out = ['namespace bank {']
    def emit(typ,name,values):
        data = [str(v) for v in values]
        out.append(f'constexpr {typ} {name}[] = {{')
        out.extend(','.join(data[i:i+12])+',' for i in range(0,len(data),12))
        out.append('};')

    def words(data):
        assert len(data)%4==0
        return (hex(int.from_bytes(bytes(x&255 for x in data[i:i+4]),'little')) for i in range(0,len(data),4))

    for song in LENGTH:
        emit('uint16_t',song,compile_song(song))
        out.append(f'constexpr unsigned {song}Length={LENGTH[song]};')
    emit('uint32_t','commands',map(hex,dictionary))
    emit('uint32_t','waves',words(b''.join(bytes.fromhex(x) for x in waves)))
    pcm,offset,size=[],[0],[0]
    for name, source in sources().items():
        data = samples(name,source,RATE,7)
        assert len(data) % 28 == 0
        assert max(map(abs, data)) * (1 if name in LEVEL else 8) <= 56
        offset.append(len(pcm)//4)
        size.append(len(data)//4)
        pcm.extend(data)
    emit('uint16_t','offset',offset)
    emit('uint16_t','size',size)
    emit('uint32_t','pcm',packed_words(pcm))
    out.append('enum Hit { none, '+', '.join(KIT)+' };\n}')
    (folder/'bank.hpp').write_text('\n'.join(out)+'\n')
    print(len(pcm),'PCM bytes,',len(dictionary)*4,'dictionary bytes,',len(waves)*16,'wave bytes')


if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('folder',type=Path)
    build(parser.parse_args().folder)
