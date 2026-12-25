"""Check actual audio events, queue headroom and elapsed emulator cycles."""
from pathlib import Path
import os
from statistics import mean
from array import array

from tools import audio_budget

variant = {"1":"vox","2":"speech","3":"sunny"}.get(os.environ.get("VOX"),"radio")


def check(name):
    base = Path("build/audio")/variant/name
    costs, levels, queued = [], [], []
    for line in base.with_suffix(".txt").read_text().splitlines():
        fields = line.split()
        if not fields:
            continue
        if fields[0] == "COST":
            frame, count, irq, total, tick, cues = map(int, fields[1:])
            assert frame == len(costs) and count <= 4
            costs.append((irq, total, tick, cues))
        elif fields[0] == "FIFO":
            # Terminal interrupt disconnects the exhausted voice.
            if int(fields[3]):
                queued.append(int(fields[2]))
        elif fields[0].isdigit():
            frame, keys, command, level, last, peak, hits, shots = map(int, fields[:8])
            calls = int(fields[8])
            levels.append(level)
    print(name, len(levels), "refreshes,", hits, "samples triggered,", shots, "shots")
    if variant!="radio" and name in ("Combat","Soundcheck"):
        assert calls==2, "missing guard calls"
    if name == "Combat":
        assert shots == 7
    elif name=="Soundcheck":
        assert shots==6
    else:
        assert levels[0] == levels[-1] == 0 and max(levels) == 15
        for level in [3, 8, 12, 15]:
            secs = 280896/16777216
            print("level", level, "from %.2f to %.2f seconds" %
                  (levels.index(level)*secs, (len(levels)-levels[::-1].index(level))*secs))
    pcm = array('h', base.with_suffix(".raw").read_bytes())
    assert 1000 < max(map(abs,pcm)) < 16384, "check preview gain"
    if name=="Soundcheck":
        # Inspect the two sides of the first overhead pass in the actual capture.
        for frame,side in [(504,0),(508,1)]:
            start = round(frame*280896/512)*2
            energy = [sum(x*x for x in pcm[start+c:start+1096:2]) for c in (0,1)]
            assert energy[side] > energy[1-side], "stereo pass"
    if not costs:
        if os.environ.get("PROFILE") != "0":
            raise SystemExit(f"{name}: no timing samples, rerun preview.sh with PROFILE=1")
        print("PROFILE=0, audio cycle check skipped")
        return
    assert len(costs)==len(levels) and queued and min(queued)>0
    print(len(queued), "refills,", min(queued), "to", max(queued), "samples available")
    irq, refill, tick, cues = map(max, zip(*costs))
    assert min(irq, refill, tick, cues)>0
    print("max IRQ",irq,"max IRQ sum",refill,"max tick",tick,"max listener",cues)
    totals=[r+t+c for _,r,t,c in costs]
    peak=max(a+b for a,b in zip(totals,totals[1:]))
    print("mean %.1f, peak %d, worst consecutive pair %d (%.3f%%)" %
          (mean(totals),max(totals),peak,100*peak/audio_budget.FRAME_CYCLES))
    if peak > audio_budget.CYCLES:
        raise SystemExit(f"{name}: {peak} audio cycles exceed the {audio_budget.CYCLES}-cycle reserve")


if __name__=="__main__":
    check("Pearl-FM")
    check("Combat")
    if variant!="radio":
        check("Soundcheck")
