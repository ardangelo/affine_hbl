# Audio on GBA

The default Last Copy cartridge plays **Menu** at the title and **Radio** from the blue shelf unit in the Stockroom. Both are tracked arrangements of the supplied recordings. The [audio inputs](../audio/README.md) build offline. Longplay, SDL, the browser mirrors and the timing controls remain silent.

## Hear it

Build with `make main.gba check-gba-link` and use stereo output in mGBA. Press **Start**, take cover with A and vault with Up + A. Turn with B + Right at the first opening. Vault the next vent and turn with B + Left at the landing. Listen as you pass the shutter, then press **B + Down** to turn away from the shelf. The music keeps its place as you move out of range. Pause mutes playback and resume restarts the station.

| Start combination | Encounter |
| --- | --- |
| Start | Play or reset |
| B + Start | Start with patrolling guards |
| Select + Start | Inspection with the station centered |

At the title, **Left**, **Up** and **Right** audition the pistol, rifle and shotgun. For gameplay, change equipment with Left or Right in pause. The listener selects the sound of the equipped gun only on an accepted shot. Hold **L** with a selection for an echo. **A** and **R + A** audition the two guard calls. **Down** plays a stereo pass.

## Footsteps and gunfire

The [Foley C bank](../audio/README.md#hybrid-foley) combines recorded textures with synthesized impacts and short indoor reflections. Walking uses three soft shoe contacts. Sprinting uses two faster contacts and the firmest walking step. Each guard has an independent sequence drawn from three harder boot sounds. The listener advances these sequences on footstep cues, including ones that higher-priority sounds mask. The pistol, rifle and shotgun each have a distinct attack, mechanical action and decay.

All eight steps last three refreshes. Each uses one voice, leaving the second available for overlapping guards. On footstep commands, bits 28–31 select the take and bits 18–19 identify the actor. On sustained updates the high nibble selects the actor whose stereo gains change.

## What moves with the camera

The [listener](../game/audio/Listener.cpp) publishes one word between rendering and the page flip. It uses the final displayed eye, including shoulder movement, recoil and turns. The [spatial calculations](../game/audio/Spatial.hpp) pan entirely from that view. Range combines 70% of the distance from the player with 30% of the distance from the camera. The player's weapon stays in the closest band. Guard footsteps, calls and shots have nine pan positions and six attenuation bands. Outside the Stockroom the station projects through the shutter.

The [GBA player](../system/Audio.cpp) advances the score in VBlank. The pulse, wave and noise channels carry the arrangement and vocal. Two software voices mix PCM to the left and right Direct Sound FIFOs at 56 samples per refresh. The listener sends immediate gains for new effects and rotates updates across sustained sounds. The station spreads its range and pan calculation over three quiet updates. Higher priority sounds can mask footsteps. If the player and a guard shoot on the same tic, the guard shot is queued.

The [bank compiler](../tools/audio/bank.py) generates score commands, wave tables and packed samples in `build/gba-cart/audio/bank.hpp` for the default cartridge. The [art compiler](../tools/audio/shelf.py) adds the radio at both texture resolutions. Rebuild after editing the charts, sample sources or compilers.

## Release checks

The release audio allowance is 24,576 bytes of EWRAM, 1,152 bytes of peak IWRAM and 4,000 cycles per adjacent pair of refreshes.

The [link audit](../tools/audio/audit.py) compares the release with a silent build from the same sources. It checks both physical limits, the [silent reserves](gba.md#audio-reserves), the added memory and player placement. Use `make AUDIO=0 main.gba` to play the control. Run the default build again before profiling.

The cartridge keeps the VBlank tick, voice selection and FIFO refill in IWRAM. The tick includes the score update. The listener, phrase decoder and FIFO priming routine run from ROM. When playback starts, priming queues 28 silent samples per ear before the first voice is assigned. The first refill interrupt arrives after 26 sample clocks. Score loops rewind without resetting the hardware or interrupting active effects.

Follow the [testing guide](testing.md#audio-budget-checks) to measure the current release. The stepper counts the listener, VBlank player and refill service time. It can count an interrupt inside the listener twice and omits initial interrupt entry latency. The measurements cover the recorded routes. Hardware timing remains unverified.

## Earlier Pearl FM trial

The [Pearl FM experiment](../trials/radio/README.md) uses its own score, sampled singer and single PCM voice. The rest of this guide describes that earlier build.

Use the [GBA build environment](testing.md#normal-build) from the repository root.

```sh
export VOX=3
make -j6 -f trials/radio/Makefile
```

Open `build/audio/sunny/main.gba` in mGBA. Press **Start** and hold **Up** through both corners. Stop beside the blue radio, then hold **B** and tap **Down** to turn back. Walk away to hear the drone return. At the title, try **Left**, **Up** and **Right** for three weapons. Hold **L** while selecting a weapon for the outdoor echo. **R + Start** starts combat. See [all controls and variants](../trials/radio/vox/README.md#controls).

### Which check protects what?

The [budget constants](../tools/audio_budget.py) apply to a complete simulation step, two display refreshes at 29.86 updates per second. Audio shares the 561,792-cycle deadline with video and gameplay.

| Resource | Reserved | Sampled singer uses | Left inside the allocation |
| --- | ---: | ---: | ---: |
| EWRAM | 24,576 B | 24,236 B | 340 B |
| Peak IWRAM | 1,152 B | 1,088 B | 64 B |
| Audio cycles per adjacent pair | 4,000 | 3,678 | 322 |

- **Engine changes.** Run `make shop-mgba` on the shared engine. The [link audit](gba.md#audio-reserves) protects free memory in the silent engine. The [timing checks](testing.md#audio-budget-checks) test the preparation ceiling and whether a separate ROM can spend the reserved cycles before a flip. The 228 bytes of IWRAM and 5,016 bytes of EWRAM left for engine changes are independent of the unused audio allocation.
- **Player or content changes.** The trial Makefile links a silent control from the same sources. Its [audit](../trials/radio/audit.py) checks the control's reserves, both physical limits, code placement and the added memory. Count all load images in EWRAM, including code copied into IWRAM. Count only the largest live overlay in peak IWRAM. The radio artwork, score and diagnostics are included in the difference.
- **Playback timing.** Run the checks below with the actual player. A fixed wait cannot model refill latency, voice preemption or an interrupt arriving mid-render.

```sh
export VOX=3
python3 -m trials.radio.check
python3 -m trials.radio.phase
MGBA_SRC=/path/to/mgba PROFILE=1 bash trials/radio/preview.sh
```

The first command after setting `VOX` replays both camera modes, compares screenshots to the control, and runs pacing and stress paths. The second varies the song alignment on stress path 56 across 64 offsets. The [preview prerequisites](../trials/radio/README.md#reproduce-from-the-repository-root) include mGBA 0.10.5 source. The preview captures the walk, combat and title test, then runs the [report](../trials/radio/report.py). It checks the busiest adjacent pair across each recording, including pairs that straddle a simulation step. `PROFILE=0` skips cycle tracing for listening only.

The report sums elapsed listener time, VBlank audio work and Timer 1 service. It can count an IRQ inside the listener twice and excludes initial IRQ entry latency. The sampled singer kept at least four samples queued across 3,412 nonterminal refills on mGBA. These measurements cover the recorded inputs. Check real hardware before relying on the margin. The earlier trial had two late updates during the [backward-vault detour](testing.md#last-copy-on-mgba-0105). The current shop replay covers that route on release and holdout ROMs.

### Runtime ownership

[The trial build](../trials/radio/Makefile) inserts a listener after simulation and a tick in the VBlank handler. It keeps the product's simulation, render and publication order. It builds private entry, video and shelf sources under `build/audio/`.

| Owner | Responsibility |
| --- | --- |
| [Gameplay listener](../trials/radio/Cues.hpp) | Publish one aligned command per update. Bits 0–3 carry radio gain, 4–5 carry foot and echo flags, 7 requests silence, 8–15 identify one event and 16–31 carry the tic or audition serial. |
| [VBlank player](../trials/radio/Player.hpp) | Advance music every refresh, consume changed commands and move gain one step toward its target every eight refreshes. Pause silences playback. Resume restarts the arrangement. |
| [Voice and effects](../trials/radio/vox/Parts.hpp) | Use the wave channel for the vocal, two pulse channels for accompaniment and noise for consonants and transients. A single sampled voice handles percussion, speech and effects. Higher priority interrupts lower priority. |
| Direct Sound B | Timer 0 clocks signed PCM at 96 samples per refresh, or 48 for drums. Cascaded Timer 1 requests service every 24 samples. Prime 28 bytes and refill 24 at a time, with a final 20-byte write. Timer 3 measures the player tick. |
| [Video](gba.md) | Keep all four HBlank DMA streams. The earlier GBT experiment could borrow DMA2 on uniform lighting pages. Current lighting can change blend registers across a quiet room, so radio distance alone cannot authorize that handoff. |

A nearby radio changes the arrangement in stages. Gain 3 introduces the lead, 8 switches the backing, and 12 enables percussion and the vocal after the intro. Place a source away from costly camera transitions and profile the route in both directions. The trial deliberately forces full gain during inspection.

### Authoring and integration

Edit [score.py](../trials/radio/score.py) for the 256 four-byte rows and instrument definitions. Edit [vox/bank.py](../trials/radio/vox/bank.py) for the vocal sequence, drum lengths and weapon sounds. The compiler emits `bank.hpp` under the variant's build directory. It precomputes pitch, waveforms and PCM offline. Keep hits aligned to the FIFO refill schedule and check both the memory delta and the worst pair after editing.

The checked-in [waveforms](../trials/radio/vox/sunny.json) and [guard clips](../trials/radio/vox/guards.pcm) are sufficient to rebuild without credentials, raw takes or a game install. See [phoneme extraction](../trials/radio/vox/README.md#turning-speech-into-tracker-instruments) for the optional recording workflow.
