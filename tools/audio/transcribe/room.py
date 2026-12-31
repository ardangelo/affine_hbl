"""Diffuse L01's recorded effects into a shared room before mixer quantization."""
import subprocess
import numpy as np
from scipy.signal import butter, fftconvolve, sosfiltfilt
from scipy.ndimage import gaussian_filter1d

from .gestures import SOUNDS
from ..ambient import FPS, LENGTH

BLOCK = 56
RATE = BLOCK*FPS


def fade(t):
    return np.sin(np.clip(t,0,1)*np.pi/2)**2


def band(x, lo, hi, rate=RATE):
    return sosfiltfilt(butter(4,(lo,hi),btype='bandpass',fs=rate,output='sos'),x)


def unit(x):
    return x/np.sqrt(np.mean(x*x))


def impulse(seed, decay, limit):
    """Scattered early reflections and a progressively darker diffuse tail."""
    rng = np.random.default_rng(seed)
    t = np.arange(round(decay*RATE))/RATE
    early = np.zeros_like(t)
    for delay,level in ((.038,.8),(.063,-.55),(.093,.46),(.127,.41),
                        (.169,-.29),(.212,.24),(.274,-.18)):
        early[round(delay*RATE)] = level
    late = np.zeros_like(t)
    for a,b,rt,weight in ((49,245,decay,1.),(245,limit,.52*decay,.64)):
        noise = band(rng.normal(size=len(t)),a,b)
        late += unit(noise)*weight*fade((t-.048)/.18)*10**(-3*t/rt)
    h = .35*early + late/np.linalg.norm(late)
    return band(h,44,limit)


def extract(src,name):
    start,frames,lo,hi,rms = SOUNDS[name]
    t = np.arange(frames*BLOCK)/RATE
    pos = round(start*8000)
    window = src[pos-800:pos+round(8000*len(t)/RATE)+800]
    def filtered(a,b):
        return np.interp(800+t*8000,np.arange(len(window)),band(window,a,b,8000))
    x = filtered(lo,min(hi,770))
    if start<33:
        x += .28*filtered(115,181)
    elif start>53:
        x += .65*filtered(lo,365)
    return unit(np.tanh(unit(x)/3.4))*rms


def pack(x):
    # Preserve low-level tails until the last conversion. Compensate
    # for borrows in the mixer's signed base-256 packing at unity gain.
    y = np.clip(np.rint(x),-6,6).astype('i1')
    # Suppress one-sample chatter as echoes cross a quantization step.
    # Keep low-frequency crests but penalize sharp jumps on either side.
    for phase in (1,2,1,2):
        i = slice(phase,-1,2)
        near = y[phase-1:-2:2]+y[phase+1::2]
        y[i] = np.rint((x[i]+.20*near)/1.40).clip(-6,6)
    group = y.reshape(-1,4)
    group[:,1:] += group[:,:-1]<0
    assert y[-1]==0 and len(y)%BLOCK==0
    return y.tolist()


def pulse(x):
    # A short return wraps around the repeating motor without obscuring
    # the second, lower crest. Keep the low-frequency attack timing.
    t = np.arange(len(x))/RATE
    wet = band(.54*np.roll(x,round(.042*RATE))-.33*np.roll(x,round(.097*RATE))
               +.27*np.roll(x,round(.163*RATE)),55,415)
    return (1.04*x+.36*wet)*fade(t/.072)*fade((t[-1]-t)/.092)


def room(signal):
    # The reflections of one sound continue through the following cue.
    # Equalize the long decay gently to retain quiet details at four bits.
    wet = fftconvolve(signal,impulse(381,7.8,650))[:len(signal)]
    # A quieter, deeper return carries the room through longer gaps.
    far = fftconvolve(signal,impulse(1061,11.5,420))[:len(signal)]
    wet = unit(wet) + .46*unit(far)
    level = np.sqrt(gaussian_filter1d(np.mean(wet.reshape(-1,BLOCK)**2,axis=1),21))
    wet *= np.repeat(np.maximum(level,.065)**(-.68),BLOCK)
    return .71*wet + .32*band(signal,49,635)


def render(plan,source):
    raw = subprocess.check_output(['ffmpeg','-v','error','-ss','60','-i',str(source),
                                   '-ar','8000','-ac','1','-f','f32le','-'])
    src = np.frombuffer(raw,'<f4')
    sounds = {name:extract(src,name) for name in SOUNDS}
    samples, events, late = {}, [], []
    dry = np.zeros(LENGTH*BLOCK)
    for frame,name in plan:
        key = 'amb_'+name
        x = sounds[name]
        if frame<3000:
            if key not in samples:
                samples[key] = pack(pulse(x))
        else:
            key += '_'+str(frame)
            late.append((frame,key))
            t = np.arange(len(x))/RATE
            if name.startswith('knock'):
                # The impact is 0.23 s into each source sound. The room
                # supports overlap, so align it with the falling bass note
                # even if its first reflections precede the sample boundary.
                position = round((214.67+2*round((frame*BLOCK/RATE-215)/2))*RATE)
                attack, release = .17,.67
            else:
                position = frame*BLOCK
                attack, release = .82,.91
            dry[position:position+len(x)] += x*fade(t/attack)*fade((t[-1]-t)/release)
        events.append((frame,key))
    field = room(dry)
    # Ease into the final silence before the loop returns.
    field *= fade((len(field)-1-np.arange(len(field)))/(RATE*2.6))
    for (frame,key), (end,_) in zip(late,late[1:]+[(LENGTH,None)]):
        # Nine refreshes of safety decay if the next cue is masked by
        # gameplay. An uninterrupted cue replaces it at the original seam.
        pad = min(9,LENGTH-end)
        clip = field[frame*BLOCK:(end+pad)*BLOCK].copy()
        if pad:
            clip[-pad*BLOCK:] *= fade(np.linspace(1,0,pad*BLOCK))
        samples[key] = pack(clip)
    return samples,events
