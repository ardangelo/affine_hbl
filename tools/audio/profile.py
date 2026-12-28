"""Profile the release GBA audio in mGBA 0.10.5.

Writes unscaled stereo WAVs, text traces and JSON measurements under
build/audio/release. Each pair_costs entry holds IRQ count, longest
IRQ, total IRQ time, tick time and listener time in that order. The comparison
uses the sum of the last three fields for each adjacent pair of refreshes.
The Pearl stepper includes IRQ time inside the listener twice if they overlap
and omits initial IRQ entry latency. FIFO depths are sampled at refill entry.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import wave
from array import array
from concurrent.futures import ThreadPoolExecutor

from tools import audio_budget as budget
from .routes import RETURN, SCENARIOS, TO_SHELF

BUILD = Path("build/audio")
OUT = BUILD / "release"
PEARL = Path("trials/radio")
RATE = 32768
CYCLES = budget.FRAME_CYCLES // 2
# mGBA 0.10.5 without BIOS starts on line 126. The first frame ends at VBlank.
FIRST = 117 + 224 + (160 - 127) * 1232
PERIOD = {"menu": 4025, "radio": 3762}
ROUTES = {
    **SCENARIOS,
    "menu": "0 4210\n",
    "radio": "0 60\n12 8\n0 3930\n",
    "effects": (PEARL / "vox/test.txt").read_text(),
    "walk": "0 255\n8 4\n0 25\n" + TO_SHELF + RETURN + "0 168\n",
    "pause": "0 60\n8 8\n" + TO_SHELF + "0 80\n4 6\n0 60\n4 6\n0 120\n",
    # Walk left, then sprint right through the bank's gait transition.
    "stride": "0 80\n8 2\n32 62\n528 94\n0 10\n",
    # During the vocal, alternate weapon auditions each simulation step, then
    # in a separate take play both guard calls with time for each to finish.
    "alternating": "0 1438\n" + "544 2\n576 2\n" * 640,
    "calls": "0 1438\n" + "1 2\n0 38\n257 2\n0 38\n" * 32,
}


# A rifle shot with outdoor echo every eight refreshes over the vocal section.
# Cycle the alignment against the four possible two-refresh input phases.
# Break twice for guard calls, preserving the phase across the pauses.
BURST = "576 2\n0 6\n"
for phase in range(4):
    # Run past moving guards and back at four different music alignments.
    ROUTES[f"sprint{phase}"] = (
        f"0 {80 + 2*phase}\n10 2\n" + TO_SHELF + RETURN + "0 60\n"
    )
    ROUTES[f"stress{phase}"] = (
        f"0 {1440 + phase * 2}\n" + BURST * 30 + "0 16\n1 4\n0 76\n" +
        BURST * 130 + "0 16\n257 4\n0 76\n" + BURST * 128
    )


def dump(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n")


def build_capture():
    src = Path(os.environ.get("MGBA_SRC", "../mgba"))
    lib = BUILD / "radio/mgba"
    if not (lib / "libmgba.so").exists():
        lib = OUT / "mgba"
        if not (lib / "libmgba.so").exists():
            subprocess.run(["cmake", "-S", src, "-B", lib, "-DCMAKE_POLICY_VERSION_MINIMUM=3.5",
                            "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_QT=OFF", "-DBUILD_SDL=OFF",
                            "-DUSE_FFMPEG=OFF", "-DUSE_SQLITE3=OFF", "-DUSE_ELF=OFF",
                            "-DUSE_LUA=OFF", "-DBUILD_SHARED=ON", "-DM_CORE_GB=OFF",
                            "-DBUILD_STATIC=OFF", "-DENABLE_SCRIPTING=OFF"], check=True)
            subprocess.run(["cmake", "--build", lib, "-j6", "--target", "mgba"], check=True)
    if 'projectVersion = "0.10.5"' not in (lib / "version.c").read_text():
        raise RuntimeError("Expected mGBA 0.10.5")
    # Use the same instruction stepper and FIFO probe as the reference experiment.
    binary = OUT / "capture"
    tmp = OUT / f"capture-{os.getpid()}"
    subprocess.run(["gcc", "-O2", "-DUSE_DEBUGGERS", "-DM_CORE_GBA", f"-I{src}/include",
                    f"-I{lib}/include", PEARL / "capture.c", f"-L{lib}",
                    f"-Wl,-rpath,{lib.resolve()}", "-lmgba", "-o", tmp], check=True)
    tmp.replace(binary)
    return binary


def addresses(elf):
    symbols = subprocess.check_output(["arm-none-eabi-nm", elf], text=True)
    addrs = {name: addr for addr, name in re.findall(r"^(\w+) \w (\S+)$", symbols, re.M)}
    code = subprocess.check_output(["arm-none-eabi-objdump", "-dC", "--disassemble=main", elf],
                                   text=True)
    after = code.split("<Game::Simulate()>\n")[-1]
    begin = re.match(r"\s*([0-9a-f]+):", after)
    calls = re.findall(r"^\s*([0-9a-f]+):.*\bbl\s+(.+)$", after, re.M)
    if not begin or len(calls) != 3 or "FlipAffineBuffer" not in calls[2][1]:
        raise ValueError(f"Check listener and Render boundaries in {elf}")
    # The listener consumes the final eye between Render and Flip. Thumb calls
    # can resolve to anonymous veneers, so locate the boundary by call order.
    return_pc = int(calls[0][0], 16) + 4
    if not re.search(rf"^\s*{return_pc:x}:", after, re.M):
        raise ValueError(f"Check Render return in {elf}")
    start, end = f"{return_pc:x}", calls[2][0]
    args = [addrs["radioInfo"], addrs["radioCommand"], addrs["_ZN5pearl6refillEv"],
            addrs["_ZN5pearl4tickEv"], start, end, addrs["_ZN5pearl5voiceE"]]
    nm = subprocess.check_output(["arm-none-eabi-nm", "-S", elf], text=True)
    size = int(re.search(r"^\w+ (\w+) \w _ZN5pearl5voiceE$", nm, re.M)[1],16)
    assert size % 2 == 0
    args.append(f"{int(args[-1],16) + size//2:x}")
    return args


def write_wav(path, data):
    with wave.open(str(path), "wb") as out:
        out.setparams((2, 2, RATE, 0, "NONE", "NONE"))
        out.writeframes(data)


def sample_index(frame):
    return round((FIRST + (frame - 1) * CYCLES) / 512)


def measure(binary, route, args, digest):
    prefix = OUT / route
    raw = prefix.with_suffix(f".{os.getpid()}.raw")
    capture = [binary, "main.gba", *args[:2], raw, os.devnull, *args[2:]]
    script = ROUTES[route]
    # Leave the last post-render command time to reach VBlank.
    if route == "alternating":
        script += "0 4\n"
    trace = subprocess.check_output(capture, input=script, text=True)
    frames, costs, queued = [], [], []
    lanes = [[], []]
    overlap = 0
    lines = []
    for line in trace.splitlines():
        if not line.startswith(("COST ", "FIFO ")) and not line[:1].isdigit():
            continue
        lines.append(line)
        if line.startswith("COST "):
            frame, irqs, irq, refill, tick, listener = map(int, line.split()[1:])
            assert frame == len(costs)
            costs.append((irqs, irq, refill, tick, listener))
        elif line.startswith("FIFO "):
            stats = list(map(int, line.split()[2:]))
            assert len(stats) == 4
            # The mixer feeds both ears whenever either source has PCM left.
            if any(stats[1::2]):
                for index, count in enumerate(stats[::2]):
                    queued.append(count)
                    lanes[index].append(count)
            overlap += sum(stats[1::2]) == 2
        else:
            row = tuple(map(int, line.split()))
            assert len(row) == 11 and row[0] == len(frames)
            frames.append(row)
    prefix.with_suffix(".txt").write_text("\n".join(lines) + "\n")
    assert len(costs) == len(frames) == sum(int(s.split()[1]) for s in script.splitlines())
    pcm = raw.read_bytes()
    write_wav(prefix.with_suffix(".wav"), pcm)
    raw.unlink()
    samples = array("h", pcm)
    peak = max(map(abs, samples))
    assert abs(len(pcm) / 4 - len(frames) * CYCLES / 512) < CYCLES / 512
    totals = [sum(c[2:]) for c in costs]
    worst, first = max((a + b, i) for i, (a, b) in enumerate(zip(totals, totals[1:])))
    irqs, irq, refill, tick, listener = map(max, zip(*costs))
    hits, shots, calls = frames[-1][6:9]
    errors = []

    def require(condition, failure):
        if not condition:
            errors.append(failure)

    require(worst <= budget.CYCLES, f"{worst} > {budget.CYCLES} cycles")
    require(0 < listener and 0 < tick, "missing listener or tick timing")
    require(500 < peak < 32767, "silent or clipped output")
    require(hits and queued and min(queued) > 0 and irq > 0, "missing or empty FIFO")
    if route in ("effects", "combat"):
        require(shots == (6 if route == "effects" else 7) and calls == 2, f"recorded {shots} shots and {calls} calls")
    if route == "effects":
        first_pass = 506
        for frame, side in [(first_pass, 0), (first_pass+3, 1)]:
            window = samples[2*sample_index(frame):2*sample_index(frame + 1)]
            power = [sum(x*x for x in window[ch::2]) for ch in (0, 1)]
            require(power[side] > power[1-side], "missing stereo pass")
    if route.startswith("stress") or route in ("alternating", "calls"):
        expected = {"alternating": (1280, 0), "calls": (0, 64)}.get(route, (288, 2))
        require((shots, calls) == expected and frames[-1][9] > 3800, "missing vocal stress effects")
    if route == "pause":
        paused = [f[0] for f in frames if f[2] == 128]
        require(len(paused) >= 50 and frames[-1][2] != 128, "missing pause/resume")
        if len(paused) >= 50:
            quiet = samples[2*sample_index(paused[15]):2*sample_index(paused[-1])]
            require(max(map(abs, quiet)) < 64, "output during pause")
            require(frames[-1][10] == frames[paused[0]][10] + 1, "missing radio restart")
    if route == "walk" or route.startswith("sprint"):
        levels = [f[3] for f in frames]
        require(levels[-1] == 0 and 0x11 in levels and 0x22 in levels, "reach and leave shelf")
    if route == "walk":
        require(any((v&15) > (v>>4) for v in levels) and
                any((v&15) < (v>>4) for v in levels), "missing about-face pan")
        start = next(f[0] for f in frames if f[10] == 2)
        require(all(f[9] == (f[0]-start) % PERIOD["radio"] for f in frames[start:]),
                "lost station clock during walk")
    row = dict(rom_sha256=digest, frames=len(frames), peak_pair=worst, first_frame=first,
               pair_costs=costs[first:first+2], max_irqs=irqs, max_irq=irq, max_refill=refill,
               max_tick=tick, max_listener=listener, active_refills=len(queued),
               min_fifo=min(queued, default=None), max_fifo=max(queued, default=None),
               pcm_peak=peak, hits=hits, shots=shots, calls=calls, errors=errors)
    row.update(lane_refills=list(map(len,lanes)), simultaneous=overlap,
               lane_min=[min(q,default=None) for q in lanes])
    if route in PERIOD:
        starts = [f[0] for prev, f in zip(frames, frames[1:]) if f[10] != prev[10]]
        if route == "radio":
            starts = [f for f in starts if f >= 60]
        period = PERIOD[route]
        require(len(starts) == 2 and starts[1] - starts[0] == period, f"loop boundaries {starts}")
        if starts:
            start = starts[0]
            require(all(f[9] == (f[0] - start) % period
                        for f in frames[start:]), "song clock discontinuity")
            offset = sample_index(start)
            length = round(period * CYCLES / 512)
            row.update(start_frame=start, start_sample=offset, start_seconds=offset / RATE,
                       loop_samples=length, loop_frames=period)
            write_wav(prefix.with_name(route + "-loop.wav"), pcm[offset*4:(offset+length)*4])
    dump(prefix.with_suffix(".json"), row)
    print(f"{route}: {worst} cycles @ {first}, {costs[first:first+2]}, "
          f"FIFO {row['min_fifo']}–{row['max_fifo']} ({len(queued)}), "
          f"{shots} shots, {calls} calls", *errors, flush=True)
    return not errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scenarios", nargs="*", metavar="scenario")
    routes = parser.parse_args().scenarios or list(ROUTES)
    if set(routes) - set(ROUTES):
        parser.error(f"Expected scenarios from {list(ROUTES)}")
    OUT.mkdir(parents=True,exist_ok=True)
    binary = build_capture()
    args = addresses(Path("main.elf"))
    rom = Path("main.gba")
    digest = hashlib.sha256(rom.read_bytes()).hexdigest()
    with ThreadPoolExecutor(3) as pool:
        jobs = [pool.submit(measure, binary, route, args, digest) for route in dict.fromkeys(routes)]
        results = [job.result() for job in jobs]
    if digest != hashlib.sha256(rom.read_bytes()).hexdigest():
        raise RuntimeError("ROM changed during profiling")
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
