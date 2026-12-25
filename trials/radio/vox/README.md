# Pearl FM with vocals

Local outputs after [building and capturing](#build-and-verify) the variants

[Compare the same four bars](../../../build/audio/sunny/Compare.mp4) · [Watch the whole route](../../../build/audio/sunny/Showcase.mp4) · [Play the sampled singer](../../../build/audio/sunny/main.gba)

**Start with VOX=3.** ElevenLabs Sunny provides the spoken Mandarin sounds. The GBA plays a sequence of small waveforms cut from those sounds, with the original tracker providing the melody and timing. The comparison starts with the [synthesized singer](../../../build/audio/speech/main.gba) and switches to the [sampled singer](../../../build/audio/sunny/main.gba) at 8.57 seconds. Both play identical backing parts and use the same HuoHuo guard clips. A third [all-synth voice option](../../../build/audio/vox/main.gba) uses the wave channel for the guards too.

The reel uses three actual mGBA runs. It starts with a Free Run walk, then the title sound test at 55 seconds and a seven-shot clear at 67 seconds. The caption strip below the game is added to the recording. Headphones make the direction of the bullet passes easier to hear.

## Controls

| At the title | Sound |
|---|---|
| Left, Up, Right | Pistol, rifle, shotgun. The last choice also selects the player gun sound in combat. |
| Hold L with a weapon direction | Same report with a delayed outdoor echo |
| Down | Crack over cover with a left-to-right pass |
| A, R + A | 站住！ (Stop!) and 快来！ (Hurry over!) |
| Start | Free Run. Hold Up through both turns to the radio. B + Down turns around. |
| R + Start | Combat. Default player sound is the pistol. |
| Select + Start | Inspection with the full arrangement for performance testing |

Doorway is an indoor map. The outdoor tail is an audition preset. Neither the acoustic setting nor the weapon selection changes the encounter rules. In combat a blocked incoming shot cues the pass. The direction is scripted and the code does not infer a trajectory. Guard calls follow the opening encounter and the second guard's shot countdown. Foot contacts alternate two samples using stride parity. Landing, reload, damage, cover and gunfire take precedence. Only one sampled sound plays at once, so loud hits can interrupt a call or drum. The flyby uses hardware stereo routing, with a noise transient audible in both channels.

## Voice and effects tools

[bank.py](bank.py) compiles an original eight-bar Mandarin refrain. Each token specifies a pinyin syllable, note and duration in sixteenths. The melody approaches at 9.9 seconds, the singer enters around 14.2 seconds and the first complete refrain starts at 27.1 seconds.

> 你和我，跳呀跳。霓虹闪呀闪。
> 你和我，摇呀摇。一起到天亮。

The result is a stylized chip voice. Some syllables are ambiguous without the lyrics. This is a small phonetic inventory for one song, with melody governing pitch. It has no general text parser or lexical tone engine.

### Turning speech into tracker instruments

[extract.py](extract.py) uses voiced landmarks from one 12.8-second ElevenLabs Sunny take of 你、和、我、跳、呀、红、闪、摇、一、起、到、天、亮. The inventory reuses ni for 你 and 霓. The extractor estimates the local pitch, averages adjacent cycles by phase and samples the spectral envelope for the requested register. Several syllables have two registers to keep vowels recognizable after transposition. It saves 32-point, four-bit loops in [sunny.json](sunny.json). The ROM only stores the 96 selected loops, 1,536 bytes in total. Another 1,536 bytes hold 512 tracker steps. Each step lasts two display refreshes and selects a loop, pitch and level or a noise attack. Pitch slides and vibrato change the note while the loop sequence moves through the syllable. The pulses play bass and accompaniment. Noise provides the unvoiced consonants. One PCM voice remains available for effects.

The compiled bank is self-contained. Raw takes stay outside Git. With the original 12.8-second take available locally, run the following from the project root with NumPy and ffmpeg to re-extract the Sunny loops. A new recording needs new time marks. To add another phonetic unit, add its marks and registers in the extractor, then its pronunciation and notes in the bank compiler.

```sh
python3 trials/radio/vox/extract.py build/audio/vox/sunny0.mp3
```

[guards.pcm](guards.pcm) holds two short ElevenLabs HuoHuo guard calls, trimmed and resampled by [pack.py](pack.py). They account for 4,032 of the 13,536 PCM bytes in the sampled singer build. No online service or credential is needed for the build. The gun sounds have different noise, pitch and decay models with short reflections. The outdoor preset adds an echo after 19 refreshes.

## Fitting the updated engine

The [silent control](../../../tests/baseline/shop.json) uses 236,600 EWRAM bytes and 27,280 IWRAM bytes. The trial links the same HUD object as the control. The [shared changes](../../../docs/gba.md#shop-columns) freed 828 bytes of IWRAM relative to `aecb247`. Moving just the banners saved 288 bytes.

- [Cues.hpp](../Cues.hpp) runs the gameplay listener in IWRAM. The title sound test remains in EWRAM. The listener's highest measured combat cost dropped from 587 to 318 cycles. The title test's worst pair rose from 3,571 to 3,662 cycles, including the extra call. Both figures use the full two-refresh window for the title test.
- [Player.cpp](../Player.cpp) compiles separately in Thumb mode. The main update, VBlank tick, sample startup, stop and refill are in IWRAM. Refill uses ARM instructions. Row and syllable decoding run in EWRAM. [audit.py](../audit.py) checks these placements in addition to the engine audit.
- A half-rate kick, clap and rim save 576 PCM bytes on the spoken builds and halve drum service frequency. Speech, weapons and other samples retain 96 samples per refresh. All four video DMA channels stay assigned to video.

## Measured budget

Figures include diagnostics and shelf art. Each cost is the maximum observed sum across two successive refreshes, using the [capture method](../README.md) on mGBA 0.10.5.

| Build | VOX=3 sampled singer | VOX=2 synth singer | VOX=1 synth singer and guards |
|---|---:|---:|---:|
| Added EWRAM | 24,236 | 23,132 | 22,540 |
| Left of 24,576 | 340 | 1,444 | 2,036 |
| Added peak IWRAM | 1,088 | 1,088 | 1,112 |
| Left of 1,152 | 64 | 64 | 40 |
| Total IWRAM free | 304 | 304 | 280 |
| Radio cycles | 3,593 | 3,593 | 3,669 |
| Combat cycles | 3,678 | 3,678 | 3,699 |
| Sound test cycles | 3,662 | 3,662 | 3,683 |

The sampled singer's total EWRAM is 260,836 bytes, leaving 1,308 free overall. Peak IWRAM is 28,368 bytes. The highest recorded pair used 0.655% of 561,792 cycles. The 4,000-cycle limit has 322 cycles to spare on this capture. It does not guarantee a worst case. Test on hardware before relying on this margin.

Each build sustained 29.86 FPS on all five pacing routes, with 20,884 two-refresh stress intervals and 3,695 gameplay intervals per camera. The sampled singer passed 64 additional offsets on path 56. All 3,412 nonterminal refills across its three captures had at least four samples queued. Two of 52 screenshots per camera differed from the silent control inside the stockroom radio rectangle.

## Build and verify

Use the [trial prerequisites](../README.md). Set VOX to 3, 2 or 1 in the shell for all steps. Unset it to rebuild the instrumental. The captioned reel also needs Pillow, fontconfig, Noto Sans CJK SC and Source Code Pro.

```sh
export VOX=3
make -j6 -f trials/radio/Makefile
python3 -m trials.radio.check
python3 -m trials.radio.phase
MGBA_SRC=/path/to/mgba bash trials/radio/preview.sh
python3 -m trials.radio.vox.reel
```

Outputs are under build/audio/sunny, build/audio/speech or build/audio/vox. After making both VOX=2 and VOX=3 reels, run `bash trials/radio/vox/compare.sh` to assemble the labeled comparison. [report.py](../report.py) checks event counts, stereo pass direction, levels, queue depth and timing.
