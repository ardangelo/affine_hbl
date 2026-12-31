# Caught Brady upper parts

Use the [aligned stereo separation](separate.py) first. From the repository root run `python3 -m tools.audio.transcribe.parts` with NumPy, SciPy and SoundFile. [parts.py](parts.py) contains the phrase readings. It writes the five non-bass charts and the combined melodic bank to `audio/`. The release build reads those files offline.

The cue groups into two-bar gestures in 3/4, beginning around 0.18 seconds at 115 quarter notes per minute. Count the first low pluck as beat one. The melody often enters on beat two. The source has the following changes.

| Bars | Time | Reading |
|---|---|---|
| 1–8 | 0:00.18 | Low plucks answered by a breathy melody around B♭4. The second ending descends to a long, wavering G♭4. |
| 9–16 | 0:12.70 | A brighter bowed sound shadows the phrase. The ending climbs, with a tight ornament near 0:21.87, then settles on E♭5. |
| 17–24 | 0:25.22 | Soprano over isolated plucked attacks. Preserve the repeated syllables on B♭4. A high answer enters around 0:36.18. |
| 25–32 | 0:37.75 | Low drums and held high strings enter. The reply across the vocal rest near 0:49 descends through D♭5. |
| 33–40 | 0:50.27 | Drum replies become denser and the voice rises to the held E♭5. The pitched release precedes the recording's ambience tail. |

## Review and limitations

The mix, the isolated upper instruments, the singer and the drum stem were auditioned separately. The draft oscillator guide was heard in five overlapping sections, then checked against the source across the vocal entrance and the two drum phrases. The separation sometimes sends the flute to the vocal stem. The lead therefore uses the original mix before the singing, then the measured vocal stem. Around 0:21.87 the separated backing emphasizes D♭5, but the mix and separated melodic overtones show the higher moving ornament around G5. The chart follows the lower strand into E♭5 so the flute stays connected. The initial vocal slides near 0:28.5 and 0:31.7 have approximate starting pitches. Roughly pitched drum strikes use GM substitutions. Similar plucks and upper doubles can be difficult to distinguish, especially after 0:37.75. These are playable reductions.

The two pulse channels carry the low line and shared pluck/upper-string part. The wave channel prioritizes the voice when lines overlap. Within each lead or vocal event, the compiler follows a pitch contour. The flute uses two cycles. The singer uses 54 cycles clustered from measured harmonic strengths. These preserve changing vowel color, pitch ornaments and some vibrato. The syllables have limited intelligibility. No external singer or soundbank is used.

The chart checks covered bounds and monophonic releases. A second extraction produced an identical bank. Each of the 797 contour steps stayed within 1.5 semitones of its scored anchor, including intentional slides. All 80 instrumental and sung attacks survived score compilation, with at most three commands per refresh in the reviewed arrangement.
