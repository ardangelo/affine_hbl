#pragma once
#include "game/level/Level.hpp"
#include "game/play/Player.hpp"

// Encounter triggers only. Collision and camera clearance use the full profile.
namespace station {
static_assert(profile::rooms == 2 && profile::gates == 1);
inline constexpr auto gate = level::openings[0];
constexpr auto tread(const char* name) {
    return level::linedefs[play::findNamed(level::runtime.linedefs,name)];
}
inline constexpr int firstRail = level::vertices[tread("Intake-bed1").v0].z;
inline constexpr int secondExit = level::vertices[tread("Turbines-bed1").v1].z;
} // namespace station
