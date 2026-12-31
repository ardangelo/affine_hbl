"""Build private, low-level room percussion from the separated Caught Brady stem."""
from pathlib import Path
import json

import numpy as np
from scipy.signal import butter, sosfiltfilt
import soundfile as sf

ROOT = Path(__file__).resolve().parents[3]
FPS = 16777216/280896
# Seconds within the original recording, target peak in the signed GBA mix.
# The same drum is struck in different places. Keep four natural colours.
TAKES = {'head':(40.868,6), 'edge':(41.389,4.4), 'skin':(42.435,5), 'tap':(49.759,3.7)}


def main():
    x,rate = sf.read(ROOT/'build/audio/caught/stems/drums.wav')
    # Remove the bleed of the soprano and the contact click. Preserve the
    # 59, 89 and 170 Hz modes that give the drums their body.
    x = sosfiltfilt(butter(4,(44,330),fs=rate,btype='bandpass',output='sos'), x.mean(axis=1))
    result = {}
    for name,(at,peak) in TAKES.items():
        t = np.arange(27*56)/(56*FPS)
        direct = np.interp((t+at)*rate,np.arange(len(x)),x)
        direct *= np.sin(np.minimum(1,t/.022)*np.pi/2)**2
        direct *= np.exp(-6.2*t)*np.clip((.235-t)/.048,0,1)
        # Print the reflections into the quiet sample. The live effects
        # mixer never needs to reserve a second voice for the drum tail.
        y = direct.copy()
        for delay,gain in ((.064,.28),(.119,-.22),(.171,.48),(.205,.19),(.286,.25),(.322,-.18)):
            y += gain*np.interp(t-delay,t,direct,left=0.)
        for key,length in [(name,27),('roll'+name,12)]:
            data = y[:length*56].copy()*(peak/max(abs(y)))
            data *= np.minimum(1,np.arange(len(data))[::-1]/(115 if length==12 else 215))
            if length==12:
                data *= .85
            result[key] = np.rint(data).astype(int).tolist()
    (ROOT/'audio/caught-kit.json').write_text(json.dumps(result,separators=(',',':'))+'\n')


if __name__=='__main__':
    main()
