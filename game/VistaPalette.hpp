#pragma once

#include "Lighting.hpp"
#include "generated/demo_assets.gen.hpp"
#include "generated/doorway_map.gen.hpp"

// All four rooms share one 15-color ramp. Banks 1..4 are prelit portal
// walls, 5..8 and 9..12 are near walls and flats. Banks 13..14 are the
// prelit C and D flats seen through a software portal.
constexpr uint16_t backgroundColor(unsigned index) {
    using namespace generated;
    const unsigned bank = index >> 4;
    if (!bank || bank == 15 || !(index & 15)) return 0;
    const unsigned room = bank >= 13 ? bank - 11 : (bank - 1) & 3;
    const auto depth = bank < 5 || bank >= 13 ? lighting::farDepthQ8 : 0;
    const auto level = lighting::level(doorway::sectors[room].lightLevel, depth, bank >= 9);
    const unsigned rgb = assets::palette[index & 15];
    const auto shade = [=](unsigned v) { return ((v & 31) * level + 15) / 31; };
    return shade(rgb) | (shade(rgb >> 5) << 5) | (shade(rgb >> 10) << 10);
}
