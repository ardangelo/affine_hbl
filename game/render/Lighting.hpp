#pragma once

#include <cstdint>
#include "game/generated/profile.gen.hpp"

namespace lighting {
// All receivers use forward camera depth in world units. The far floor is
// expressed in sixteenths of each sector’s authored brightness.
constexpr unsigned fadeDistance = generated::profile::fadeDistance;
constexpr unsigned farSixteenths = generated::profile::farSixteenths;
constexpr unsigned nearBoost = generated::profile::nearBoost;
constexpr unsigned lavaBoost = generated::profile::horizontalBoost;
static_assert(fadeDistance > 0 && (fadeDistance & (fadeDistance - 1)) == 0);
static_assert(farSixteenths <= 16);
constexpr unsigned farDepthQ8 = fadeDistance << 8;
constexpr unsigned peak(unsigned sector) {
    return sector + nearBoost < 31 ? sector + nearBoost : 31;
}
constexpr unsigned level(unsigned sector, unsigned depthQ8, bool lava = false) {
    const unsigned depth = depthQ8 < farDepthQ8 ? depthQ8 : farDepthQ8;
    // One linear ramp from the lit foreground to the sector's far value.
    const unsigned start = peak(sector) * 16;
    const unsigned loss = start - sector * farSixteenths;
    const unsigned value = (start * farDepthQ8 - depth * loss + 8 * farDepthQ8)
                           / (16 * farDepthQ8) + (lava ? lavaBoost : 0);
    return value < 31 ? value : 31;
}
// A prelit BG3 view uses the static part of the BG palette. Exclude it
// from per-row palette selection and the hardware brightness residual.
constexpr uint8_t vistaGroup = 2;
}
