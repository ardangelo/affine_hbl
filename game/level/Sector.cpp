#include "Sector.hpp"
#include "game/generated/doorway_map.gen.hpp"
#include "math/division.hpp"
#include "system/Optimize.hpp"

namespace {
int64_t cross(int32_t ay, int32_t az, int32_t by, int32_t bz) {
    return int64_t(ay) * bz - int64_t(az) * by;
}
// The compiled chain starts with the farthest edge. Interior vaults
// and steps change vertex numbering without moving the end of the map.
constexpr int doorwayEndZ() {
    using namespace generated::doorway;
    return visibilityChains[sectors[map.sectors.count - 1].polygonOffset].farZ;
}

// Verify that only the two end walls of each sector can intersect the
// fast lookup band, and that each end is the next sector's start.
constexpr bool hasCentralBand() {
    using namespace generated::doorway;
    if (map.sectors.count != 4) return false;
    for (int i = 0; i < 4; ++i) {
        const int start = i ? openings[i-1].z : vertices[0].z;
        const int end = i == 3 ? doorwayEndZ() : openings[i].z;
        const auto& room = sectors[i];
        int walls = 0;
        for (int j = 0; j < room.polygonCount; ++j) {
            const auto& a = vertices[polygonVertices[room.polygonOffset + j]];
            const auto& b = vertices[polygonVertices[room.polygonOffset + (j+1) % room.polygonCount]];
            if (a.z < start || a.z > end) return false;
            if ((a.y <= -4*256 && b.y <= -4*256) || (a.y >= 7*256 && b.y >= 7*256))
                continue;
            if (a.z != b.z || (a.z != start && a.z != end)) return false;
            walls |= a.z == start ? 1 : 2;
        }
        if (walls != 3) return false;
    }
    return true;
}

} // namespace

// Doorway's sectors have disjoint Z interiors. Within the shared vertical
// band every slice is solid, including the stair steps. Keep the general
// polygon test for points near the floor, ceiling, or in another map.
GBA_COLD_CODE bsp::SectorId locateSector(const bsp::MapData& map, MapCoord y, MapCoord z) {
    constexpr bool fast = hasCentralBand();
    if (fast && &map == &generated::doorway::runtime && y.raw() > -4 * 256 && y.raw() < 7 * 256) {
        using namespace generated::doorway;
        if (z.raw() < vertices[0].z || z.raw() > doorwayEndZ()) return bsp::InvalidId;
        return (z.raw() > openings[0].z) + (z.raw() > openings[1].z) + (z.raw() > openings[2].z);
    }
    // Outside the central band, skip polygons whose far edge is behind
    // the point. Keep equality so shared edges retain authored ownership.
    for (uint16_t sectorId = 0; sectorId < map.sectors.count; ++sectorId) {
        const auto& sector = map.sectors[sectorId];
        if (fast && &map == &generated::doorway::runtime &&
            z.raw() > map.visibilityChains[sector.polygonOffset].farZ)
            continue;
        bool inside = false;
        for (uint16_t i = 0, j = uint16_t(sector.polygonCount - 1);
             i < sector.polygonCount; j = i++) {
            const auto& a = map.vertices[
                map.sectorPolygonVertices[sector.polygonOffset + i]];
            const auto& b = map.vertices[
                map.sectorPolygonVertices[sector.polygonOffset + j]];
            const int64_t onLine = cross(
                z.raw() - a.z, y.raw() - a.y,
                b.z - a.z, b.y - a.y);
            if (onLine == 0 &&
                y.raw() >= (a.y < b.y ? a.y : b.y) &&
                y.raw() <= (a.y > b.y ? a.y : b.y) &&
                z.raw() >= (a.z < b.z ? a.z : b.z) &&
                z.raw() <= (a.z > b.z ? a.z : b.z)) {
                inside = true;
                break;
            }
            const bool crosses =
                (a.z > z.raw()) != (b.z > z.raw());
            if (crosses) {
                int64_t numerator = int64_t(b.y - a.y) *
                    (z.raw() - a.z);
                int32_t denominator = b.z - a.z;
                if (denominator < 0) {
                    numerator = -numerator;
                    denominator = -denominator;
                }
                const int64_t delta = int64_t(y.raw()) - a.y;
                bool beforeIntersection = delta < -32768;
                if (delta >= -32768 && delta < 32767) {
                    const int32_t whole = int32_t(delta);
                    beforeIntersection = numerator >= 0
                        ? compareScaled64(
                            numerator, whole + 1,
                            uint32_t(denominator)) >= 0
                        : compareScaled64(
                            numerator, whole,
                            uint32_t(denominator)) > 0;
                }
                if (beforeIntersection) inside = !inside;
            }
        }
        if (inside) return sectorId;
    }
    return bsp::InvalidId;
}
