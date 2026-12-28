#pragma once
#include "game/level/SpatialQuery.hpp"
#include "game/play/Mobj.hpp"

class World;
namespace play {
constexpr uint32_t nameId(const char* name) {
    uint32_t hash = 2166136261u;
    while (*name) hash = (hash ^ uint8_t(*name++)) * 16777619u;
    return hash;
}

template<class T>
constexpr uint16_t findNamed(bsp::Span<T> items, const char* name) {
    for (uint16_t i = 0; i < items.count; ++i)
        if (items[i].stableId == nameId(name)) return i;
    return bsp::InvalidId;
}

enum Motion { Stand, Vault, Walk, Run };
inline constexpr int VaultTicks = 20;
struct Movement {
    spatial::Body body{128,1088,64,64};
    int walk = 64, sprint = 112, aim = 32;
    int riseTicks = 6, zoomTicks = 8, maxVault = 512;
};
struct PlayerCommand {
    int strafe{}, forward{};
    bool sprint{}, aim{}, action{}, busy{};
    int forwardLimit = 262144;
    bool (*allowed)(int x, int z) = nullptr;
#ifdef SHOP_GAME
    uint16_t previewRooms = 0;
    int rearLimit = -262144;
    bool backward = false;
    bool autoDuck = true;
#ifndef SHOP_LONGPLAY
    bool sharedActors = false;
#endif
#endif
};
struct Player {
    int zoom{}, aiming{}, motion{}, travel{}, stride{}, cover{}, canVault{}, crouch{};
    int launch{}, landing{}, ground{}, lift{}, side{};
    bool held{};
    MobjId slot{};
    bool bound{}, close{};

    bool bind(World&, uint16_t slot, const Movement&);
    void move(Mobj&, const Movement&, PlayerCommand);
};
} // namespace play
