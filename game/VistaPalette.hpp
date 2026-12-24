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

// Keep the same shade across the OBJ-to-BG handoff. Actors only address
// indices 1..8 in banks 2..15. Bank zero belongs to the sidewall ramp.
constexpr uint16_t objectColor(unsigned index) {
    using namespace generated::assets;
    const auto bank = index >> 4, entry = index & 15;
    if (bank == lighting::farWallBank && entry)
        return backgroundColor(roomPlanes::paletteSources[entry - 1]);
    if (bank == lighting::slopeBank && entry >= 9 && entry <= 12)
        return backgroundColor(roomPlanes::paletteSources[15 + entry - 9]);
    if (bank == lighting::jambBank && entry >= 9)
        return backgroundColor(roomPlanes::jambPalette + entry - 4);
    return objPalette[index];
}
