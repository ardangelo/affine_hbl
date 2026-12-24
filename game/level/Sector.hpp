#pragma once

#include "game/level/Map.hpp"

bsp::SectorId locateSector(const bsp::MapData&, MapCoord y, MapCoord z);

inline uint16_t stackHash(const bsp::MapData& map, bsp::SectorId id) {
    if (id >= map.sectors.count) return 0;
    const auto& sector = map.sectors[id];
    uint16_t hash = 0x811c;
    for (uint8_t i = 0; i < sector.stackCount; ++i)
        hash = uint16_t((hash ^ map.layerStacks[sector.stackOffset + i]) * 257u);
    return hash;
}
