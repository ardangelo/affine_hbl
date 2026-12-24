#pragma once
#include "game/level/Level.hpp"

// This trial has one flat bed, one raised tread and a flat lid per sector.
// Read the actual boundaries at compile time. All coordinates are Q8.
namespace station {
struct Room {
    int left, right, start, end, floor, ceiling, nearRail, farRail, top;
};
constexpr Room room(int id) {
    const auto& m = level::runtime;
    const auto& sector = m.sectors[id];
    const auto& layer = m.layers[m.layerStacks[sector.stackOffset]];
    Room r{layer.xOffset,layer.xOffset+layer.xWidth,0,0,32767,0,0,0,-32768};
    for (int i=0;i<sector.polygonCount;++i) {
        const auto& line = m.linedefs[m.sectorBoundaryLinedefs[sector.polygonOffset+i]];
        const auto a = m.vertices[line.v0], b = m.vertices[line.v1];
        if (a.y!=b.y) continue;
        if (a.z>b.z) {
            r.start=b.z;
            r.end=a.z;
            r.ceiling=a.y;
        } else {
            if (a.y<r.floor) r.floor=a.y;
            if (a.y>r.top) {
                r.top=a.y;
                r.nearRail=a.z;
                r.farRail=b.z;
            }
        }
    }
    return r;
}
inline constexpr Room rooms[] = {room(0),room(1)};
inline constexpr auto gate = level::openings[0];
static_assert(profile::rooms==2 && profile::gates==1 && gate.z==rooms[0].end &&
              rooms[0].top>rooms[0].floor && rooms[1].top>rooms[1].floor);
constexpr int clamp(int x,int lo,int hi) { return x<lo ? lo : x>hi ? hi : x; }
constexpr int sector(int z) { return z>=gate.z; }
constexpr int support(int z) {
    const auto& r=rooms[sector(z)];
    return z>=r.nearRail && z<=r.farRail ? r.top : r.floor;
}
} // namespace station
