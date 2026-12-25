#!/usr/bin/env bash
# Same four bars in the two current builds, with the same level and timing.
set -euo pipefail
cd build/audio
for bank in speech sunny; do
    ffmpeg -v error -y -ss 27.04 -i "$bank/Pearl-FM.wav" -t 17.14 \
        -af 'afade=t=in:st=0:d=0.04,afade=t=out:st=16.98:d=0.15' "$bank/Chorus.wav"
done
ffmpeg -v error -y -t 8.572 -i speech/Chorus.wav -t 8.572 -i sunny/Chorus.wav \
    -filter_complex '[0:a]afade=t=out:st=8.50:d=0.07[a];[1:a]afade=t=out:st=8.50:d=0.07[b];[a][b]concat=n=2:v=0:a=1' \
    sunny/Compare.wav
label="drawbox=x=480:y=640:w=480:h=45:color=0x101221:t=fill,drawtext=font='Source Code Pro':fontcolor=0x5ff5ec:fontsize=19:x=w-tw-30:y=655"
ffmpeg -v error -y -ss 27.04 -i speech/Showcase.mp4 -ss 27.04 -i sunny/Showcase.mp4 \
    -i sunny/Compare.wav -filter_complex \
    "[0:v]trim=end_frame=256,setpts=PTS-STARTPTS,$label:text='A   /   SYNTHESIZED VOWELS'[a];[1:v]trim=end_frame=256,setpts=PTS-STARTPTS,$label:text='B   /   MANDARIN SAMPLES'[b];[a][b]concat=n=2:v=1:a=0[out]" \
    -map '[out]' -map 2:a -r 16777216/561792 -c:v libx264 -threads 4 -preset fast \
    -crf 16 -pix_fmt yuv420p -c:a aac -b:a 192k -movflags +faststart sunny/Compare.mp4
