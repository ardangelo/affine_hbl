"""Prepare the flute and vocal cycles from the supplied recording. Never needed at game build time."""
import json
from pathlib import Path

import numpy as np
from scipy.cluster.vq import kmeans2
from scipy.ndimage import gaussian_filter1d, median_filter
import soundfile as sf

ROOT = Path(__file__).resolve().parents[3]
FPS = 16777216 / 280896
H = np.arange(1, 13)
PHASE = (np.arange(32) + .5) * np.pi / 16


def read(name):
    return json.loads((ROOT / 'audio' / ('caught-' + name + '.json')).read_text())


def write(name, data):
    (ROOT / 'audio' / ('caught-' + name + '.json')).write_text(json.dumps(data, separators=(',', ':')) + '\n')


def cycle(weights, rms, singer=False):
    # Spread the singer's upper partials across the cycle to reduce crest
    # factor and retain detail after 4-bit rounding.
    hs = H[:len(weights)]
    shift = .64 * np.sin((hs-1)*1.65) if singer else np.zeros(len(hs))
    wave = np.asarray(weights) @ np.sin(hs[:, None]*PHASE + shift[:, None])
    wave *= min(7.45/np.max(abs(wave)), rms/wave.std())
    return ''.join('%x'%v for v in np.rint(7.5+wave).astype(int))


def period(midi):
    return round(2048 - 65536 / (440*2**((midi-69)/12)))


def instrument():
    # A broad flute cycle and a slightly woodier second statement.
    waves = [cycle([1,.09,.027], 3.9), cycle([1,.22,.115,.04], 3.9)]
    lines = read('lead')
    # The two stems disagree here. Carry the lower line through the
    # upper grace instead of switching voices to the high G.
    score = []
    for i,(start,dur,m,_) in enumerate(lines):
        first = round(start*FPS)
        stop = round((start+dur)*FPS)
        tail = i+1==len(lines) or lines[i+1][0]>start+dur+.035
        steps = []
        for frame in range(first,stop,2 if 23<=i<=25 else 3):
            age = (frame-first)/FPS
            # Small approach into the tone, vibrato blooming late.
            delay = max(0,age-.22)
            pitch = m-.19*np.exp(-age/.04)
            pitch += min(.23,delay*.5)*np.sin(2*np.pi*(5.15*delay+.045*delay**2))
            if 23<=i<=26 and frame/FPS < 22.49:
                # Grace traced as a continuous turn, with the upper voice
                # implied at the crest. Land on the recorded Eb5.
                pitch = np.interp(frame/FPS,
                    [21.59,21.77,21.88,22,22.10,22.17,22.26,22.34,22.45],
                    [73,73,74.7,76.1,77.5,77.1,76.4,75,75])
            level = 4
            if frame==first and (i==0 or start-lines[i-1][0]-lines[i-1][1]>.05):
                level = 2
            if tail and stop-frame<=9:
                level = 3 if stop-frame<=4 else 2
            steps.append([frame, int(i>=12), period(pitch), level])
        if 24<=i<=26:
            # One oscillator throughout the turn. Only update its period.
            score[-1][0] = stop
            score[-1][2].extend(steps)
        else:
            score.append([stop,0,steps])
    return waves,score


def vowels():
    # Consonants confirmed by high-frequency energy before the voiced
    # nucleus, excluding breaths and continuous melismas.
    consonants = {1,2,3,5,8,11,12,16,22,25,27,28,30,35,41,42,46,50}
    fricatives = {1,2,3,5,11,12,16,27,28,30,35,42,46}
    source, sr = sf.read(ROOT/'build/audio/caught/stems/vocals.wav')
    x = source.mean(axis=1)
    scores, spectra = [], []
    for i,(start,dur,m,_) in enumerate(read('vocals')):
        first,stop = round(start*FPS),round((start+dur)*FPS)
        n = stop-first
        edges = np.rint(np.linspace(first,stop,max(2,round(n/3))+1)).astype(int)
        # Use the lead sheet as a pitch prior, carrying actual attacks
        # and modulation while rejecting stray harmonic locks.
        offsets = np.arange(-24,25)/16
        candidates = 440*2**((m-69+offsets)/12)
        bins = np.rint(candidates[:, None]*H*16384/sr).astype(int)
        parts, midi = [], []
        for a,b in zip(edges,edges[1:]):
            center = round((a+b)*sr/(2*FPS))
            window = x[center-1323:center+1323]
            bands = abs(np.fft.rfft(window*np.hanning(len(window)),16384))[bins]
            good = (bands[:,:6]**2).sum(axis=1)*np.exp(-.5*(offsets/1.1)**2)
            best = np.argmax(good)
            parts.append(bands[best])
            midi.append(m+offsets[best]*.8)
        midi = gaussian_filter1d(midi,.55,mode='nearest')
        # Smooth the spectral envelope through each syllable. Retain
        # upper vowel resonances even where the fundamental dominates.
        parts = gaussian_filter1d(parts,1,axis=0,mode='nearest')
        energy = np.linalg.norm(parts,axis=1)
        ratio = median_filter(energy/max(1,energy.max()),3,mode='nearest')
        f0 = 440*2**((m-69)/12)
        steps = []
        for j,frame in enumerate(edges[:-1]):
            color = parts[j]/max(energy[j],.08*energy.max(),1e-5)
            color = np.maximum(color-.012,0)**.68
            color[0] += .17
            color[1:] *= 1.35
            color /= np.sqrt(1+(H*f0/2360)**6)
            # Pull back the brassy vowels whose upper partials dominate.
            # Preserve the shape of each formant as a group.
            upper = np.linalg.norm(color[1:])
            color[1:] *= min(1, 1.14*color[0]/max(upper,1e-6))
            color /= np.linalg.norm(color)
            # Voice is softer at onset and tails, with a connected
            # nucleus through the common slow periodic vibrato.
            level = 4 if ratio[j]>.39 else 2 if ratio[j]>.15 else 3
            if j==0 and len(midi)>=4:
                level = 2
            if j==len(midi)-1 and len(midi)>=5:
                level = 2 if ratio[j]>.36 else 3
            if i==52 and stop-frame<=13:
                level = 3 if stop-frame<7 else 2
            steps.append([int(frame),len(spectra),period(midi[j]),level])
            spectra.append(color)
        scores.append([stop,2 if i in fricatives else int(i in consonants),steps])
    means,idx = kmeans2(np.array(spectra), 54, minit='++', seed=65, iter=40)
    for _,_,steps in scores:
        for s in steps:
            s[1] = int(idx[s[1]])+2
    return [cycle(a,4.3,True) for a in means], scores


def main():
    a,lead = instrument()
    b,voice = vowels()
    write('voice',dict(waves=a+b,caught=lead+voice))


if __name__=='__main__':
    main()
