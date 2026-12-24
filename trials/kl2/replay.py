"""Replay the trial from cold boot using the current ELF and the repository's mGBA."""
import json
from functools import lru_cache
from pathlib import Path
import subprocess
import sys
from types import SimpleNamespace
from PIL import Image, ImageChops

root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root))
from tools import profile_renderer as meter

from variant import chain_mode, mode, out, ready_pair, join_limit


@lru_cache(None)
def addresses(directory):
    return meter.symbols(directory/'gba/main.elf')


def build_trial(output):
    # These test profiles already have their own prepared include roots.
    subprocess.run(['make', '-s', '-j2', '-f', 'trials/kl2/Makefile', '-o', 'profile',
                    f'OUT={output.relative_to(root)}', 'gba'], check=True, cwd=root)
    addresses.cache_clear()


def replay(keys, name, captures=False, sequence=False, midpoints=None, hold=20, starts=(12,), out=out):
    symbols = addresses(out)
    fields = 14 if chain_mode else 10
    # The next build may already have started. Read telemetry from the
    # displayed page only. Check every interval from the first publication.
    script = f"""
local keys = {{{','.join(map(str, keys))}}}
local out = {json.dumps(str(out))}
local last,prev,n = -1,0,0
local seen = {{}}
local move = keys[1]
for frame=1,100+#keys*3 do
    emu:setKeys(move)
    emu:runFrame()
    local page = emu:read8({symbols['frames::displayIndex']})
    local cost = {symbols['shopCost']} + page*{2*fields}
    if page~=last and emu:read16(cost)~=0 then
        assert(emu:read32({symbols['shopFailures']})==0, "failed build "..n)
        assert(prev==0 or frame-prev==2, "late publication "..n.." at refresh "..frame)
        prev=frame
        local line = "PROFILE|STEP|"..frame
        for i=0,{fields-1} do line=line.."|"..emu:read16(cost+i*2) end
        print(line)
        local step=emu:read16(cost+12)
        if {str(captures).lower()} then
            if not seen[step] and (step>0 or n==2) then
                emu:screenshot(string.format("%s/{name}%02d.png",out,step))
                seen[step]=true
            end
            if step=={hold} and (n==117 or n==136) then
                emu:screenshot(string.format("%s/{name}-hold%d.png",out,n-116))
            end
        end
        if {str(bool(midpoints)).lower()} and step==20 then
            emu:screenshot(string.format("%s/{midpoints}-%04d.png",out,n))
        end
        if {str(sequence).lower()} then
            emu:screenshot(string.format("%s/{name}%02d.png",out,n))
        end
        n=n+1
        if n>#keys then break end
        move=keys[n+1] or 0
    end
    last=page
end
assert(n==#keys+1)
"""
    rows = meter.run(SimpleNamespace(rom=out/'LastCopy.gba'), script)
    samples = [tuple(map(int, line.split('|')[-(fields+1):])) for line in rows]
    assert len(samples) == len(keys)+1, (name, len(samples))
    for frame, a, b, x, pitch, left, right, step, primed, wide, *guards in samples:
        assert not any(t < step < t+16 for t in starts) or (left,right) == ready_pair, (name, frame, step, left, right)
        assert (a+b)*64 < 561792
    print(f'{name} passed {len(keys)} two-refresh intervals. '
          f'Peak timed build {max((s[1]+s[2])*64 for s in samples)} cycles.')
    turning = [s for s in samples if any(t < s[7] < t+16 for t in starts)]
    if turning:
        peak = max(turning, key=lambda s:s[1]+s[2])
        print(f'  Peak turn build {(peak[1]+peak[2])*64} cycles at step {peak[7]} '
              f'({peak[1]*64} before composition, {peak[2]*64} composing).')
    return samples


def rail_edges(image, horizon=80):
    # At 45 degrees the diagonal lands between x=118 and x=120. Search
    # outwards past dark uprights for the first turquoise counter sample.
    def lip(columns):
        for x in columns:
            for y in range((horizon+12) & ~1,160,2):
                if image.getpixel((x,y)) == (90,239,231):
                    return y
        raise AssertionError('missing counter lip')
    return lip(range(118,106,-2)), lip(range(120,132,2))


