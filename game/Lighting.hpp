#pragma once

#include <cstdint>

namespace lighting {
// All receivers use forward camera depth in world units. The far floor is
// expressed in sixteenths of each sector’s authored brightness.
constexpr unsigned fadeDistance = 16;
constexpr unsigned farSixteenths = 10;
static_assert(fadeDistance > 0 && (fadeDistance & (fadeDistance - 1)) == 0);
static_assert(farSixteenths <= 16);
constexpr unsigned farDepthQ8 = fadeDistance << 8;
constexpr unsigned level(unsigned sector, unsigned depthQ8) {
    const unsigned depth = depthQ8 < farDepthQ8 ? depthQ8 : farDepthQ8;
    const unsigned factor = 16 * farDepthQ8 - (16 - farSixteenths) * depth;
    return (sector * factor + 8 * farDepthQ8) / (16 * farDepthQ8);
}
constexpr unsigned objBank(unsigned light) {
    return light < 2 ? 1 : light >> 1;
}
// A prelit BG3 view uses the static part of the BG palette. Exclude it
// from per-row palette selection and the hardware brightness residual.
constexpr uint8_t vistaGroup = 2;
}
