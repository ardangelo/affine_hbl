#include "Sector.hpp"
#include "game/level/Level.hpp"
#include "math/division.hpp"
#include "system/Optimize.hpp"

namespace {
int64_t cross(int32_t ay, int32_t az, int32_t by, int32_t bz) {
    return int64_t(ay) * bz - int64_t(az) * by;
}
// Compile straight-line comparisons for the common clear vertical band.
template<unsigned I = 0>
constexpr unsigned rankAt(int z) {
    if constexpr (I + 1 < profile::rooms)
        return unsigned(z > profile::ends[I]) + rankAt<I+1>(z);
    return 0;
}
} // namespace

GBA_COLD_CODE bsp::SectorId locateSector(const bsp::MapData& map, MapCoord y, MapCoord z) {
    const bool fast = &map == &level::runtime;
    if (profile::bandLow < profile::bandHigh && fast && y.raw() > profile::bandLow && y.raw() < profile::bandHigh) {
        if (z.raw() < profile::firstZ || z.raw() > profile::lastZ) return bsp::InvalidId;
        return rankAt(z.raw());
    }
    // Outside the central band, skip polygons whose far edge is behind
    // the point. Keep equality so shared edges retain authored ownership.
    for (uint16_t sectorId = 0; sectorId < map.sectors.count; ++sectorId) {
        const auto& sector = map.sectors[sectorId];
        if (fast &&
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
