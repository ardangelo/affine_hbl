#pragma once

// Product binding. A build links exactly one compiled profile and its atlas.
#include "game/generated/doorway_map.gen.hpp"
#include "game/generated/profile.gen.hpp"

namespace level = generated::doorway;
namespace profile = generated::profile;
static_assert(level::profileHash == profile::hash, "regenerate the map and profile together");
static_assert(level::runtime.sectors.count == profile::rooms);
static_assert(level::runtime.openings.count == profile::gates);

namespace traversal {
constexpr bool validRoutes() {
    unsigned index = 0;
    for (unsigned room = 0; room < profile::rooms; ++room) {
        const auto first = level::sectors[room].opening;
        if (first != (profile::exitCounts[room] ? index : bsp::InvalidId)) return false;
        for (unsigned j = 0; j < profile::exitCounts[room]; ++j, ++index) {
            if (index >= profile::gates) return false;
            const auto& gate = level::openings[index];
            const auto& line = level::linedefs[gate.linedef];
            if (line.frontSector != room || line.backSector != gate.next ||
                profile::gateByLine[gate.linedef] != index || gate.next <= room)
                return false;
        }
    }
    for (int i = 0; i < profile::routeCount; ++i) {
        const auto& r = profile::routes[i];
        if (!r.depth || r.depth > 3) return false;
        unsigned room = r.root;
        for (int j = 0; j < r.depth; ++j) {
            if (r.path[j] >= profile::gates) return false;
            const auto& gate = level::openings[r.path[j]];
            if (level::linedefs[gate.linedef].frontSector != room) return false;
            room = gate.next;
        }
        if (room != r.destination) return false;
    }
    return index == profile::gates;
}
static_assert(validRoutes(), "invalid compiled forward route");
} // namespace traversal
