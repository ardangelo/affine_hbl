#pragma once
#include "game/level/Level.hpp"
#include "game/play/Player.hpp"

// Encounter triggers only. Collision and camera clearance use the full profile.
namespace shop {
static_assert(profile::rooms >= 2 && profile::gates);
inline constexpr auto gate = level::openings[0];
constexpr int tread(const char* name, bool end) {
    const auto id = play::findNamed(level::runtime.linedefs,name);
    if (id==bsp::InvalidId) return end ? profile::lastZ : gate.z;
    const auto& line = level::linedefs[id];
    return level::vertices[end ? line.v1 : line.v0].z;
}
inline constexpr int firstRail = tread("Arcade-bed1",false);
inline constexpr int secondExit = tread("Gallery-bed1",true);
} // namespace shop
