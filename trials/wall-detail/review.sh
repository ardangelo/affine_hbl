#!/bin/sh
# Matching mGBA captures. Enlarge by integer factors with nearest sampling.
set -eu
cd build/wall-detail
font=$(fc-match -f '%{file}' 'Noto Sans:bold')
style="fontfile=$font:fontsize=24:y=16"
labels="pad=iw+24:ih+68:12:56:color=0x101520,drawtext=$style:x=28:fontcolor=white:text='BEFORE    96 × 64',drawtext=$style:x=w/2+16:fontcolor=0x59ebef:text='TRIAL    384 × 128'"
ffmpeg -loglevel error -y \
    -framerate 29.86 -start_number 1 -i free/before/%d.png \
    -framerate 29.86 -start_number 1 -i free/after/%d.png \
    -framerate 29.86 -start_number 1 -i handicam/before/%d.png \
    -framerate 29.86 -start_number 1 -i handicam/after/%d.png \
    -filter_complex "[0:v][1:v]hstack[a];[2:v][3:v]hstack[b];[a][b]concat=n=2:v=1:a=0,scale=1440:480:flags=neighbor,$labels" \
    -frames:v 682 -c:v libx264 -preset fast -crf 12 -pix_fmt yuv420p -movflags +faststart comparison.mp4
ffmpeg -loglevel error -y -i free/before/206.png -i free/after/206.png \
    -i free/before/124.png -i free/after/124.png \
    -i handicam/before/282.png -i handicam/after/282.png \
    -filter_complex "[0:v][1:v]hstack[a];[2:v][3:v]hstack[b];[4:v][5:v]hstack[c];[a][b][c]vstack=inputs=3,scale=960:960:flags=neighbor,$labels" \
    -frames:v 1 comparison.png
