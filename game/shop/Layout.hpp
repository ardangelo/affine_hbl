#pragma once
#include "game/level/Level.hpp"
#include "game/play/Player.hpp"

// Encounter triggers only. Collision and camera clearance use the full profile.
namespace shop {
constexpr bool linear() {
    if (profile::rooms < 2 || profile::gates+1 != profile::rooms) return false;
    for (unsigned i=0; i<profile::gates; ++i)
        if (profile::exitCounts[i] != 1 || level::openings[i].next != i+1) return false;
    return true;
}
static_assert(linear(), "shop follow requires a chain of rooms");
inline constexpr auto gate = level::openings[0];
constexpr auto tread(const char* name) {
    return level::linedefs[play::findNamed(level::runtime.linedefs,name)];
}
inline constexpr int firstRail = level::vertices[tread("Arcade-bed1").v0].z;
inline constexpr int secondExit = level::vertices[tread("Gallery-bed1").v1].z;
} // namespace shop
