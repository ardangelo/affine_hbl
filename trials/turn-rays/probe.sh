#!/usr/bin/env bash
set -euo pipefail
mkdir -p obj
cat game/core.sources <(printf "game/render/SoftwareRenderer.cpp\nsystem/Hud.cpp\nprobe.cpp\n")|grep -v 'Corner.cpp'|xargs -P8 -I@ bash -c 'out=obj/$(basename @).o; g++ -std=c++17 -O2 -I. -DSHOP_GAME -c @ -o "$out"'
g++ obj/*.o -o probe
./probe >raw
./probe hand >hand.raw
g++ -std=c++17 -O2 -I. -DSHOP_GAME -DTURN_DYNAMIC_RAYS -c game/render/Turn.iwram.cpp -o alt.o
g++ $(ls obj/*.o|grep -v Turn.iwram) alt.o -o live
./live |cmp raw
./live hand |cmp hand.raw
