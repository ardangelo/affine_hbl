"""Build Caught Brady's 3/4 low-string reduction and practice materials.

From the root after separating to build/audio/caught/stems, run
python3 -m tools.audio.transcribe.bass using the create-bass-tab dependencies.
"""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfiltfilt

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / 'build/audio/caught'
SOURCE = ROOT / 'music/create-bass-tab'
AUDIO = ROOT / 'audio'

# Each cell is an eighth. Dashes hold the preceding note or rest.
# X = low Eb2. E = Eb3. G = Gb3. A = Ab3. B = Bb3.
# Stay around fret 11 and lift the hand one fret for high Bb.
POSITIONS = dict(X='E11:1', E='D13:3', G='G11:1', A='G13:3', B='G15:4')
SYSTEMS = [
    ('Opening', 'Let the low E-flat ring, then lift for B-flat', 'X----- ...... B-.... ......'),
    ('First answer', 'Keep the answer light', 'X----- ...... B-.... ......'),
    ('Return', 'Rest under the high tremolo', 'X----- ...... B-.... ......'),
    ('Low double', 'Repeat the low E-flat in bar 15', 'X----- ...... X----- ......'),
    ('Voice enters', 'Keep the inner note beneath the singer', 'E----- ~-.... E----- ~-....'),
    ('Pickup', 'Lift before the short note at the end of bar 22', 'E----- ~-..E- E----- ~-....'),
    ('Strings', 'Follow the low bow, not the drum rolls', 'G---.. A----- ~-..A- G---..'),
    ('Answer', 'Carry G-flat across the barline', 'G-A--G A---E- G----- ~---..'),
    ('Strings return', 'Hold A-flat through the downbeat of bar 35', 'G---.. A----- ~-..A- G-----'),
    ('Closing', 'Let the final E-flat die away', 'G-A--G ~-.... E----- E---..'),
]


def prepare(helpers):
    """Adapt the bundled 4/4 bar checks, clock and meter in a private copy."""
    helpers.mkdir()
    (helpers.parent/'assets').symlink_to(SOURCE/'assets', target_is_directory=True)
    patches = {
        'separate': [],
        'chart': [('if slot != 8:', 'if slot != 6:'),
                  ('sixteenths, expected 16', 'sixteenths, expected 12'),
                  ('beat = 4 * (m - 1)', 'beat = 3 * (m - 1)')],
        'engrave': [('"4/4"', '"3/4"'),
                    ('music(0xE084, sx + 5, Y + S)', 'music(0xE083, sx + 5, Y + S)'),
                    # Keep ledger lines and high ties below the cue text.
                    ('def row(group, y, first):', 'def row(group, y, first):\n    y -= 6'),
                    ('Y = y + 21', 'Y = y + 27'),
                    ('def rest(x, Y, T, size):', 'def rest(x, Y, T, size):\n    if size == 6: size = 8')],
        'render': [('("Isolated Bass", x)', '("Low Strings", x)')],
        'review': [('Isolated Bass', 'Low Strings')],
    }
    for name, replacements in patches.items():
        path = SOURCE/'scripts'/f'{name}.py'
        code = path.read_text()
        for old, new in replacements:
            assert code.count(old)==1, (path, old)
            code = code.replace(old, new)
        (helpers/path.name).write_text(code)


def score(path):
    grid = json.loads((AUDIO/'caught-grid.json').read_text())
    assert grid['meter']==[3,4]
    data = dict(grid, title='Caught Brady', artist="Andrew D’Angelo", fifths=-5,
                footer='Low plucked and bowed strings arranged for bass. Leave the last two seconds for the reverb.',
                rows=[], light=[[3,0],[7,0],[11,0],[22,4],[30,4]])
    for label,cue,pattern in SYSTEMS:
        bars = []
        for bar in pattern.split():
            assert len(bar)==6
            bar = bar.replace('......', '.-----').replace('....', '.---').replace('..', '.-')
            tokens = []
            for i,symbol in enumerate(bar):
                if symbol=='-':
                    continue
                stop = i+1
                while stop<len(bar) and bar[stop]=='-':
                    stop += 1
                if symbol=='~':
                    tab = '~'+note
                elif symbol=='.':
                    tab = 'r'
                else:
                    tab = note = POSITIONS[symbol]
                tokens.append(f'{tab}/{2*(stop-i)}')
            bars.append(' '.join(tokens))
        data['rows'].append(dict(label=label,cue=cue,bars=bars))
    path.write_text(json.dumps(data,indent=2)+'\n')


def isolate(folder):
    # HTDemucs assigns the low strings to "other". Retain the original
    # stereo image, including pedal overtones. Remove low drum leakage
    # in the second half once the low plucked Eb2 is gone.
    folder.mkdir()
    (folder/'mix.wav').symlink_to(OUT/'stems/mix.wav')
    rate, stem = wavfile.read(OUT/'stems/other.wav')
    assert rate==44100 and stem.shape==(2857736,2)
    def band(low):
        return sosfiltfilt(butter(12,[low,249], fs=rate,btype='bandpass',output='sos'),stem,axis=0)
    blend = np.clip(np.arange(len(stem))/rate-24,0,1)[:,None]
    result = (1-blend)*band(62)+blend*band(137)
    wavfile.write(folder/'bass.wav',rate,result.astype('f'))
    return rate,result


def main():
    folder = Path(tempfile.mkdtemp(prefix='bass-',dir=OUT))
    helpers = folder/'scripts'
    print(folder, flush=True)
    prepare(helpers)
    sys.path.insert(0, str(helpers))
    from chart import Chart, TUNING
    path = folder/'chart.json'
    score(path)
    song = Chart(path)
    assert len(song.bars)-1==40
    rate, stem = isolate(folder/'audio')
    events = []
    for bar,slot,key,length in song.notes:
        if key=='.':
            continue
        start, stop = song.time(bar,slot), song.time(bar,slot+length)
        pitch, _, fret, finger, *_ = song.tab[key]
        assert TUNING[key[0]]+fret==pitch and 1<=finger<=4
        if (bar,slot) in song.ties:
            assert events[-1][2]==pitch
            events[-1][1] = round(stop-events[-1][0],5)
            continue
        rms = stem[round(rate*start):round(rate*stop)].std()
        velocity = int(np.clip(round(80+11*np.log2(rms/.012)),45,92))
        if 'light' in song.marks.get((bar,slot),()):
            velocity -= 12
        events.append([round(start,5),round(stop-start,5),pitch,velocity])
    result = folder/'result'
    review = folder/'review'
    subprocess.run([sys.executable,helpers/'render.py',path,folder/'audio',result],check=True)
    subprocess.run([sys.executable,helpers/'review.py',path,folder/'audio',result,review],check=True)
    subprocess.run(['pdftoppm','-scale-to','1250','-png',result/'Caught Brady - EADG Bass.pdf',review/'page'],check=True)
    (AUDIO/'caught-bass.json').write_text('[\n  '+',\n  '.join(map(json.dumps,events))+'\n]\n')
    for source in result.iterdir():
        shutil.copyfile(source, OUT/source.name)


if __name__=='__main__':
    main()
