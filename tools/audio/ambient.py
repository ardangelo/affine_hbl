"""Undertint uses a two-bank wave, pulse beating and spare PCM time."""
import json
from math import sin, tau

from .effects import ASSETS

FPS = 16777216 / 280896
LENGTH = 13440


def load():
    library = json.loads((ASSETS/'undertint.json').read_text())
    samples, events = library['samples'], library['events']
    assert list(samples)==list(dict.fromkeys(name for _,name in events))
    return samples,events


SAMPLES,EVENTS = load()


def period(hz, wave=False):
    p = 2048-round((65536 if wave else 131072)/hz)
    assert 0<=p<2048
    return p<<16


def oscillators():
    from .score import waves, WAVE, BEND, BASS, RELEASE
    changes = {}

    def at(t, cmd):
        frame = round(t*FPS)
        assert 0 <= frame < LENGTH
        assert all(i not in changes for i in (frame-1,frame,frame+1))
        changes[frame] = [cmd]

    def patch(weights):
        cycle = [sum(a*sin((i+.5)*tau*k/64) for k,a in enumerate(weights,1))
                 for i in range(64)]
        scale = 7.49/max(map(abs,cycle))
        data = ''.join('%x' % round(7.5+x*scale) for x in cycle)
        # Recompiling in the same process must reuse both adjacent banks.
        pair = [data[:32], data[32:]]
        for index in range(len(waves)-1):
            if waves[index:index+2]==pair:
                return index
        index = len(waves)
        waves.extend(pair)
        return index

    # A very quiet 74.5 Hz oscillator beats against the third partial
    # at 72.5 Hz. The envelope forms without retriggering a drum.
    motor = patch((0, .87, 1, 0, 0, .28))
    still = patch((0, 1, .68, 0, -.12, .16))
    pipe = patch((0, .37, 1, .28, 0, -.21, 0, 0, .15))
    belt = patch((0, .76, .14, 1, 0, .19, 0, -.16))
    call = patch((0, .52, 1, .19, 0, .25, 0, 0, -.22))
    wash = patch((0, .72, .43, 1, .15, 0, 0, .18))
    tail = patch((0, 1, .09, .04))
    levels = (0,0x6000,0x4000,0x8000,0x2000)

    def sound(t, base, gain, start=None):
        cmd = BEND if start is None else WAVE | start
        at(t, cmd | period(2*base,True) | levels[gain])

    opening = [(0,74.5,motor),(11.4,89,None),(13.55,83.5,None),
                         (16.8,74.5,None),(29,74.5,still),(44,74.5,motor)]
    for i,(t,hz,start) in enumerate(opening):
        end = opening[i+1][0] if i+1<len(opening) else 53
        sound(t,(hz-2)/3,4,start)
        at(t+.1,BASS | period(hz) | 0x2080)
        # Small bends also let the room resume promptly as the radio fades.
        for j in range(1,round((end-t)*4)):
            sound(t+j/4,(hz-2)/3+.035*sin(.23*j),4)
    at(53.0,BASS)

    # Slower fluctuations in the machinery. The upper resonances sit
    # over the same floor, even during the exposed metal and calls.
    fields = (
        (53.1, still, 23.4, 3), (60, pipe, 31.4, 2), (75, pipe, 28.6, 2),
        (90, still, 23.35, 4), (97, belt, 23.6, 3), (107, still, 23.35, 4),
        (115, belt, 23.5, 3), (134, belt, 23.3, 3), (145, call, 29, 2),
        (151, call, 34.8, 2), (160, call, 32, 2), (169, call, 36, 2),
        (181, wash, 31, 3), (194, wash, 32, 3), (207, wash, 33.4, 3),
        (213, wash, 33, 2))
    last = motor
    for i,(t, wave, base, gain) in enumerate(fields):
        end = fields[i+1][0] if i+1 < len(fields) else 214.5
        # Let the secondary oscillator track one low resonance loosely.
        # A small separation produces a slower beat here. Keep the long
        # calls exposed and avoid adding any high square-wave accents.
        partial = 4 if wave in (belt, wash) else 3
        if t in (145,213):
            at(t+.1, BASS)
        elif wave != call:
            at(t+.1, BASS | period(base*partial+1.15) | 0x1080)
        for j in range(round((end-t)*4)):
            x = t+.25*j
            movement = .32*sin(.91*x) + .18*sin(1.51*x)
            if wave == call:
                movement *= 2
            swell = sin(1.14*x) + .45*sin(1.83*x)
            level = gain-1 if gain>2 and swell<-.65 else gain
            sound(x, base+movement, level, wave if last != wave else None)
            last = wave
    at(214.5, RELEASE)
    for j in range(5):
        t = 214.85+2*j
        gain = 2 if j<4 else 1
        sound(t,37,1,tail)
        for age,hz,level in ((4,74,4),(11,71,3),(23,69,2),(37,67,2),(56,66,1)):
            sound(t+age/FPS,hz/2,min(gain,level))
        at(t+(60 if j==4 else 75)/FPS,RELEASE)
    return changes


def arrange():
    from .score import DRUM, KIT
    changes = oscillators()
    for frame,name in EVENTS:
        assert 0 <= frame < LENGTH
        assert all(i not in changes for i in (frame-1,frame,frame+1))
        changes[frame] = [DRUM | (KIT.index(name)+1)]
    return changes
