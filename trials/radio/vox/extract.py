"""Extract phase-aligned 32-point loops from the isolated Sunny Mandarin take."""
from pathlib import Path
import hashlib
import json
import subprocess
import sys

import numpy as np

# Voiced landmarks in milliseconds, from approach through vowel to release.
# Avoid the sibilant/aspirated consonants, which use the noise voice.
marks = {
    "ni": [192,211,238,280,345,429,485],
    "he": [1612,1640,1690,1740,1820,1910,1960],
    "wo": [2612,2640,2670,2700,2740,2780],
    "tiao": [3770,3784,3797,3815,3831,3854,3940],
    "ya": [4720,4752,4776,4793,4812,4834,4853],
    "hong": [5810,5845,5900,5950,6000,6050,6100,6150],
    "shan": [6812,6827,6840,6860,6880,7050,7080],
    "yao": [7690,7725,7760,7800,7900,7950,8000,8050,8100],
    "yi": [8690,8720,8770,8840,8900,8960],
    "qi": [9660,9680,9700,9720,9750,9790],
    "dao": [10415,10436,10456,10490,10510,10534,10580,10620],
    "tian": [11375,11395,11430,11490,11540,11600,11660],
    "liang": [12135,12166,12195,12216,12243,12275,12305,12370,12535],
}

def loop(samples, ms, pitch):
    center = 16*ms
    span = np.arange(-220,220)
    x = samples[center+span]
    x -= x.mean()
    # Estimate periodicity locally, then average matching phases over
    # adjacent periods. A short window follows fast diphthong transitions.
    window=np.hanning(len(x))
    corr=np.correlate(x*window,x*window,mode="full")[len(x)-1:]
    p=40+np.argmax(corr[40:105])
    peak=corr[p-1:p+2]
    period=p+.5*(peak[0]-peak[2])/(peak[0]-2*peak[1]+peak[2])
    harmonics=np.arange(1,25)
    spectrum=np.exp((-2j*np.pi/period)*np.outer(harmonics,span))@(window*x)
    # Retune one period without moving all the formants up with the note.
    # Preserve the source's relative phases, with magnitude from the speech
    # envelope sampled at each harmonic of the target pitch.
    spectrum *= np.exp(-1j*harmonics*(np.angle(spectrum[0])+np.pi/2))
    target=np.arange(1,16)
    ratio=pitch*period/16000
    bins=target*(.12+.88*ratio)
    amp=np.interp(bins,harmonics,np.abs(spectrum),right=0)
    amp *= np.minimum(1,(16-target)/4)
    # Articulation boost for the quiet second and third formants.
    amp *= target**.59
    amp *= 1 + .5*np.exp(-((target*pitch-2450)/780)**2)
    amp = amp**.87
    phase=np.exp(1j*np.angle(spectrum[:15]))
    cycle=(np.exp((2j*np.pi/32)*np.outer(np.arange(32),target))@(amp*phase)).real
    assert np.all(np.isfinite(cycle)) and np.ptp(cycle)>0
    cycle=np.tanh(.67*cycle/np.std(cycle))
    cycle-=cycle.mean()
    cycle/=np.max(np.abs(cycle))
    points=np.rint(7.5+7.49*cycle).astype(int)
    return ''.join(format(int(i),'x') for i in points)

def extract(take):
    data=subprocess.check_output(['ffmpeg','-v','error','-i',str(take),'-ar','16000','-ac','1','-f','s16le','-'])
    x=np.frombuffer(data,'<i2').astype(float)
    assert len(x)==204800, "landmarks are specific to the 12.8 s take"
    # Two registers for syllables that span a wide interval.
    bank={}
    for key,times in marks.items():
        pitches={"ni":[287],"he":[330],"wo":[370],"tiao":[220,330],"ya":[300,370],
                 "hong":[370],"shan":[294,370],"yao":[277,440],"yi":[247],
                 "qi":[294],"dao":[330],"tian":[277],"liang":[220]}[key]
        steps=5 if key in ("ni","he","ya","yi","qi") else 6
        bank[key]={str(f):[loop(x,times[round(i*(len(times)-1)/(steps-1))],f)
                           for i in range(steps)] for f in pitches}
    return dict(source=hashlib.sha256(take.read_bytes()).hexdigest(),cycles=bank)

if __name__=='__main__':
    Path(__file__).with_name('sunny.json').write_text(json.dumps(extract(Path(sys.argv[1])),indent=2)+'\n')
