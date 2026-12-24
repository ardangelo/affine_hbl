#include "Mobj.hpp"

#include "game/level/Sector.hpp"

namespace play {
void RemoveMobj(Mobj& mobj) { mobj.active = 0; }

void SetMobjState(const bsp::MapData& map, Mobj& mobj, bsp::SpriteStateId state) {
    if (state >= map.spriteStates.count ||
        map.spriteStates[state].frame >= map.spriteFrames.count) {
        RemoveMobj(mobj);
        return;
    }
    mobj.state = state;
    mobj.stateTics = map.spriteStates[state].tics;
}

bool SpawnMobj(const bsp::MapData& map, Mobj& slot, const bsp::MapThing& thing) {
    slot = {};
    if (thing.type >= map.thingTypes.count) return false;
    const auto y = MapCoord::fromRaw(thing.yQ8);
    const auto z = MapCoord::fromRaw(thing.zQ8);
    const auto sector = locateSector(map, y, z);
    if (sector == bsp::InvalidId || sector != thing.sector) return false;
    slot = {WorldX::fromRaw(thing.xQ8),
            y,
            z,
            WorldX::fromRaw(thing.velocityXQ8),
            MapCoord::fromRaw(thing.velocityYQ8),
            MapCoord::fromRaw(thing.velocityZQ8),
            thing.type,
            0,
            sector,
            Angle{thing.angle},
            0,
            1, thing.patrolHalfQ8};
    SetMobjState(map, slot, map.thingTypes[thing.type].spawnState);
    return slot.active;
}

void SpawnMapThings(const bsp::MapData& map, Mobj (&pool)[MaxMobjs]) {
    for (unsigned i = 0; i < MaxMobjs; ++i) {
        if (i < map.mapThings.count)
            SpawnMobj(map, pool[i], map.mapThings[i]);
        else
            RemoveMobj(pool[i]);
    }
}

namespace {
int lane(const bsp::MapData& map, const Mobj& m, bsp::SectorId sector) {
    const auto half = -map.layers[map.layerStacks[map.sectors[sector].stackOffset]].xOffset;
    return m.patrolHalfQ8 && m.patrolHalfQ8 < half ? m.patrolHalfQ8 : half;
}

void patrol(const bsp::MapData& map, Mobj& m) {
    const int laneHalfWidth = lane(map, m, m.sector);
    if (m.velocityX.raw() && __builtin_abs(m.x.raw() + m.velocityX.raw()) > laneHalfWidth) {
        m.velocityX = WorldX::fromRaw(-m.velocityX.raw());
        m.facing = Angle{uint16_t(-m.facing.raw())};
    }
}

void moveMobj(const bsp::MapData& map, Mobj& m) {
    if (m.velocityY.raw() || m.velocityZ.raw()) {
        const auto y = m.y + m.velocityY;
        const auto z = m.z + m.velocityZ;
        const auto sector = locateSector(map, y, z);
        if (sector == bsp::InvalidId ||
            (sector != m.sector && __builtin_abs(m.x.raw() + m.velocityX.raw()) > lane(map, m, sector))) {
            m.velocityX = WorldX{};
            m.velocityY = MapCoord{};
            m.velocityZ = MapCoord::fromRaw(-m.velocityZ.raw());
            m.facing = Angle{uint16_t(m.facing.raw() + 0x8000)};
            return;
        }
        m.sector = sector;
        m.y = y;
        m.z = z;
    }
    m.x += m.velocityX;
}
} // namespace

void TickMobj(const bsp::MapData& map, Mobj& m) {
    if (!m.active) return;
    if (map.thingTypes[m.type].kind == bsp::ThingKind::Enemy) patrol(map, m);
    moveMobj(map, m);
    // Zero-duration states hold indefinitely, including the urn and beacon.
    if (m.stateTics && --m.stateTics == 0) SetMobjState(map, m, map.spriteStates[m.state].next);
}
} // namespace play
