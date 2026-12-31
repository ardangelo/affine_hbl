"""Compile the cartridge charts to shared PSG register writes."""
from collections import defaultdict
import json
from math import pi, sin

from .effects import ASSETS
from . import ambient

SUNNY = json.loads((ASSETS/'singer.json').read_text())
FPS = 16777216/280896
LENGTH = {'menu': 4025, 'radio': 3762, 'caught': 3870, 'l01': ambient.LENGTH}
# Top five bits select a channel. Bits 16..26 are a hardware period.
BASS, PICK, NOISE, DRUM, WAVE, RELEASE, BEND = (i << 27 for i in range(1,8))
# Step order is shared with the take selector in game/audio/Listener.cpp.
STEPS = ['walk1','walk2','walk3','run1','run2','guard1','guard2','guard3']
KIT = ['kick','clap','rim','shot','rifle','scatter','flyby','echo','rail',
       'swell','chime','halt','hurry','tom','both','airkick','airclap','airtom'] + STEPS
KIT += ['head', 'edge', 'skin', 'rollhead', 'rollskin', 'rolledge', 'rolltap', 'tap']
KIT.extend(ambient.SAMPLES)
dictionary = {0:0}
waves = list(SUNNY['waves'])


def instrument(weights):
    v = [sum(a*sin((i+.5)*pi*k/16) for k,a in enumerate(weights,1)) for i in range(32)]
    wave = ''.join('%x'%round(7.5+7.45*x/max(map(abs,v))) for x in v)
    if wave in waves:
        return waves.index(wave)
    waves.append(wave)
    return len(waves)-1


pluck = instrument((1,.42,.25,.08,.09))
ring = instrument((1,.29,.09,.03))
reed = instrument((1,.55,.21,.06,.04))
flute = instrument((1,.09,.03))
# G3/D4/G4 chord above a missing G2 fundamental.
strum = instrument((0,.82,1,.68,0,.12,0,.04))
BRADY = json.loads((ASSETS/'caught-voice.json').read_text())
CAUGHT_FIRST = len(waves)
waves.extend(BRADY['waves'])


def pitch(note, wave=False):
    scale = 65536 if wave else 131072
    period = 2048-round(scale/(440*2**((note-69)/12)))
    assert 0 <= period <= 2047
    return period << 16


def chart(song, part):
    source = ASSETS/f'{song}-{part}.json'
    for t,d,m,v in json.loads(source.read_text()):
        yield round(t*FPS), round((t+d)*FPS), m,v


