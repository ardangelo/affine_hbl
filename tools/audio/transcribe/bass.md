# Caught Brady · low strings

[Score and TAB](../../../build/audio/caught/Caught%20Brady%20-%20EADG%20Bass.pdf) · [Low strings from the recording](../../../build/audio/caught/Caught%20Brady%20-%20Low%20Strings.mp3) · [Bass performance of the chart](../../../build/audio/caught/Caught%20Brady%20-%20Electric%20Bass.mp3)

The supplied 44.1 kHz stereo file decodes to 2,857,736 frames (64.80127 s). The [grid](../../../audio/caught-grid.json) follows the opening pluck at 0.18 s. The attacks around 0.70, 1.22 and 1.75 s establish a 115 BPM quarter note. The recurring figures span six and twelve beats. The later drums and strings group the pulse in threes, so I used 3/4 with 40 bars. The last two seconds carry room decay. The same grid catches the turn at 25.22 s, the low drum entrance at 37.75 s and the final stroke at 61.22 s without a tempo change.

## What the part represents

I could not identify an independent bass guitar in this mix. HTDemucs returned a very quiet bass channel with a peak of 0.0027. The plucked and bowed lower parts are mostly in its other channel. The stereo extraction follows that channel in a 62–249 Hz band, raising the lower edge to 137 Hz over 24–25 s to suppress the coming drum resonances. Some percussion, upper-string partials and room sound remain. The practice MP3 plays a monophonic reading of those voices on a synthesized bass.

| Bars | Time | Reading |
|---|---|---|
| 1–8 | 0:00 | The 156 Hz peak over a faint 78 Hz tone, reinforced at 234 and 311 Hz, supports E-flat 2. On the much lighter replies at bars 3 and 7 the 234 Hz tone predominates, so I used B-flat 3. |
| 9–16 | 0:13 | The call returns. Bar 15 repeats the low E-flat instead of the earlier B-flat reply. |
| 17–24 | 0:25 | Follow the quiet 156 Hz component under the vocal. The upper chords change above it. Lift briefly before the pickup at 34.09 s. |
| 25–32 | 0:38 | Trace G-flat 3 and A-flat 3. The much lower 58, 88 and 97 Hz sounds coincide with the drums and their tails. They stay in the percussion part. |
| 33–40 | 0:50 | The low voice becomes less distinct in the final roll. Bar 39 takes the prominent E-flat at 311 Hz down an octave to meet the clearer 156 Hz resolution in bar 40. |

The register of the E-flat pedal is interpretive, particularly where octave doubles overlap. The [game part](../../../audio/caught-bass.json) and standard E–A–D–G guide use the same pitches. Keep the first finger near fret 11 and use the rest to shift up slightly for the high B-flat.

## Reproduce and check

Use the supplied create-bass-tab environment and run from the repository root. The [separation script](separate.py) documents the model and dependencies. The [bass script](bass.py) adapts the bundled 4/4 clock and engraver in a fresh build folder. It leaves the skill unchanged.

```sh
python3 -m tools.audio.transcribe.separate --model /path/to/955717e8-8726e21a.th
python3 -m tools.audio.transcribe.bass
```

The script writes the chart, private helper copies, proof images and review flags under a new folder in `build/audio/caught/`. It also copies the PDF and MP3s to that directory. The final proof grouped rests by beat and moved cues above high ledger lines. Both pages were inspected. The review tool matched 40 printed positions including ties, 32 independent attacks, decoded lengths, channels and headroom. Both MP3s peaked at 0.85. The guide's loudness envelope correlation with the low-band extraction was 0.624. The extraction contains simultaneous voices and resonances that a single played line omits.
