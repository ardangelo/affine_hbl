# Audio on GBA

The default Last Copy cartridge plays **Menu** at the title, **L01** during the approach, **Radio** near the shelf and **Caught Brady** upon arrival at P11. The [audio inputs](../audio/README.md) build offline. Longplay, SDL, the browser mirrors and the timing controls remain silent.

## Hear it

Build with `make cartridge` and use stereo output in mGBA. Tap **Select** at the title for Caught Brady, tap again for L01 and once more to return to Menu. Start still begins the game. Hold Select and press Start for the centered station.

In the second shop, the shelf radio fades into range and takes over the four hardware music channels. The quieter [L01 soundscape](../audio/L01.md) pauses until the radio fades out. The station clock continues whenever it is out of earshot. Ambient PSG level is 1/8 and Caught Brady is centered at 5/8. Pause mutes playback and resume restarts the cue. The ambient texture can use one spare sampled voice. Two simultaneous gameplay sounds take priority.

| Start combination | Encounter |
| --- | --- |
| Start | Play or reset |
| B + Start | Start with patrolling guards |
| Select + Start | Inspection with the station centered |

At the title, **Left**, **Up** and **Right** audition the pistol, rifle and shotgun. During play, tap Select to cycle weapons and B + Select to pause. The listener selects the sound of the equipped gun only on an accepted shot. Hold **L** with a selection for an echo. **A** and **R + A** audition the two guard calls. **Down** plays a stereo pass.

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

The cartridge keeps the VBlank tick, voice selection and FIFO refill in IWRAM. The tick includes the score update. The listener, phrase decoder, effect dispatcher and FIFO priming routine run from ROM. When playback starts, priming queues 28 silent samples per ear before the first voice is assigned. The first refill interrupt arrives after 26 sample clocks. Score loops rewind without resetting the hardware or interrupting active effects.

With the mGBA 0.10.5 sources available in `../mgba` or `MGBA_SRC`, run `python3 -m tools.audio.profile menu radio caught l01 walk combat pause p11`. Omit the route names for the full suite. Inspect the stereo WAVs and JSON under `build/audio/release/`. The L01 check compares the opening waveform across the 13,440-refresh repeat and checks every texture trigger across the repeat. The P11 check follows the [release route](../tests/routes/shop/early.json) through station handoffs and arrival.

The release stepper measures tick entry through return, listener time and FIFO service externally. The cartridge leaves the two historical timer fields of `radioInfo` reserved. The 37-route suite includes the return sprint in `shopback` and two 1,920-shot replays. Check the busiest pair of refreshes against the audio allowance after changes to effects, playback or score data.

The stepper sums the listener, VBlank player and refill service time. It can count an interrupt inside the listener twice and omits initial interrupt entry latency. The measurements cover the recorded routes. Hardware timing remains unverified.
