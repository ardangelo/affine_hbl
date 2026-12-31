#pragma once
#include "game/level/Level.hpp"

#ifdef SHOP_ELBOW
namespace turns::elbow {
// Both local floor regions use the same centred Q8 translation.
// Chart origin is at (43,44) metres. P09 joins them without a warp.
constexpr int eastAt(int m) { return (m-43)*640; }
constexpr int northAt(int m) { return (44-m)*640; }
constexpr int p07=eastAt(51),p09=eastAt(64),p10=eastAt(90);
constexpr int rearEdge=eastAt(16),exitEdge=eastAt(94)-128;
constexpr int p08=northAt(52),p11=northAt(93),p12=eastAt(19);
using level::cameraPath::stairStart;
using level::cameraPath::treadRun;
using level::cameraPath::treadRise;
constexpr int landing=stairStart+5*treadRun;
constexpr int treadAt(int z) {
    if (z<stairStart) return 0;
    if (z>=landing) return 5;
    // Centre the five noses inside the 1.5 metre flight.
    int n=0;
    while (n<5 && z>=stairStart+treadRun/2+n*treadRun) ++n;
    return n;
}
constexpr int groundAt(int z) { return level::openings[1].bottom+treadAt(z)*treadRise; }
}
#endif
