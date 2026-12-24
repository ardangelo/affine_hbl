#pragma once

#include "game/level/Map.hpp"

// All distances are raw Q8. The current sector disambiguates overlapping routes.
namespace spatial {
struct Point {
    int x, y, z;
    bsp::SectorId sector;
};
struct Bounds { int left, right, start, end; };
struct Clearance { int floor, ceiling; };
struct Body { int radius, height, step, drop; };

const Bounds& bounds(bsp::SectorId sector);
// For a nonempty interval only positive overlap counts. A point on a
// discontinuity samples the more restrictive side.
Clearance sample(bsp::SectorId sector, int start, int end);
bool fits(Point feet, Body body);
// One grounded substep (at most one radius). Updates feet only on success.
bool step(Point& feet, Body body, int dx, int dz);
bool clearSegment(Point a, Point b);
} // namespace spatial