def traverse(wide, left=False):
    prefix = 'wide-gba' if wide else 'gba'
    native = 'wide' if wide else 'step'
    if left:
        prefix, native = 'left-'+prefix, 'left-'+native
    # Starting with Select also exercises replacement of a partly sampled pose.
    hold = 26 if left else 20
    keys = [4 if wide else 8, 8] + [64]*44 + [128]*44 + [64]*hold + [0]*(47-hold) + [8]*4
    if left:
        # B held only at the entry. Return traversal must keep this hand.
        keys[14] |= 2
        keys[102] |= 2
    data = replay(keys, prefix, True, hold=hold)
    path = [s[7] for s in data]
    assert path[2:47] == list(range(45)), path[:47]
    assert path[46:91] == list(range(44, -1, -1)) and path[-1] == 0
    assert all(s[9] == wide for s in data[1:])
    first = next(i for i,s in enumerate(data) if s[5:7] == (113,113))
    assert first <= 14 and data[1][5] < 113
    print(f'{prefix} finished both endpoints at step {path[first]}.')
    with Image.open(out/f'{prefix}-hold1.png') as a, Image.open(out/f'{prefix}-hold20.png') as b:
        region = (0,52,160,128) if left else (144,52,240,128)
        assert a.crop(region).tobytes() != b.crop(region).tobytes(), (prefix,'guard frozen')
    for i in range(45):
        with Image.open(out/f'{prefix}{i:02}.png') as im:
            assert im.size == (240, 160)
            if left:
                with Image.open(out/f'{prefix[5:]}{i:02}.png') as other:
                    if i == 20:
                        assert im.tobytes() != other.tobytes()
                        assert im.tobytes() != other.transpose(Image.Transpose.FLIP_LEFT_RIGHT).tobytes()
                    if not 12 < i < 28:
                        assert im.tobytes() == other.tobytes(), (prefix,i)
            if i == 20 and join_limit is not None:
                row_a, row_b = rail_edges(im.convert('RGB'), 90 if wide else 80)
                assert abs(row_a-row_b) <= join_limit, (prefix,row_a,row_b)
                print(f'{prefix} at 45 degrees, counter lip rows {row_a} and {row_b}.')
            if 12 < i < 28:
                other = Image.frombytes('RGBA', im.size, (out/f'{native}{i:02}.rgba').read_bytes())
                delta = ImageChops.difference(im.convert("RGB"), other.convert("RGB"))
                assert max(hi for lo, hi in delta.getextrema()) <= 7, f"{prefix} frame {i} differs"


def changes():
    # No time spent at spawn. Both approaches start with the D-pad held.
    ordinary = replay([64]*52, 'approach', sequence=True)
    assert [s[7] for s in ordinary[:45]] == list(range(45))
    late = replay([64]*12 + [68] + [64]*39, 'changed', sequence=True)
    assert [s[7] for s in late[:13]] == list(range(13))
    assert late[12][5:7] == (113,113) and late[13][5] < 113
    assert late[13][3:5] == (256,2184)
    start = next(i for i,s in enumerate(late) if s[7] == 13)
    delay = start - 13
    assert 0 < delay <= 10 and all(s[7] == 12 for s in late[13:start])
    assert all(s[9] for s in late[13:])
    assert len({s[10] for s in late[13:start]}) == delay
    # Match the departure tic and moving actors with an early lens switch.
    early = replay([68]+[64]*11+[0]*delay+[64]*(40-delay), 'early', sequence=True)
    assert [s[7] for s in early[:13]] == list(range(13))
    assert early[12][5:7] == (113,113)
    assert any(s[5] not in (0,113) for s in early[1:12])
    assert late[start][7] == early[start][7] == 13
    for i in range(start,start+15):
        with Image.open(out/f'changed{i:02}.png') as a, Image.open(out/f'early{i:02}.png') as b:
            assert a.tobytes() == b.tobytes(), f'stale frame {i}'
    print(f'Last-tic switch held {delay} tics. All 15 turn images matched the earlier switch.')
    (out/'progress.json').write_text(json.dumps(dict(approach=ordinary,changed=late)))

    # Change only X, then pitch, leave the pivot mid-job, and come back.
    # A lens change in the middle of rotation must leave the locked view intact.
    edits = [64]*12 + [33,65,128,128,64,64] + [64]*44
    edits[34] = 68
    edits += [128]*16 + [17,129] + [128]*42
    run = replay(edits, 'backtrack')
    assert run[13][3:5] == (64,1092) and run[14][3:5] == (64,1456)
    assert run[13][5] < 113 and run[14][5] < 113
    assert [s[7] for s in run[15:19]] == [11,10,11,12]
    assert run[62][7] == 44 and run[78][7] == 28 and run[-1][7] == 0
    assert run[80][3:5] == (128,1092)
    assert all(s[3:5] == (64,1456) for s in run[15:79])


def reversals():
    # Change direction and build-page parity at every intermediate angle.
    # Walk away from both endpoints, then re-enter without rebuilding.
    keys = [64]*12
    for _ in range(16):
        keys += [64, 0, 128, 64]
    keys += [64]*8 + [128]*8
    for _ in range(16):
        keys += [128, 0, 64, 128]
    run = replay(keys, 'reversals')
    pos = 0
    for key, sample in zip(keys,run[1:]):
        pos += (key == 64) - (key == 128)
        assert sample[7] == pos
        if pos >= 12:
            assert sample[5:7] == (113,113)


if __name__ == '__main__':
    traverse(False)
    traverse(True)
    if mode != 'dual':
        traverse(False, True)
        traverse(True, True)
    changes()
    reversals()
    (out/'verified.txt').write_text((out/'study.txt').read_text())
