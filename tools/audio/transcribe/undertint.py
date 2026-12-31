"""Synthesize a small, reusable wavetable library fitted to the Haze reflections."""
import json
from pathlib import Path

import numpy as np
from scipy.spatial.distance import cdist
from scipy.ndimage import gaussian_filter1d
from .room import BLOCK, RATE, LENGTH, pack, render
from .gestures import gestures
from ..ambient import oscillators

WIDTH = 8
N = BLOCK*WIDTH
COUNT = 64
# Sparse low frequencies carry the machinery, closely spaced mid bands the calls.
BANDS = [38,61,85,106,133,161,190,217,249,272,295,317,339,367,397,432,480,550,675,820]


def unpack(sample):
    wave = np.array(sample).reshape(-1,4)
    for j in range(1,4):
        wave[:,j] -= wave[:,j-1]<0
    return wave.ravel()


def cluster(features,rng):
    """Group similar spectra and levels using seeded k-means++ initialization."""
    centers = [features.mean(axis=0)]
    distance = np.full(len(features),np.inf)
    for _ in range(COUNT-1):
        distance = np.minimum(distance,((features-centers[-1])**2).sum(axis=1))
        centers.append(features[rng.choice(len(distance),p=distance/distance.sum())])
    centers=np.array(centers)
    for _ in range(20):
        label = cdist(features,centers).argmin(axis=1)
        next_centers = np.array([features[label==k].mean(axis=0) for k in range(COUNT)])
        if np.array_equal(centers,next_centers):
            break
        centers = next_centers
    return centers,label


def generate(x,starts):
    """Resynthesize the local spectral envelopes with new phases and a soft ceiling."""
    rng = np.random.default_rng(7881)
    frequency = np.fft.rfftfreq(N,1/RATE)
    analysis = x[np.array(starts)[:,None]*BLOCK+np.arange(N)]
    power = np.abs(np.fft.rfft(analysis*np.hanning(N)))**2
    energy = np.column_stack([power[:,(a<=frequency)&(frequency<b)].sum(axis=1)
                             for a,b in zip(BANDS,BANDS[1:])])
    rms = analysis.std(axis=1)
    # Power compression includes weaker reflections. Weight the overall
    # level separately to avoid flattening fades into brighter grains.
    features = np.column_stack([energy**.35/33,rms*1.45])
    centers,label = cluster(features,rng)
    samples = {}
    for k in range(COUNT):
        spectrum = power[label==k].mean(axis=0)
        if not spectrum.any():
            continue
        amplitude = np.sqrt(gaussian_filter1d(spectrum,.58))
        amplitude *= (frequency>30)/(1+(frequency/680)**6)
        # Avoid conspicuously accented attacks at the joins by minimizing
        # level variation and preferring zero crossings at common boundaries.
        values = np.fft.irfft(amplitude*np.exp(2j*np.pi*rng.random((32,len(amplitude)))))
        values /= values.std(axis=1)[:,None]
        jumps = (values[:,::BLOCK]**2).mean(axis=1)
        flutter = values.reshape(32,4,-1).std(axis=2).std(axis=1)
        wave = values[(jumps*.12+flutter).argmin()]
        grain = wave*rms[label==k].mean()
        grain[-6:] *= np.linspace(1,0,6)
        grain[:4] *= np.linspace(0,1,4)
        grain[-4:] = 0
        packed = pack(grain)
        if any(packed):
            samples[k]=packed
    # Deter short audible loops. Tonal gestures can recur more closely.
    d = cdist(features,centers)
    choices = []
    for row in d:
        for k in choices[-4:]:
            row[k] += .20
        choices.append(row.argmin())
    return samples,choices


def build(bank,plan,occupied):
    # Keep the phase relationship of the answering beat. Reuse similar
    # motor takes and the dark versions of the 1-second pit/belt swells.
    aliases = dict(drift='returnA', push='returnB', pull='returnC',
                   dustA='turn',dustB='returnA',pitB='pitA',beltB='beltA')
    tables = {}
    events = []
    x = np.zeros(LENGTH*BLOCK)
    first = None
    for frame,name in plan:
        if frame<3000:
            key = 'amb_'+aliases.get(name[4:],name[4:])
            tables[key]=bank[key]
            events.append((frame,key))
        else:
            if first is None:
                first=frame
            wave = unpack(bank[name])
            x[frame*BLOCK:frame*BLOCK+len(wave)] = wave
    # Work backwards from the longest table length; shorter steps take
    # the bend schedule into account without silencing the previous grain.
    starts = [first]
    while starts[-1]+2*WIDTH<LENGTH:
        f = starts[-1]+WIDTH
        while any(i in occupied for i in (f-1,f,f+1)):
            f -= 1
        assert f-starts[-1] >= 2
        starts.append(f)
    grains,choices = generate(x,starts)
    for f,i in zip(starts,choices):
        if i in grains:
            key = 'grain_'+str(i)
            tables[key] = grains[i]
            events.append((f,key))
    return tables,events


def main():
    occupied = set(oscillators())
    room = render(gestures(occupied),Path('music/L01.mp3'))
    samples,events = build(*room,occupied)
    assert len(samples)<=72 and sum(map(len,samples.values()))<=48*1024
    pcm = ',\n'.join(json.dumps(k)+':'+json.dumps(v,separators=(',',':'))
                       for k,v in samples.items())
    cues = ',\n'.join(json.dumps(row) for row in events)
    Path('audio/undertint.json').write_text(
        '{"samples":{\n'+pcm+'\n},"events":[\n'+cues+'\n]}\n')


if __name__=='__main__':
    main()
