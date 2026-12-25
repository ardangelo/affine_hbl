#!/usr/bin/env bash
set -euo pipefail
out=build/audio/radio
lib="$out/mgba"
if [[ ${VOX:-0} == 1 ]]; then out=build/audio/vox; fi
if [[ ${VOX:-0} == 2 ]]; then out=build/audio/speech; fi
if [[ ${VOX:-0} == 3 ]]; then out=build/audio/sunny; fi
mgba=${MGBA_SRC:-../mgba}
if ! test -f "$lib/libmgba.so"; then
    cmake -S "$mgba" -B "$lib" -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_BUILD_TYPE=Release -DBUILD_QT=OFF -DBUILD_SDL=OFF -DUSE_FFMPEG=OFF -DUSE_SQLITE3=OFF -DUSE_ELF=OFF -DUSE_LUA=OFF -DBUILD_SHARED=ON -DM_CORE_GB=OFF -DBUILD_STATIC=OFF -DENABLE_SCRIPTING=OFF
    cmake --build "$lib" -j6 --target mgba
fi
gcc -O2 -DUSE_DEBUGGERS -DM_CORE_GBA -I"$mgba/include" -I"$lib/include" trials/radio/capture.c -L"$lib" -Wl,-rpath,"$PWD/$lib" -lmgba -o "$out/capture"
addr() { arm-none-eabi-nm "$out/main.elf" | awk -v name="$1" '$3==name {print $1}'; }
profile=()
if [[ ${PROFILE:-1} == 1 ]]; then
    # The two indirect calls after Simulate are listen and Render.
    arm-none-eabi-objdump -dC --disassemble=main "$out/main.elf" > "$out/main.asm"
    begin=$(awk '/bl[[:space:]].*<Game::Simulate\(\)>/{getline; sub(/:/,"",$1);print $1}' "$out/main.asm")
    end=$(awk '/bl[[:space:]].*<Game::Simulate\(\)>/{active=1; next}
        active && /bl[[:space:]]/ {
            if (/FlipAffineBuffer/) { if (calls==2) print last; exit }
            ++calls; sub(/:/,"",$1); last=$1
        }' "$out/main.asm")
    [[ -n "$begin" && -n "$end" ]] || { echo "Check listener boundaries in $out/main.asm"; exit 1; }
    profile=("$(addr _ZN5pearl6refillEv)" "$(addr _ZN5pearl4tickEv)" "$begin" "$end" "$(addr _ZN5pearl5voiceE)")
fi
capture() {
    "$out/capture" "$out/main.gba" "$(addr radioInfo)" "$(addr radioCommand)" \
        "$out/$2.raw" "$out/$2-frames.raw" "${profile[@]}" < "trials/radio/$1.txt" > "$out/$2.txt"
}
capture combat Combat
capture route Pearl-FM
if [[ "$out" != build/audio/radio ]]; then
    capture vox/test Soundcheck
    ffmpeg -loglevel error -y -f s16le -ar 32768 -ac 2 -i "$out/Soundcheck.raw" \
        -af "volume=2,afade=t=out:st=11.45:d=0.45" -ar 44100 "$out/Soundcheck.wav"
fi
encode() {
    ffmpeg -loglevel error -y -f s16le -ar 32768 -ac 2 -i "$out/$1.raw" \
        -af "volume=2,afade=t=out:st=$2:d=$3" -ar 44100 "$out/$1.wav"
    ffmpeg -loglevel error -y -f rawvideo -pixel_format rgba -video_size 240x160 \
        -framerate 16777216/561792 -i "$out/$1-frames.raw" -i "$out/$1.wav" \
        -vf scale=960:640:flags=neighbor -c:v libx264 -threads 4 -crf 16 -preset fast \
        -pix_fmt yuv420p -c:a aac -b:a 160k -shortest -movflags +faststart "$out/$1.mp4"
}
encode Combat 14 0.85
encode Pearl-FM 54 1.25
if [[ "$out" != build/audio/radio ]]; then
    ffmpeg -loglevel error -y -ss 27.04 -i "$out/Pearl-FM.wav" -t 17.14 \
        -af 'afade=t=in:st=0:d=0.04,afade=t=out:st=16.98:d=0.15' "$out/Chorus.wav"
fi
python3 -m trials.radio.report
