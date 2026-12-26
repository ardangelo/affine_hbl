"""Offline percussion, mechanical effects, weapons and guard recordings."""
from math import exp, pi, sin, tau, tanh
from pathlib import Path
from random import Random

ASSETS = Path(__file__).resolve().parents[2]/"audio"
rate = 16777216 / 2926  # exactly 96 samples per display refresh
rng = Random(415)


def sample(kind, frames):
    length = 96 * frames
    y = lp = prev = 0.
    for i in range(length):
        t, x = i/rate, i/length
        r = rng.uniform(-1, 1)
        lp += .31*(r-lp)
        hi = r-lp
        if kind == "kick":
            p = tau*(53*t+4.2*(1-exp(-39*t)))
            y = 1.3*exp(-19*t)*(sin(p)+.25*sin(2*p)) + .6*hi*exp(-400*t)
        elif kind == "clap":
            bursts = sum(exp(-145*(t-s)) for s in (0,.011,.021,.033) if t>=s)
            y = .95*hi*(bursts+.55*exp(-15*t)) + .36*sin(tau*187*t)*exp(-29*t)
        elif kind == "rim":
            y = (.65*sin(1010*tau*t)+.4*sin(1660*tau*t)+.45*hi)*exp(-46*t)
        elif kind == "shot":
            y = (2.3*lp+1.1*hi*exp(-28*t)+sin(tau*(84*t+1.8*(1-exp(-85*t)))))*exp(-16*t)
            if t > .078:
                y += .72*r*exp(-32*(t-.078))
        elif kind == "boot":
            y = (lp+sin(tau*(93*t+.92*(1-exp(-80*t)))))*exp(-36*t)*.43
        elif kind == "rail":
            y = (.9*lp+.3*hi)*exp(-22*t)
            for f in [144, 313, 657, 702, 1047]:
                y += .19*sin(tau*f*t)*exp(-13*t)
        elif kind == "swell":
            # A bowed sheet of metal with a detuned low motor underneath.
            y = 0
            for j, f in enumerate((73.4, 74.7, 109.7, 146.9, 156.3, 308.2, 617, 935.1)):
                phase = tau*(f*t+(j*.41-1.8)*t*t)+.36*sin(16*t+j)
                y += .55*sin(phase)/(1+j*.34)
            y = (y+.16*lp)*sin(pi*x)**1.3
        elif kind == "chime":
            y = sum(sin(tau*f*t)*exp(-t*(4+j))*.21 for j,f in
                    enumerate((311, 315, 629, 852, 1323, 1750)))
        else:
            raise ValueError(kind)
        # Always land at zero before relinquishing the FIFO.
        v = tanh(y)*min(1, (length-i-1)/64)
        yield round(v*(99 if kind=="shot" else 68 if kind in ("clap","rail") else 78))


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
        data=(ASSETS/"guards.pcm").read_bytes()
        assert len(data)==42*96
        clip=data[:22*96] if kind=="halt" else data[22*96:]
        return (x if x<128 else x-256 for x in clip)
    return effects(kind,frames)