def arrange(song):
    if song=='l01':
        return ambient.arrange()
    length = LENGTH[song]
    changes = defaultdict(list)

    def add(t, word):
        if 0 <= t < length:
            changes[t].append(word)

    def line(channel, notes):
        last = 0
        for start,stop,word in notes:
            if last and start > last:
                add(last, channel)
            add(start,word)
            last = stop
        if last:
            add(last,channel)

    # Pulse channels bottom out at 64 Hz. Lift only the low roots.
    bass = []
    for t,e,m,v in chart(song,'bass'):
        m += 12 if m<36 else 0
        level = min(4,max(2,(v+7)//25))
        envelope = 0x84
        if song=='caught':
            # Low plucks and bowed roots, with space for the hand drum.
            level = 3 if m<48 else 2
            envelope = 0x680 if m<48 else 0x80
        bass.append((t,e,BASS | pitch(m) | level<<12 | envelope))
    line(BASS,bass)

    # Let the melody keep a channel through all chord changes. Interleave
    # the backing tones, giving overlapping harmony and strings priority.
    chords = defaultdict(list)
    for t,e,m,v in chart(song,'backing'):
        chords[t].append((m,e,v))
    pick = {}
    lead = []
    for idx,t in enumerate(sorted(chords)):
        notes = sorted(chords[t])
        m,e,v = notes[idx % len(notes)]
        if song=='radio' and t<7*FPS:
            lead.append((t,e,WAVE | pitch(43,True) | strum | 0x4000))
            m=notes[-1][0]
        # A half-duty pulse removes the even harmonics of Duet's narrow
        # strum. Keep the offbeats light under the voice.
        level = 3 if v>=78 else 2
        pick[t]=(e,PICK | pitch(m) | level<<12 | (0x81 if song=='radio' else 0x84))
        if song=='caught':
            # Hand the pulse to the higher answer after the pluck decays.
            pick[t]=(min(e,t+16),PICK | pitch(m) | 0x3380)
        elif e-t>=16:
            m = notes[-1 if idx%len(notes)!=len(notes)-1 else 0][0]
            pick[(e+t)//2]=(e,PICK | pitch(m) | (level-1)<<12 | 0x84)
    # Caught's exposed flute, bowed melody and singer share one measured
    # contour bank. Only the other songs use separate instrumental patches.
    for t,e,m,v in ([] if song=='caught' else chart(song,'lead')):
        if song=='radio' and t>30*FPS:
            for key in list(pick):
                if t<=key<e:
                    del pick[key]
            pick[t]=(e,PICK | pitch(m) | 0x2087)
        else:
            shape = flute if m>=80 else pluck if song=='menu' else reed
            volume = 0x8000 if v>=105 and shape!=flute else 0x4000
            lead.append((t,e,WAVE | pitch(m,True) | shape | volume))
    for t,e,m,v in chart(song,'harmony'):
        if song=='caught':
            start=max([t]+[end for when,(end,_) in pick.items() if when<=t<end])
            stop=min([e]+[when for when in pick if when>t])
            if stop-start>=5:
                pick[start]=(stop,PICK | pitch(m) | 0x1084)
        elif song=='menu' or t not in pick:
            pick[t]=(e,PICK | pitch(m) | 0x2085)
    line(PICK, ((t,*pick[t]) for t in sorted(pick)))
    # Lead and Sunny alternate on the wave channel, including Menu's flute.
    occupied = set()
    melody = {}
    for t,e,word in lead:
        occupied.update(range(t,e))
        melody[t]=word
        duration=e-t
        if song=='menu' and duration>=12 and word&255==pluck:
            # Plucked-string scoop, decay and ~5 Hz vibrato. Pitch changes
            # keep the oscillator running instead of retriggering the wave.
            note = (word>>16)&2047
            melody[t] = (word & ~0x7ff0000) | (note-6)<<16
            for age in range(2,min(duration,48),3):
                depth = round(1.6*sin(age*pi/6))
                volume = word&0xe000 if age<5 else 0x4000
                if age>duration-4:
                    volume=0x6000
                # One switch from pick attack to a darker sustained cycle.
                change = WAVE | ring if age==5 else BEND
                melody[t+age]=change | (note+depth)<<16 | volume
        melody[e]=RELEASE
    def distance(i,j):
        return sum((int(x,16)-int(y,16))**2 for x,y in zip(waves[i],waves[j]))

    voice = BRADY if song=='caught' else SUNNY
    for stop, hiss, vowel in voice[song]:
        if hiss:
            add(vowel[0][0]-2,NOISE | 0x43<<16 | hiss<<12 | 0x100)
        previous = None
        held = None
        for t,idx,period,level in vowel:
            if song=='caught':
                idx+=CAUGHT_FIRST
            if t in occupied:
                previous=None
                continue
            if previous is None or distance(idx,previous)>112:
                melody[t]=WAVE | period<<16 | level<<13 | idx
                previous=idx
            elif held != (period,level):
                melody[t]=BEND | period<<16 | level<<13
            held = period,level
        if stop not in occupied:
            melody[stop]=RELEASE
    for t,word in sorted(melody.items()):
        add(t,word)
    kit = defaultdict(list)
    for t,e,m,v in chart(song,'drums'):
        if m in (42,46,37):
            env = (1+(m==46 and v>=80))<<12 | (0x200 if m==46 else 0x100)
            add(t,NOISE | (0x45 if m==37 else 0x34)<<16 | env)
        else:
            name = {36:'kick',38:'clap',48:'rim',45:'tom'}[m]
            kit[t].append(name)
            if m==38 and v>100:
                add(t,NOISE | 0x44<<16 | 0x1100)
    times = sorted(kit)
    for i,t in enumerate(times):
        names = kit[t]
        if len(names)>1:
            assert sorted(names)==['kick','tom']
            name='both'
        else:
            name=names[0]
        if song=='caught':
            name = {'kick':'head','tom':'edge','rim':'skin','clap':'tap'}[name]
            if i+1<len(times) and times[i+1]-t<27:
                name = 'roll'+name
        elif song=='radio':
            name = 'air'+name
        add(t,DRUM | (KIT.index(name)+1))
    # Stagger crowded attacks by at most one refresh. Put auxiliary
    # strums and noise on the shoulder of the beat, leave kick and bass.
    for t in sorted(changes):
        if len(changes[t])>3:
            for word in changes[t][:]:
                if len(changes[t])<=3:
                    break
                if word>>27 in (2,3):
                    dst=min((t+1,t-1),key=lambda n:len(changes[n]))
                    changes[t].remove(word)
                    changes[dst].append(word)
    # A loud Radio attack can coincide with a moving source. Put its PCM
    # onset one refresh early when this lightens the busiest adjacent pair.
    if song=='radio':
        for t in sorted(kit):
            if t<1 or changes[t-1]:
                continue
            hit=next(w for w in changes[t] if w>>27==4)
            if len(changes[t]) + len(changes[t+1]) >= 3 and len(changes[t-2])<=1:
                changes[t].remove(hit)
                changes[t-1].append(hit)
        # On the remaining dense beats, put soft hats on an empty
        # shoulder. Leave the bass, vocals and lead attacks on the beat.
        for t in sorted(changes):
            if len(changes[t])<3 or t<2:
                continue
            for word in changes[t]:
                if word>>27==3 and not changes[t-1] and not changes[t-2]:
                    changes[t].remove(word)
                    changes[t-2].append(word)
                    break
        # A dense strum can still be bracketed by a sampled drum and
        # another chord. Keep the hat with its drum, follow with the
        # bass, then leave a gap before the lead.
        for t in sorted(kit):
            if (t<2 or changes[t-2]
                    or not changes[t+1] or len(changes[t])<2):
                continue
            drum = next((w for w in changes[t-1] if w>>27==4), None)
            hat = next((w for w in changes[t] if w>>27==3), None)
            if (drum and not hat and len(changes[t+1])==1
                    and changes[t+1][0]>>27==3 and not changes[t+2]):
                # Keep soft noise away from the expensive wave upload.
                changes[t+2].append(changes[t+1].pop())
            if drum and hat and len(changes[t-1])==1:
                changes[t-1].remove(drum)
                changes[t-2].append(drum)
                changes[t].remove(hat)
                changes[t-2].append(hat)
                for note in changes[t][:]:
                    if note>>27==1 and not any(w>>27==1 for w in changes[t-2]):
                        changes[t].remove(note)
                        changes[t-1].append(note)
    return changes


def compile_song(song):
    # A delay belongs to the following event. Zero delay joins writes.
    rows = []
    prev = 0
    changes = arrange(song)
    for t in sorted(changes):
        for word in changes[t]:
            while t-prev>31:
                rows.append(31<<11)
                prev += 31
            key = dictionary.setdefault(word,len(dictionary))
            assert key<2048
            rows.append((t-prev)<<11 | key)
            prev = t
    # A final delay always follows a command. Preserve the exact last gap.
    remain = LENGTH[song]-prev
    assert remain>0 and len(waves)<=256
    while remain>31:
        rows.append(31<<11)
        remain-=31
    rows.append(remain<<11)
    print(song, len(rows), 'commands, peak in one refresh', max(map(len,changes.values())))
    return rows
