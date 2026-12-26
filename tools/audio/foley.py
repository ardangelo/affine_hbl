"""Render the hybrid trial offline from the selected mono takes."""
from fractions import Fraction
import json
import argparse

import numpy as np
from scipy import signal
import soundfile as sf

from . import bank
from .effects import ASSETS

FS = 96 * bank.FPS
RATE = bank.RATE * bank.FPS


def rms(x):
    return np.sqrt(np.mean(x*x))


def band(x, lo, hi):
    sos = signal.butter(2, (lo, hi), fs=FS, btype='bandpass', output='sos')
    return signal.sosfilt(sos, x)


def noise(rng, t, lo, hi):
    x = band(rng.standard_normal(len(t)), lo, hi)
    return x / rms(x)


def texture(name, start, t, lo):
    """Extract one transient at a hand-selected offset (ms), retaining its envelope."""
    x, sr = sf.read(ASSETS / 'foley' / f'{name}.wav')
    assert sr == 44100 and x.ndim == 1
    ratio = Fraction(FS / sr).limit_denominator(2000)
    x = signal.resample_poly(x, ratio.numerator, ratio.denominator)
    i = round(start * FS / 1000)
    x = band(x, lo, 1450)[i:i+len(t)]
    # Reference the loudest 7 ms of the onset so a quiet lead-in doesn't
    # make the later texture overwhelm the principal impact.
    power = np.convolve(x[:len(t)//2]**2, np.ones(40)/40, mode='valid')
    return x / np.sqrt(power.max())


def pulse(t, delay, attack, decay):
    age = np.maximum(0, t - delay)
    return (1 - np.exp(-age/attack))*np.exp(-age/decay)


def room(x, amount):
    """Darken the early returns from the same four surfaces for all impacts."""
    wall = band(x, 100, 735)
    y = x.copy()
    for delay, gain in [(11.5, .92), (22.8, -.65), (36.4, .47), (54.8, -.31)]:
        n = round(FS * delay / 1000)
        y[n:] += amount * gain * wall[:-n]
    return y


# Seed, source, offset (ms), shoe pitch, contact pitch, sole delay (ms), slap, drag
STEPS = {
    'walk1': (130, 'walk-1', 94, 147, 488, 24, .54, .11),
    'walk2': (118, 'walk-2', 224, 165, 538, 19, .61, .22),
    'walk3': (119, 'walk-3', 63, 181, 566, 21, .69, .17),
    'run1': (120, 'run-1', 0, 157, 644, 10, .79, .25),
    'run2': (121, 'run-2', 0, 173, 593, 13, .86, .18),
    'guard1': (123, 'guard-1', 62, 108, 745, 16, .43, .04),
    'guard2': (129, 'guard-2', 9, 123, 848, 20, .50, .06),
    'guard3': (117, 'guard-3', 81, 116, 795, 14, .49, .03),
}


def contact(name):
    seed, source, start, shoe, tap, delay, slap, drag = STEPS[name]
    rng = np.random.default_rng(seed)
    t = np.arange(3*96) / FS
    hard = name.startswith('guard')
    toe = delay / 1000
    grain = texture(source, start, t, 195)
    tile = noise(rng, t, 270, 475)
    grit = noise(rng, t, 510, 1310)
    body = np.sin(2*np.pi*(shoe*t + .46*(1-np.exp(-180*t))))
    heel = ((1.04 if hard else 1.42)*body + .30*tile)*pulse(t, 0, .00045, .013)
    knock = np.sin(2*np.pi*tap*t) + .36*grit
    heel += (1.95 if hard else .40)*knock*pulse(t, 0, .0002, .0065 if hard else .005)
    heel += (.89 if hard else 1.04)*grain*pulse(t, 0, .00018, .017)
    if name.startswith('walk'):
        # Re-time the sole separately from the heel.
        j = round(toe*FS)
        forefoot = texture(source, {'walk1': 148, 'walk2': 267, 'walk3': 126}[name], t, 230)
        grain = np.pad(forefoot[:-j], (j, 0))
    sole = slap*(.66*tile + .52*grit + .70*grain)*pulse(t, toe, .0005, .007)
    if hard:
        sole += (.58*tile + .33*grit)*pulse(t, toe+.004, .004, .018)
    sole += drag*grit*pulse(t, toe+.001, .0025, .010)
    impact = room(heel+sole, .14)
    if name.startswith('walk'):
        # Soften the recorded slap for the rubber soles.
        impact = signal.sosfilt(signal.butter(2, 760, fs=FS, output='sos'), impact)
    return impact


# Seed, source, offset (ms), low mode, pitch fall (cycles), decay, crack, bolt time, room
GUNS = {
    'shot': (647, 'shot-1', 0, 143, 1.25, .018, .86, .041, .23),
    'rifle': (646, 'rifle-3', 31, 209, 1.12, .015, 1.52, .029, .19),
    'scatter': (651, 'scatter-2', 0, 105, 1.09, .037, .80, .061, .32),
}


def report(name):
    seed, source, start, hz, sweep, decay, crack, bolt, wet = GUNS[name]
    rng = np.random.default_rng(seed)
    t = np.arange(bank.DURATION[name]*96) / FS
    grain = texture(source, start, t, 160)
    edge = noise(rng, t, 570, 1410)
    bark = noise(rng, t, 320, 850)
    thump = noise(rng, t, 95, 310)
    phase = 2*np.pi*(hz*t + sweep*(1-np.exp(-125*t)))
    mode = np.sin(phase) + .43*np.sin(2*phase + .22)
    blast = (1.36*mode + .75*thump)*pulse(t, 0, .0003, decay)
    blast += 1.23*grain*pulse(t, 0, .00016, decay*1.65)
    blast += crack*edge*pulse(t, 0, .00014, .0045)
    blast += .58*crack*bark*pulse(t, .001, .00032, .011)
    if name == 'scatter':
        blast += (.74*mode + .68*thump)*pulse(t, 0, .0005, .031)
        blast += (.62*bark + .22*edge)*pulse(t, .012, .0011, .028)
    if name == 'rifle':
        blast += (.82*edge + .47*bark)*pulse(t, .005, .0007, .016)
    # Two short, closely spaced contacts of a sprung action.
    action = (.53*edge + .56*np.sin(2*np.pi*674*t))*pulse(t, bolt, .0003, .004)
    action += .30*bark*pulse(t, bolt+.005, .0002, .003)
    diffuse = wet*(thump+.56*bark)*pulse(t, .006, .003, 1.8*decay)
    return room(blast, wet) + action + diffuse


def finish(x, limit, drive):
    x = np.array(bank.resample(x.tolist(), bank.RATE))
    x = np.tanh(drive*x/rms(x))
    x -= x.mean()
    x *= limit/abs(x).max()
    # Modest feedback retains the low end without a noisy release.
    out = []
    err = 0.
    for i, v in enumerate(x):
        target = (v + .42*err)*min(1, (len(x)-1-i)/14)
        sample = max(-limit, min(limit, round(target)))
        err = target - sample
        out.append(sample)
    return out


def check(name, samples):
    shot = name in GUNS
    x = np.array(samples)
    assert len(x) == bank.DURATION.get(name, 3)*56
    assert np.max(abs(x)) == (7 if shot else 4) and x[-1] == 0
    assert all(type(v) is int for v in samples)
    assert len(list(bank.packed_words(samples))) * 4 == len(x)
    hz = np.fft.rfftfreq(4096, 1/RATE)
    p = abs(np.fft.rfft(x, 4096))**2
    bass = 100*p[hz < 420].sum()/p.sum()
    high = 100*p[hz > 850].sum()/p.sum()
    print(f'{name:8} {len(x):3}  RMS {rms(x):.2f}  <420 {bass:4.1f}%  >850 {high:4.1f}%', end='')
    if shot:
        print(f'  attack {20*np.log10(rms(x[:33])/rms(x[100:201])):.1f} dB')
    else:
        print(f'  final 1/3 RMS {rms(x[112:]):.2f}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='Verify the checked-in coefficients without writing')
    args = parser.parse_args()
    assets = {}
    for name in STEPS:
        drive = {'walk': .39, 'run': .49, 'guard': .45}[name[:-1]]
        assets[name] = finish(contact(name), 4, drive)
    for name in GUNS:
        assets[name] = finish(report(name), 7, .49 if name == 'scatter' else .44)
    for name, samples in assets.items():
        check(name, samples)
    target = ASSETS / 'foley.json'
    if args.check:
        if json.loads(target.read_text()) != assets:
            raise SystemExit('Hybrid Foley differs from audio/foley.json')
        return
    data = [f'  "{key}": {samples}' for key, samples in assets.items()]
    target.write_text('{\n' + ',\n'.join(data) + '\n}\n')


if __name__ == '__main__':
    main()
