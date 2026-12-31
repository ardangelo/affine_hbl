"""Check the published BG2 transform across P08 on both release ROMs."""
import json
from pathlib import Path
import subprocess
import sys
from types import SimpleNamespace

sys.path.insert(0, str(Path.cwd()))
from tools.profile_renderer import symbols
from tools.verify_status import publications


def signed(word):
    return (word + 32768) % 65536 - 32768


def sample(rom, display, fields, tape):
    build = SimpleNamespace(rom=rom, display=display)
    sampler = "local function sample() return {" + ",".join(fields) + "} end"
    return publications(build, tape, "threshold", sampler)


def check_windows(rom, display, start, stride):
    # WindowRegisters follows the 161 affine rows. Each window is ten
    # bytes. Inspect a ground scanline before and after the half-turn.
    line = f"({start}+emu:read8({display})*{stride}+32*161+10*116)"
    fields = [f"emu:read16({line}+{i})" for i in (0, 2, 4, 8)]
    tape = json.loads(Path("trials/marquee/approach.json").read_text())
    reverse = tape[:4] + [["B+Down", 1], ["-", 23], ["Left", 133],
                          ["-", 15], ["Right", 133], ["-", 15]]
    for west, keys in enumerate((tape, reverse)):
        split_rows = 0
        for tic, values in enumerate(sample(rom, display, fields, keys)):
            upper, lower, enabled, mask = values
            if not enabled:
                assert lower == 240 and not upper
                continue
            assert mask == 0x3438
            left, right = (lower, upper) if west else (upper, lower)
            assert left >> 8 == 0 and right & 255 == 240 and left == right >> 8, (rom, tic)
            split_rows += 0 < left < 240
        assert split_rows == (72 if west else 82), (rom, west, split_rows)
    print(rom, "east and west floor windows meet across both traversals")


def check(rom, buffers):
    elf = rom.with_suffix(".elf")
    table = symbols(elf)
    display = table["frames::displayIndex"]
    query = f'printf "%u %u\\n", &{buffers}[0], sizeof(RenderFrame)'
    reply = subprocess.check_output(
        ["arm-none-eabi-gdb", "-nx", "-batch", "-ex", query, str(elf)], text=True)
    start, stride = map(int, reply.splitlines()[-1].split())
    eye = table["shop::displayed"]
    rows = (88, 104, 120)
    fields = [f"emu:read32({eye + offset})" for offset in (4, 8, 12)]
    for row in rows:
        line = f"({start + 32 * row}+emu:read8({display})*{stride})"
        fields.extend((f"emu:read16({line}+4)", f"emu:read32({line}+12)"))
    tape = json.loads(Path("trials/marquee/early.json").read_text())[:8]
    samples = sample(rom, display, fields, tape)
    # The published page is one build behind the live view. With the
    # camera pointing south the centre pixel must retain the camera's Z
    # coordinate at all depths, even as the boom clears the top step.
    for tic in range(143, 173):
        z, cosine, sine = samples[tic-1][:3]
        assert (cosine, sine) == (0, 4096)
        expected = 320*256 + 192 + ((13*(512 + signed(z) + 64*256)) >> 3)
        registers = samples[tic][3:]
        for row, pc, y in zip(rows, registers[::2], registers[1::2], strict=True):
            error = y + 120*signed(pc) - expected
            assert error == 0, (rom, tic, row, error / 256)
    print(rom, "30 frames, 90 exact floor coordinates")
    check_windows(rom, display, start, stride)


check(Path("main.gba"), "frames::buffers")
check(Path("build/gba-silent-longplay/main.gba"), "frames::storage.live.buffers")
