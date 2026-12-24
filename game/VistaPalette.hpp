#pragma once

#include "Lighting.hpp"
#include "generated/demo_assets.gen.hpp"
#include "generated/doorway_map.gen.hpp"

// Software portal views are beyond the falloff range. Their pixels retain the
// source sector in the high nibble and the material index in the low.
constexpr uint16_t backgroundColor(unsigned index) {
    using namespace generated;
    const unsigned bank = index >> 4, material = index & 15;
    if (!bank || bank > doorway::map.sectors.count ||
        !material || material > assets::paletteColorCount)
        return assets::palette[index];
    const auto light = lighting::level(doorway::sectors[bank - 1].lightLevel,
                                       lighting::farDepthQ8, material <= assets::lightingGroupCounts[0]);
    return assets::shadePalette[light * assets::paletteColorCount + material - 1];
}
