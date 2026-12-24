#pragma once
#include "game/level/Level.hpp"

namespace shop {
// Read the compiled YZ profile. A room ends at the first wall or portal
// crossing eye height. The first rising face below it is the foreground.
// Coordinates and distances are Q8. A missing sill uses the room plane.
struct Depth {
    int room, rail, drop;
};
constexpr Depth depths(const bsp::MapData& map, unsigned sector, int z, int y) {
    const auto& room = map.sectors[sector];
    Depth result{};
    for (unsigned i = 0; i < room.polygonCount; ++i) {
        const auto& edge = map.visibilityChains[room.polygonOffset+i];
        if (edge.dz || edge.dy <= 0) continue;
        const auto& line = map.linedefs[edge.linedef];
        const auto a = map.vertices[line.v0], b = map.vertices[line.v1];
        const int distance = a.z-z;
        if (distance <= 0) continue;
        const int top = a.y > b.y ? a.y : b.y;
        const int bottom = a.y < b.y ? a.y : b.y;
        if (bottom > y) continue;
        if (top >= y) {
            if (!result.room || distance < result.room) result.room = distance;
        } else if (!result.rail || distance < result.rail) {
            result.rail = distance;
            result.drop = y-top;
        }
    }
    if (!result.rail || result.rail >= result.room) {
        result.rail = result.room;
        result.drop = 0;
    }
    return result;
}
}
