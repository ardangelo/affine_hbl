#pragma once
#include "game/level/Level.hpp"

#ifdef SHOP_ELBOW
namespace turns::elbow {
// Shared route-space height in Q8. The compiler verifies that the Q16
// product rounds into the room at every sample of a continuous descent.
// A flight has one-unit treads, with risers centered on each interval.
constexpr int groundAt(int z) {
    int y = level::cameraPath::grades[0].y0;
    for (const auto& g : level::cameraPath::grades) {
        if (z <= g.z0) return y;
        if (z < g.z1) {
            const int dz = z - g.z0;
            const int drop = g.steps ? ((dz + 128) >> 8) * 64 : (dz * g.dropQ16) >> 16;
            return y - drop;
        }
        y = g.y1;
    }
    return y;
}
}
#endif
