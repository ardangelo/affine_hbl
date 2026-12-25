# Audio on GBA

Last Copy reserves space and time for audio in the shared engine. The release, SDL and browser builds are silent. [Pearl FM](../trials/radio/README.md) is a separate playable GBA experiment with an original score, a radio on the Stockroom shelf, a sampled Mandarin vocal and combat sounds.

## Hear it

Use the [GBA build environment](testing.md#normal-build) from the repository root.

```sh
export VOX=3
make -j6 -f trials/radio/Makefile
```

Open `build/audio/sunny/main.gba` in mGBA. Press **Start** and hold **Up** through both corners. Stop beside the blue radio, then hold **B** and tap **Down** to turn back. Walk away to hear the drone return. At the title, try **Left**, **Up** and **Right** for three weapons. Hold **L** while selecting a weapon for the outdoor echo. **R + Start** starts combat. See [all controls and variants](../trials/radio/vox/README.md#controls).

## Which check protects what?

The [budget constants](../tools/audio_budget.py) apply to a complete simulation step, two display refreshes at 29.86 updates per second. Audio shares the 561,792-cycle deadline with video and gameplay.

| Resource | Reserved | Sampled singer uses | Left inside the allocation |
| --- | ---: | ---: | ---: |
| EWRAM | 24,576 B | 24,236 B | 340 B |
| Peak IWRAM | 1,152 B | 1,088 B | 64 B |
| Audio cycles per adjacent pair | 4,000 | 3,678 | 322 |

- **Engine changes.** Run `make shop-mgba`. The [link audit](gba.md#audio-reserves) protects free memory in the silent engine. The [timing checks](testing.md#audio-budget-checks) test the preparation ceiling and whether a separate ROM can spend the reserved cycles before a flip. The 240 bytes of IWRAM and 968 bytes of EWRAM left for engine changes are independent of the unused audio allocation.
- **Player or content changes.** The trial Makefile links a silent control from the same sources. Its [audit](../trials/radio/audit.py) checks the control's reserves, both physical limits, code placement and the added memory. Count all load images in EWRAM, including code copied into IWRAM. Count only the largest live overlay in peak IWRAM. The radio artwork, score and diagnostics are included in the difference.
- **Playback timing.** Run the checks below with the actual player. A fixed wait cannot model refill latency, voice preemption or an interrupt arriving mid-render.

```sh
export VOX=3
python3 -m trials.radio.check
python3 -m trials.radio.phase
MGBA_SRC=/path/to/mgba PROFILE=1 bash trials/radio/preview.sh
```

The first command after setting `VOX` replays both camera modes, compares screenshots to the control, and runs pacing and stress paths. The second varies the song alignment on stress path 56 across 64 offsets. The [preview prerequisites](../trials/radio/README.md#reproduce-from-the-repository-root) include mGBA 0.10.5 source. The preview captures the walk, combat and title test, then runs the [report](../trials/radio/report.py). It checks the busiest adjacent pair across each recording, including pairs that straddle a simulation step. `PROFILE=0` skips cycle tracing for listening only.

The report sums elapsed listener time, VBlank audio work and Timer 1 service. It can count an IRQ inside the listener twice and excludes initial IRQ entry latency. The sampled singer kept at least four samples queued across 3,412 nonterminal refills on mGBA. These measurements cover the recorded inputs. Check real hardware before relying on the margin. The [backward-vault detour](testing.md#last-copy-on-mgba-0105) still has two late updates with or without audio.

## Runtime ownership

[The trial build](../trials/radio/Makefile) inserts a listener after simulation and a tick in the VBlank handler. It keeps the product's simulation, render and publication order. It builds private entry, video and shelf sources under `build/audio/`.

| Owner | Responsibility |
| --- | --- |
| [Gameplay listener](../trials/radio/Cues.hpp) | Publish one aligned command per update. Bits 0–3 carry radio gain, 4–5 carry foot and echo flags, 7 requests silence, 8–15 identify one event and 16–31 carry the tic or audition serial. |
| [VBlank player](../trials/radio/Player.hpp) | Advance music every refresh, consume changed commands and move gain one step toward its target every eight refreshes. Pause silences playback. Resume restarts the arrangement. |
| [Voice and effects](../trials/radio/vox/Parts.hpp) | Use the wave channel for the vocal, two pulse channels for accompaniment and noise for consonants and transients. A single sampled voice handles percussion, speech and effects. Higher priority interrupts lower priority. |
| Direct Sound B | Timer 0 clocks signed PCM at 96 samples per refresh, or 48 for drums. Cascaded Timer 1 requests service every 24 samples. Prime 28 bytes and refill 24 at a time, with a final 20-byte write. Timer 3 measures the player tick. |
| [Video](gba.md) | Keep all four HBlank DMA streams. The earlier GBT experiment could borrow DMA2 on uniform lighting pages. Current lighting can change blend registers across a quiet room, so radio distance alone cannot authorize that handoff. |

A nearby radio changes the arrangement in stages. Gain 3 introduces the lead, 8 switches the backing, and 12 enables percussion and the vocal after the intro. Place a source away from costly camera transitions and profile the route in both directions. The trial deliberately forces full gain during inspection.

## Authoring and integration

Edit [score.py](../trials/radio/score.py) for the 256 four-byte rows and instrument definitions. Edit [vox/bank.py](../trials/radio/vox/bank.py) for the vocal sequence, drum lengths and weapon sounds. The compiler emits `bank.hpp` under the variant's build directory. It precomputes pitch, waveforms and PCM offline. Keep hits aligned to the FIFO refill schedule and check both the memory delta and the worst pair after editing.

The checked-in [waveforms](../trials/radio/vox/sunny.json) and [guard clips](../trials/radio/vox/guards.pcm) are sufficient to rebuild without credentials, raw takes or a game install. See [phoneme extraction](../trials/radio/vox/README.md#turning-speech-into-tracker-instruments) for the optional recording workflow.

For product integration, move cue selection into the shared core and keep playback and device timing behind the system interfaces. The title weapon selector, outdoor echo and scripted overhead pass are demonstrations. The trial has no general acoustic model or polyphonic PCM mixer.
