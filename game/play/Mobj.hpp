#pragma once

#include "game/level/Map.hpp"
#include "math/Angle.hpp"

using MobjId = uint8_t;
inline constexpr MobjId InvalidMobjId = 0xff;
inline constexpr uint8_t MaxMobjs = bsp::MaxMapThings;

struct Mobj {
    WorldX x;
    MapCoord y, z;
    WorldX velocityX;
    MapCoord velocityY, velocityZ;
    bsp::ThingTypeId type;
    bsp::SpriteStateId state;
    bsp::SectorId sector;
    Angle facing{};
    uint8_t stateTics;
    uint8_t active;
    uint16_t patrolHalfQ8;
};

namespace play {
void SpawnMapThings(const bsp::MapData& map, Mobj (&pool)[MaxMobjs]);
bool SpawnMobj(const bsp::MapData& map, Mobj& slot, const bsp::MapThing& thing);
void RemoveMobj(Mobj& mobj);
void SetMobjState(const bsp::MapData& map, Mobj& mobj, bsp::SpriteStateId state);
void TickMobj(const bsp::MapData& map, Mobj& mobj);
} // namespace play
