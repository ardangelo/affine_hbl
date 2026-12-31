# Last Copy audio sources

The GBA cartridge includes audio. Longplay and the desktop and browser mirrors remain silent. See the [audio guide](../docs/audio.md) for playback and profiling.

The Menu and Radio charts come from the supplied recordings. Each JSON row holds onset and duration in seconds, MIDI note and velocity. The lead, backing, harmony, drums and bass charts drive the score compiler. The vocal charts document the notes used to prepare the syllable sequences and packed waveforms in `singer.json`. The two guard calls in `guards.pcm` are signed mono samples at 96 samples per GBA refresh, split after 22 refreshes.

The [bank builder](../tools/audio/bank.py) uses the checked-in audio inputs and the Python standard library. The Makefile writes its output under the selected build directory. No stems, credentials or network access are needed. The [shelf generator](../tools/audio/shelf.py) builds the radio panel and its distant view from the shop textures and generated palette.

## Caught Brady

The six parts follow the supplied recording in 3/4 at 115 BPM. The first beat falls at 0.18 seconds. The 40 bars plus a short release occupy 3,870 refreshes. The [low-string chart and TAB](../tools/audio/transcribe/bass.md) reduce plucked and bowed voices to one playable line. The [other five parts](../tools/audio/transcribe/parts.md) preserve the instrumental lead, soprano, accompaniment, high strings and hand drum separately for rehearsal.

The flute and soprano share the wave channel. `caught-voice.json` contains two flute cycles and 54 vowel cycles. The phrase near 0:22 slides through the ornament on one oscillator. The singer starts at 0:25.25. Vowel color and vibrato survive the reduction better than diction. The pulse channels play the low line and alternate short plucks with upper strings.

The 45 percussion cues use four soft recorded strikes and their shorter rolls in `caught-kit.json`. Their reflections are baked in. A busy effects mixer can mask a strike.

### Recreate the charts and score

For optional reanalysis, supply `music/caught-brady.mp3`, `music/L01.mp3` and the local `music/create-bass-tab` helpers. Use the skill's HTDemucs checkpoint and dependencies, FFmpeg, Poppler, SciPy, SoundFile, Verovio 6, CairoSVG, ReportLab and pypdf. The musical reductions are authored in the scripts. Re-extract the contour bank after changing the lead or soprano.

```sh
python3 -m tools.audio.transcribe.separate --model /path/to/955717e8-8726e21a.th
python3 -m tools.audio.transcribe.bass
python3 -m tools.audio.transcribe.parts
python3 -m tools.audio.transcribe.sheets
python3 -m tools.audio.transcribe.undertint
make cartridge
```

Review `build/audio/caught/Caught Brady.pdf`, the isolated low strings and the bass practice track in the same directory. The stereo stems stay in `build/audio/caught/stems/`. See [L01 analysis and synthesis](L01.md) for the independent generative arrangement.

## Hybrid Foley

[foley.json](foley.json) contains the finished Foley C coefficients for eight footstep variants and the pistol, rifle and shotgun. The normal build uses these directly. [The source manifest](foley/sources.json) identifies the eleven selected ElevenLabs SFX v3 takes. The mono 44.1 kHz WAVs are decodes of the original stereo MP3s. The [offline renderer](../tools/audio/foley.py) adds contact resonances, mechanical action and short room reflections before packing the sounds for GBA playback.

To check the coefficients, run `python3 -m tools.audio.foley --check` from the repository root with NumPy, SciPy and SoundFile installed. Omit `--check` to regenerate them after editing the sources or synthesis settings. The reference render used NumPy 2.4.6, SciPy 1.17.1 and SoundFile 0.14.0. Run the [audio checks](../docs/testing.md#audio-budget-checks) after rebuilding.
