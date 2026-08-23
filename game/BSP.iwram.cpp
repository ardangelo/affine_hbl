#include "BSP.hpp"
#include "World.hpp"

#include <climits>

#include "math/division.hpp"

namespace {
int64_t cross(int32_t ay, int32_t az, int32_t by, int32_t bz) {
    return int64_t(ay) * bz - int64_t(az) * by;
}
uint64_t magnitude(int64_t value) {
    return value < 0 ? uint64_t(-(value + 1)) + 1u : uint64_t(value);
}
int32_t normalizedRatioQ16(int64_t numerator, int64_t denominator) {
    if (denominator == 0) return numerator == 0 ? 0 : numerator < 0 ? INT32_MIN : INT32_MAX;
    unsigned shift = 0;
    while (magnitude(numerator) > 0x3fffffffu || magnitude(denominator) > 0x3fffffffu) {
        numerator /= 2;
        denominator /= 2;
        ++shift;
    }
    (void)shift;
    return fixedRatioQ16(int32_t(numerator), int32_t(denominator));
}
bool better(const LayerHit& candidate, const LayerHit& current) {
    if (!current.valid) return true;
    if (candidate.lambda.raw() != current.lambda.raw()) return candidate.lambda.raw() < current.lambda.raw();
    if (candidate.linedef != current.linedef) return candidate.linedef < current.linedef;
    return candidate.seg < current.seg;
}
}

bsp::SubsectorId locateSubsector(const bsp::MapData& map, MapCoord y, MapCoord z) {
    for (uint16_t sectorId = 0; sectorId < map.sectors.count; ++sectorId) {
        const auto& sector = map.sectors[sectorId];
        bool inside = false;
        for (uint16_t i = 0, j = uint16_t(sector.polygonCount - 1); i < sector.polygonCount; j = i++) {
            const auto& a = map.vertices[map.sectorPolygonVertices[sector.polygonOffset + i]];
            const auto& b = map.vertices[map.sectorPolygonVertices[sector.polygonOffset + j]];
            const int64_t onLine = cross(z.raw() - a.z, y.raw() - a.y, b.z - a.z, b.y - a.y);
            if (onLine == 0 && y.raw() >= (a.y < b.y ? a.y : b.y) && y.raw() <= (a.y > b.y ? a.y : b.y) &&
                z.raw() >= (a.z < b.z ? a.z : b.z) && z.raw() <= (a.z > b.z ? a.z : b.z)) {
                inside = true; break;
            }
            const bool crosses = (a.z > z.raw()) != (b.z > z.raw());
            if (crosses) {
                const int32_t dz = b.z - a.z;
                const int32_t intersection = a.y + normalizedRatioQ16(
                    int64_t(b.y - a.y) * (z.raw() - a.z), dz) / 65536;
                if (y.raw() < intersection) inside = !inside;
            }
        }
        if (inside) return sectorId;
    }
    return map.subsectors.count ? uint16_t(map.subsectors.count - 1) : bsp::InvalidId;
}

void traceScanline(const bsp::MapData& map, const Camera& camera, int screenY,
                   bsp::SubsectorId subsectorId, LayerHit (&hits)[2]) {
    hits[0] = {}; hits[1] = {};
    if (subsectorId >= map.subsectors.count) return;
    const auto& subsector = map.subsectors[subsectorId];
    if (subsector.stackCount == 0) return;

    const int32_t dQ8 = camera.projection.focalDistance;
    const int32_t row = 80 - screenY;
    const int32_t rayY = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardY) * dQ8, 8) + int64_t(camera.projection.upY) * row);
    const int32_t rayZ = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardZ) * dQ8, 8) + int64_t(camera.projection.upZ) * row);

    bsp::ChildRef stack[32]{};
    uint8_t stackSize = 0;
    stack[stackSize++] = map.root;
    while (stackSize) {
        const bsp::ChildRef reference = stack[--stackSize];
        if (reference.isSubsector() || reference.index() >= map.nodes.count) continue;
        const auto& node = map.nodes[reference.index()];

        for (uint16_t index = 0; index < node.segCount; ++index) {
            const bsp::SegId segId = uint16_t(node.segOffset + index);
            if (segId >= map.segs.count) continue;
            const auto& seg = map.segs[segId];
            const auto& a = map.vertices[seg.v0];
            const auto& b = map.vertices[seg.v1];
            const int32_t sy = b.y - a.y, sz = b.z - a.z;
            const int64_t denominator = cross(rayY, rayZ, sy, sz);
            if (denominator == 0) continue;
            const int32_t cy = a.y - camera.y.raw(), cz = a.z - camera.z.raw();
            const int64_t lambdaNumerator = cross(cy, cz, sy, sz);
            if (lambdaNumerator == 0 || (lambdaNumerator < 0) != (denominator < 0)) continue;
            const int64_t muNumerator = cross(cy, cz, rayY, rayZ);
            if (denominator > 0
                    ? (muNumerator < 0 || muNumerator > denominator)
                    : (muNumerator > 0 || muNumerator < denominator))
                continue;
            const int32_t lambda = normalizedRatioQ16(lambdaNumerator * 1024, denominator);
            if (lambda < 256) continue;
            const int32_t mu = normalizedRatioQ16(muNumerator, denominator);

            const auto& line = map.linedefs[seg.linedef];
            const auto& lv0 = map.vertices[line.v0];
            const auto& lv1 = map.vertices[line.v1];
            const int64_t cameraCross = cross(lv1.y - lv0.y, lv1.z - lv0.z,
                                              camera.y.raw() - lv0.y, camera.z.raw() - lv0.z);
            const uint8_t cameraSide = cameraCross <= 0 ? 0 : 1;
            for (uint8_t sideIndex = 0; sideIndex < line.sidedefCount; ++sideIndex) {
                const bsp::SidedefId sidedefId = uint16_t(line.sidedefOffset + sideIndex);
                const auto& side = map.sidedefs[sidedefId];
                if (side.side != cameraSide) continue;
                for (uint8_t layerIndex = 0; layerIndex < subsector.stackCount && layerIndex < 2; ++layerIndex) {
                    if (side.layer != map.layerStacks[subsector.stackOffset + layerIndex]) continue;
                    const int64_t delta = int64_t(side.textureV1) - side.textureV0;
                    const int32_t localV = fixed::clampI64(side.textureV0 + fixed::roundShiftAway(delta * mu, 16));
                    LayerHit candidate{RayScale::fromRaw(lambda), uint32_t(mu), seg.linedef, segId,
                                       sidedefId, TextureCoord::fromRaw(localV), true};
                    if (better(candidate, hits[layerIndex])) hits[layerIndex] = candidate;
                }
            }
        }

        const int64_t cameraSide = cross(node.dy, node.dz, camera.y.raw() - node.y, camera.z.raw() - node.z);
        const bsp::ChildRef nearChild = cameraSide <= 0 ? node.front : node.back;
        const bsp::ChildRef farChild = cameraSide <= 0 ? node.back : node.front;
        const bool crossesPlane = cross(rayY, rayZ, node.dy, node.dz) != 0;
        if (crossesPlane && farChild.raw != nearChild.raw && stackSize < 32) stack[stackSize++] = farChild;
        if (stackSize < 32) stack[stackSize++] = nearChild;
    }
}
