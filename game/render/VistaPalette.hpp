#pragma once

#include "Lighting.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "game/level/Level.hpp"

// The live gates and the software compositor share one 15-color ramp.
constexpr uint16_t shadeIndex(unsigned index, unsigned level) {
    const unsigned rgb = generated::assets::palette[index & 15];
    const auto shade = [=](unsigned v) { return ((v & 31) * level + 15) / 31; };
    return shade(rgb) | (shade(rgb >> 5) << 5) | (shade(rgb >> 10) << 10);
}
struct GateShades {
    uint16_t colors[32][16]{};
    constexpr GateShades() {
        for (unsigned l = 0; l < 32; ++l)
            for (unsigned c = 1; c < 16; ++c)
                colors[l][c] = shadeIndex(c, l);
    }
};
inline constexpr GateShades gateShades;
constexpr uint16_t backgroundColor(unsigned index) {
    return shadeIndex(index, profile::paletteLevels[index >> 4]);
}
