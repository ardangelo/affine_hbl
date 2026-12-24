#pragma once

#include "Player.hpp"
#include "game/level/Level.hpp"

namespace play {
constexpr bsp::SpriteStateId stateNamed(const char* name) {
    for (uint16_t i = 0; i < level::runtime.spriteStates.count; ++i)
        if (level::stateNames[i] == nameId(name)) return i;
    return bsp::InvalidId;
}

// Repeated bindings let a small character pack reuse artwork.
struct Character {
    bsp::ThingTypeId full;
    bsp::SpriteStateId idle, walk[4], run[2], strafe[2], cover, rise, plant, tuck, raise;
    bsp::ThingTypeId shoulder = bsp::InvalidId;
    bsp::SpriteStateId sight{}, kick{}, reload{};
    int16_t lift = 0;
    int enterZoom = 7, exitZoom = 6, enterDistance = 1010, exitDistance = 1100;

    constexpr bool valid() const {
        const auto types = level::runtime.thingTypes.count;
        const auto states = level::runtime.spriteStates.count;
        for (auto id : walk) if (id >= states) return false;
        for (auto id : run) if (id >= states) return false;
        for (auto id : strafe) if (id >= states) return false;
        return full < types && idle < states && cover < states && rise < states &&
               plant < states && tuck < states && raise < states &&
               (shoulder == bsp::InvalidId || (shoulder < types && sight < states &&
                kick < states && reload < states && enterZoom >= exitZoom &&
                enterDistance <= exitDistance));
    }
};

void animate(World&, Player&, const Movement&, const Character&, bool reloading, int recoil);
} // namespace play
