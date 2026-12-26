# Last Copy audio sources

The Menu and Radio charts come from the supplied recordings. Each JSON row holds onset and duration in seconds, MIDI note and velocity. The lead, backing, harmony, drums and bass charts drive the score compiler. The vocal charts document the notes used to prepare the syllable sequences and packed waveforms in `singer.json`. The two guard calls in `guards.pcm` are signed mono samples at 96 samples per GBA refresh, split after 22 refreshes.

The [bank builder](../tools/audio/bank.py) uses only these inputs and the Python standard library. The Makefile writes its output under the selected build directory. No stems, credentials or network access are needed. The [shelf generator](../tools/audio/shelf.py) builds the radio panel and its distant view from the shop textures and generated palette.
