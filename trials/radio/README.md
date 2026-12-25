# Pearl FM

**[Start with the sampled Mandarin singer](vox/README.md)** for the current vocal builds, guard calls, weapons and title sound test. The figures below cover the instrumental on the same engine revision.

After running the preview, these local outputs are available.

[Listen to the walk](../../build/audio/radio/Pearl-FM.wav) · [Watch the approach and retreat](../../build/audio/radio/Pearl-FM.mp4) · [Watch the seven-shot clear](../../build/audio/radio/Combat.mp4) · [Play the GBA build](../../build/audio/radio/main.gba)

Press Start for Free Run. Hold Up through both automatic turns and stop at the blue radio on the right of the last shelf. Hold B and tap Down to turn around, then walk away with Up. R + Start selects combat from the title. Start + Select enters inspection and deliberately forces the loudest arrangement for testing.

The two original cues share four hardware voices and one sampled voice. In the walk capture, a bowed-metal swell, a detuned drone and a bell give way to a faint pulse melody at 9.9 s. The plucked accompaniment and round bass arrive at 11.1 s. Sampled drums enter at 12.2 s. The full 16-bar D major pop arrangement plays at about 112 BPM. Turning back at 46 s strips the arrangement down until only the room remains around 48 s. The audio comes from the running ROM. Preview processing doubles the level, resamples and fades the very end.

## Why this player

The [earlier GBT experiment](../../docs/audio.md#runtime-ownership) took advantage of uniform blend rows. The current lighting needs DMA2 for changing blend registers even in the stockroom. A quiet room can reduce rendering cost without freeing a channel. Keep all four HBlank streams and let a timer interrupt supply Direct Sound B. This works while approaching, standing beside and leaving the radio. No special blank screen or transfer of DMA ownership is needed.

The custom player decodes four-byte rows and reassigns hardware voices as the radio gets louder. It has a smaller job than [GBT Player](https://github.com/AntonioND/gbt-player/tree/master/gba). There is no S3M interpreter or software mixer. GBT remains an option if tracker compatibility becomes important. Compare it against this same score and the current video path before switching. The bank follows the short-waveform and percussion approach described in [Matt Montag's Chippy study](https://www.mattmontag.com/music/nokia-chippy-soundbank). All instruments and notes here were authored for this trial.

- [score.py](score.py) builds 15,360 bytes of signed 8-bit samples, two 32-point waveforms, pitch and modulation tables and a 1,024-byte score. The reusable hits are kick, clap, rim, gunshot, shoe, rail, swell and chime. Edit the 16 rows per bar, chord symbols and instrument definitions here. A dot sustains, + scoops up and ! accents. The build produces bank.hpp in the output directory. No sample synthesis or floating point runs on the GBA.
- [Cues.hpp](Cues.hpp) sends a single command after simulation. The gain follows distance along the folded route plus a lateral penalty. [Player.hpp](Player.hpp) moves one level every eight refreshes. It changes the arrangement in steps, so the lead can overlap the drone without mixing two entire songs. Pausing silences the player and resuming restarts it. At close range footsteps give way to drums. Gunshots can interrupt percussion, and noise supplies the transient. Reload, cover, landing and injury use the same small bank.
- Timer 0 clocks FIFO B at 16,777,216 / 2,926 Hz, exactly 96 samples per refresh. The three drum sounds run at half this rate and need only two refills per refresh. Timer 1 cascades every 24 samples. Prime 28 bytes, add 24 per interrupt and write 20 for the final batch. Each hit lasts a multiple of 48 samples. The next interrupt stops the voice. Keeping the queue below 32 avoids ambiguous full and empty indices in mGBA 0.10.5. Four samples allow 11,704 cycles of service delay when starting on time. Timer 3 measures the update inside the ROM.
- [shelf.py](shelf.py) compiles near and filtered distant columns for the radio. The [Makefile](Makefile) builds private copies of the entry point, video handler and turn rasterizer. The product map, generated files, SDL and browser remain unchanged. The production version would need shared cue handling and desktop and browser playback.

## Measured on the moving-corner build

The silent control with the shared HUD and overlay optimizations matched the [shop reference](../../tests/baseline/shop.json) byte for byte. See the [vocal trial](vox/README.md) for the HUD split and code placement.

| Linked resource | Silent control | Instrumental |
|---|---:|---:|
| Padded multiboot file | 182,528 | 204,304 |
| EWRAM including zero-fill | 236,600 | 258,420 |
| Peak IWRAM including overlays | 27,280 | 28,204 |

The instrumental uses 21,820 of 24,576 EWRAM bytes, including code, diagnostics, score, samples and 2,496 bytes of radio artwork. It leaves 2,756 bytes inside the allowance and 468 bytes of fast RAM under the project's 28 KiB ceiling.

| mGBA 0.10.5 capture | Mean cycles per refresh | Peak per refresh | Worst adjacent pair | Pair share of 561,792 |
|---|---:|---:|---:|---:|
| Walk, radio and retreat | 726 | 2,215 | 3,772 | 0.671% |
| Combat from boot | 865 | 1,840 | 3,216 | 0.572% |

[capture.c](capture.c) single-steps the running build. The estimates sum the listener between simulation and render, the VBlank audio tick and Timer 1 service from the BIOS vector through IRQ return. Elapsed time includes stalls and can count an interrupt inside the listener twice. It excludes initial IRQ entry latency and any changed rendering cost. The profiler checks for the two calls between simulation and publication. Inspect main.asm when changing toolchains. The walk's longest tick took 1,387 cycles. Its largest summed refill time was 946 cycles in a refresh. Across both captures all 5,173 nonterminal refills found 4–7 samples still available.

**Keep audio within 4,000 cycles per two refreshes**, about 0.71% of the frame. Include it within the existing frame budget. Keep the real player enabled in deadline tests. A constant burn cannot reproduce the interrupt timing. Earlier variants with more frequent refills or slower pitch updates slipped a refresh on inspection path 56. The sampled singer held two refreshes across 64 starting offsets on that path. Verify interrupt latency on physical hardware before relying on this margin.

The five standard routes ran at 29.86 FPS. All 20,884 stress intervals and 3,695 gameplay intervals per camera took two refreshes. The host probes and GBA doorway and portal scenarios passed. Out of 52 captures per camera only two showed a changed region, confined to the shelf. The direct fight ends with three health and seven shots.

## Reproduce from the repository root

Use the [project toolchain](../../docs/testing.md) with devkitARM, libgba, Python, Pillow and scriptable mGBA for the build and replays. The preview additionally needs a native C compiler, CMake, ARM binutils, ffmpeg with libx264, and a local mGBA 0.10.5 source tree. The capture uses that version's internal audio structures. The tested checkout was 26b7884bc.

```sh
make -j6 -f trials/radio/Makefile
python3 tools/regression.py --host
python3 -m trials.radio.check
python3 -m trials.radio.phase
MGBA_SRC=/path/to/mgba bash trials/radio/preview.sh
```

The build audits both images. The replays regenerate scenario addresses privately. The preview writes WAV, MP4, raw streams, input diagnostics and timing logs under build/audio/radio. Use PROFILE=0 for quick playback without instruction tracing. The two text routes contain GBA key masks and durations in display refreshes. Run `python3 -m trials.radio.report` to recheck the saved logs and audio cycle limit. The assets can be rebuilt with only Python and the GBA toolchain.
