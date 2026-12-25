#pragma once
#include "system/GBA.hpp"
#include "system/Optimize.hpp"

namespace mode1 {
enum Stamp { Start, Input, Sim, Setup, Planes, Walls, Split, Actors, Palette, Hud, Upload, End, Count };
extern "C" volatile uint16_t published[Count+2];
extern volatile uint16_t sample[Count];
inline void mark(Stamp s) { sample[s]=GBA::timer2Data.read(); }
GBA_COLD_CODE void boundary();
GBA_COLD_CODE void finish(unsigned tick);
}
