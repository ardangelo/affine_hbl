#pragma once

#include "Lighting.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "game/generated/doorway_map.gen.hpp"

// All four rooms share one 15-color ramp. The same table supplies
// the three live gate banks on GBA and in the software compositor.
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
    using namespace generated;
    const unsigned bank = index >> 4;
    if (!bank || !(index & 15)) return 0;
    if (bank == 1 || bank == 15)
        return shadeIndex(index, lighting::peak(doorway::sectors[bank == 15].lightLevel));
    const unsigned room = bank >= 13 ? bank - 11 : (bank - 1) & 3;
    const auto depth = bank < 5 || bank >= 13 ? lighting::farDepthQ8 : 0;
    const auto level = lighting::level(doorway::sectors[room].lightLevel, depth, bank >= 9);
    return shadeIndex(index, level);
}
