#!/bin/sh
# Optionally pass a previous trial's build directory to compare both treatments.
set -eu
out=build/wall-detail
old=$out
source=before
label='PRODUCTION'
name=comparison
if [ "$#" -gt 0 ]; then
    old=$1
    source=after
    label='PREVIOUS TRIAL'
    name=shelves
    python3 trials/wall-detail/motion.py "$old" "$out"
fi
font=$(fc-match -f '%{file}' 'Noto Sans:bold')
style="fontfile=$font:fontsize=24:y=16"
labels="pad=iw+24:ih+68:12:56:color=0x101520,drawtext=$style:x=28:fontcolor=white:text='$label',drawtext=$style:x=w/2+16:fontcolor=0x59ebef:text='REVISED TRIAL'"
ffmpeg -loglevel error -y \
    -framerate 29.86 -start_number 1 -i "$old/free/$source/%d.png" \
    -framerate 29.86 -start_number 1 -i "$out/free/after/%d.png" \
    -framerate 29.86 -start_number 1 -i "$old/handicam/$source/%d.png" \
    -framerate 29.86 -start_number 1 -i "$out/handicam/after/%d.png" \
    -filter_complex "[0:v][1:v]hstack[a];[2:v][3:v]hstack[b];[a][b]concat=n=2:v=1:a=0,scale=1440:480:flags=neighbor,$labels" \
    -frames:v 682 -c:v libx264 -preset fast -crf 12 -pix_fmt yuv420p -movflags +faststart "$out/$name.mp4"
ffmpeg -loglevel error -y -i "$old/free/$source/30.png" -i "$out/free/after/30.png" \
    -i "$old/free/$source/111.png" -i "$out/free/after/111.png" \
    -i "$old/free/$source/206.png" -i "$out/free/after/206.png" \
    -filter_complex "[0:v][1:v]hstack[a];[2:v][3:v]hstack[b];[4:v][5:v]hstack[c];[a][b][c]vstack=inputs=3,scale=960:960:flags=neighbor,$labels" \
    -frames:v 1 "$out/$name.png"
