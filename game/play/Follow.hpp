#pragma once
#include "Player.hpp"

namespace play {
struct ViewPreset {
    int distance, shoulder, eye, pitch, fov;
    int gain, lagX, lagZ;
};
struct FollowConfig {
    ViewPreset normal{1536,608,1152,-2731,angle60.raw(),6,112,144};
    ViewPreset aim{832,400,1192,-1459,angle60.raw()-1456,14,32,32};
    int minimum = 768, margin = 64, targetHeight = 768;
    int lagY = 128, gainY = 6;
#ifdef WALL_DETAIL
    int focusOffsetZ = 0;
#endif
};
struct Follow {
    int x{}, y{}, z{}, vx{}, vy{}, vz{};
    // False leaves the previous view intact if no clear trailing eye fits.
    bool update(World&, const Player&, const Movement&, const FollowConfig&, bool snap = false);
};
} // namespace play
