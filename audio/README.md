# Last Copy audio sources

The GBA cartridge includes audio. Longplay and the desktop and browser mirrors remain silent. See the [audio guide](../docs/audio.md) for playback and profiling.

The Menu and Radio charts come from the supplied recordings. Each JSON row holds onset and duration in seconds, MIDI note and velocity. The lead, backing, harmony, drums and bass charts drive the score compiler. The vocal charts document the notes used to prepare the syllable sequences and packed waveforms in `singer.json`. The two guard calls in `guards.pcm` are signed mono samples at 96 samples per GBA refresh, split after 22 refreshes.

The [bank builder](../tools/audio/bank.py) uses only these inputs and the Python standard library. The Makefile writes its output under the selected build directory. No stems, credentials or network access are needed. The [shelf generator](../tools/audio/shelf.py) builds the radio panel and its distant view from the shop textures and generated palette.

## Hybrid Foley

[foley.json](foley.json) contains the finished Foley C coefficients for eight footstep variants and the pistol, rifle and shotgun. The normal build uses these directly. [The source manifest](foley/sources.json) identifies the eleven selected ElevenLabs SFX v3 takes. The mono 44.1 kHz WAVs are decodes of the original stereo MP3s. The [offline renderer](../tools/audio/foley.py) adds contact resonances, mechanical action and short room reflections before packing the sounds for GBA playback.

To check the coefficients, run `python3 -m tools.audio.foley --check` from the repository root with NumPy, SciPy and SoundFile installed. Omit `--check` to regenerate them after editing the sources or synthesis settings. The reference render used NumPy 2.4.6, SciPy 1.17.1 and SoundFile 0.14.0. Run the [audio checks](../docs/testing.md#audio-budget-checks) after rebuilding.
