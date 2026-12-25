#!/bin/sh
# Compose matching mGBA captures without resampling the game pixels.
set -eu
cd build/runner64/handicam
font=$(fc-match -f '%{file}' 'Noto Sans:bold')
style="fontfile=$font:fontsize=24:y=16"
layout="[0:v][1:v]hstack,scale=1440:480:flags=neighbor,pad=iw+24:ih+68:12:56:color=0x101520,drawtext=$style:x=30:fontcolor=white:text='BEFORE    32 × 32',drawtext=$style:x=750:fontcolor=0x59ebef:text='TRIAL    64 × 64'"
ffmpeg -loglevel error -y -framerate 29.86 -start_number 1 -i before/%d.png \
    -framerate 29.86 -start_number 1 -i after/%d.png -filter_complex "$layout" \
    -frames:v 356 -c:v libx264 -preset fast -crf 12 -pix_fmt yuv420p -movflags +faststart ../combat.mp4
# Two frames enlarged 2x to compare the close and full projections.
ffmpeg -loglevel error -y -i before/64.png -i after/64.png -i before/176.png -i after/176.png \
    -filter_complex "[0:v][1:v]hstack[a];[2:v][3:v]hstack[b];[a][b]vstack,scale=960:640:flags=neighbor,pad=984:704:12:52:color=0x101520,drawtext=$style:x=26:fontcolor=white:text='BEFORE    32 × 32',drawtext=$style:x=506:fontcolor=0x59ebef:text='TRIAL    64 × 64'" \
    -frames:v 1 ../comparison.png
