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
unsigned bitLength(uint64_t value) {
    unsigned bits = 0;
    if (value >> 32) { value >>= 32; bits += 32; }
    if (value >> 16) { value >>= 16; bits += 16; }
    if (value >> 8) { value >>= 8; bits += 8; }
    if (value >> 4) { value >>= 4; bits += 4; }
    if (value >> 2) { value >>= 2; bits += 2; }
    if (value >> 1) ++bits;
    return bits + unsigned(value != 0);
}
int64_t shiftTowardZero(int64_t value, unsigned shift) {
    const uint64_t shifted = magnitude(value) >> shift;
    return value < 0 ? -int64_t(shifted) : int64_t(shifted);
}
int32_t normalizedRatioQ16(int64_t numerator, int64_t denominator) {
    if (denominator == 0) return numerator == 0 ? 0 : numerator < 0 ? INT32_MIN : INT32_MAX;
    const uint64_t largest = magnitude(numerator) > magnitude(denominator)
        ? magnitude(numerator) : magnitude(denominator);
    const unsigned bits = bitLength(largest);
    if (bits > 30) {
        const unsigned shift = bits - 30;
        numerator = shiftTowardZero(numerator, shift);
        denominator = shiftTowardZero(denominator, shift);
    }
    return fixedRatioQ16(int32_t(numerator), int32_t(denominator));
}
uint32_t boundedQuotient(uint64_t remainder, uint32_t divisor) {
    uint32_t quotient = 0;
    int bit = remainder >= divisor
        ? int(bitLength(remainder)) - int(bitLength(divisor)) : 0;
    for (; bit >= 0; --bit) {
        const uint64_t shifted = uint64_t(divisor) << bit;
        if (remainder >= shifted) {
            remainder -= shifted;
            quotient |= uint32_t(1) << bit;
        }
    }
    return quotient;
}
struct ParameterStepper {
    int32_t value;
    int32_t step;
    uint32_t remainder;
    uint32_t error;
    uint16_t span;
    bool negative;

    ParameterStepper(int32_t first, int32_t last, uint16_t rowSpan)
        : value(first), step(0), remainder(0), error(0),
          span(rowSpan), negative(last < first) {
        if (span == 0) return;
        const uint32_t distance = negative
            ? uint32_t(first - last) : uint32_t(last - first);
        const uint32_t magnitudeStep = boundedQuotient(distance, span);
        step = negative ? -int32_t(magnitudeStep) : int32_t(magnitudeStep);
        remainder = distance - magnitudeStep * span;
    }

    int32_t current() const { return value; }
    void advance() {
        if (span == 0) return;
        value += step;
        error += remainder;
        if (error >= span) {
            error -= span;
            value += negative ? -1 : 1;
        }
    }
};
bool better(const RasterHit& candidate, const RasterHit& current) {
    if (!current.valid) return true;
    if (candidate.lambda.raw() != current.lambda.raw()) return candidate.lambda.raw() < current.lambda.raw();
    if (candidate.linedef != current.linedef) return candidate.linedef < current.linedef;
    return candidate.seg < current.seg;
}
struct ViewProjection {
    int32_t rayY, rayZ;
    int32_t rayStepY, rayStepZ;
};
struct ProjectedSegment {
    int64_t lambdaNumerator;
    int64_t denominator;
    int64_t denominatorStep;
    int64_t muNumerator;
    int64_t muStep;
    bsp::SegId seg;
    bsp::SidedefId sidedefs[2];
    uint8_t firstRow;
    uint8_t lastRow;
};
bool visibleAtRow(int64_t lambdaNumerator, int64_t denominator, int64_t muNumerator) {
    if (denominator == 0 || lambdaNumerator == 0 ||
        (lambdaNumerator < 0) != (denominator < 0))
        return false;
    return denominator > 0
        ? muNumerator >= 0 && muNumerator <= denominator
        : muNumerator <= 0 && muNumerator >= denominator;
}
bool projectSegment(const bsp::MapData& map, const Camera& camera,
                    const bsp::Subsector& subsector, const ViewProjection& view,
                    bsp::SegId segId, ProjectedSegment& output) {
    if (segId >= map.segs.count) return false;
    const auto& seg = map.segs[segId];
    if (seg.v0 >= map.vertices.count || seg.v1 >= map.vertices.count ||
        seg.linedef >= map.linedefs.count)
        return false;
    const auto& a = map.vertices[seg.v0];
    const auto& b = map.vertices[seg.v1];
    const int32_t sy = b.y - a.y, sz = b.z - a.z;
    const int32_t cy = a.y - camera.y.raw(), cz = a.z - camera.z.raw();
    output = {};
    output.lambdaNumerator = cross(cy, cz, sy, sz);
    output.denominator = cross(view.rayY, view.rayZ, sy, sz);
    output.denominatorStep = cross(view.rayStepY, view.rayStepZ, sy, sz);
    output.muNumerator = cross(cy, cz, view.rayY, view.rayZ);
    output.muStep = cross(cy, cz, view.rayStepY, view.rayStepZ);
    output.seg = segId;
    output.sidedefs[0] = output.sidedefs[1] = bsp::InvalidId;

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
            if (side.layer == map.layerStacks[subsector.stackOffset + layerIndex])
                output.sidedefs[layerIndex] = sidedefId;
        }
    }
    if (output.sidedefs[0] == bsp::InvalidId && output.sidedefs[1] == bsp::InvalidId)
        return false;

    int first = 160, last = -1;
    int64_t denominator = output.denominator;
    int64_t muNumerator = output.muNumerator;
    for (int row = 0; row < 160; ++row) {
        if (visibleAtRow(output.lambdaNumerator, denominator, muNumerator)) {
            if (first == 160) first = row;
            last = row;
        }
        denominator += output.denominatorStep;
        muNumerator += output.muStep;
    }
    if (last < first) return false;
    output.firstRow = uint8_t(first);
    output.lastRow = uint8_t(last);
    return true;
}
void rasterizeSegment(const bsp::MapData& map, const ProjectedSegment& segment,
                      RasterRow (&rows)[160]) {
    const auto& seg = map.segs[segment.seg];
    int64_t denominator = segment.denominator +
        segment.denominatorStep * segment.firstRow;
    int64_t muNumerator = segment.muNumerator +
        segment.muStep * segment.firstRow;
    // Re-anchor perspective-correct ratios, then use exact integer stepping within each span.
    constexpr uint16_t AnchorRows = 16;
    const uint16_t rowSpan = uint16_t(segment.lastRow - segment.firstRow);
    const uint16_t firstSpan = rowSpan < AnchorRows ? rowSpan : AnchorRows;
    const int64_t firstEndDenominator = denominator + segment.denominatorStep * firstSpan;
    const int64_t firstEndMuNumerator = muNumerator + segment.muStep * firstSpan;
    ParameterStepper lambdaStepper{
        normalizedRatioQ16(segment.lambdaNumerator * 1024, denominator),
        normalizedRatioQ16(segment.lambdaNumerator * 1024, firstEndDenominator),
        firstSpan
    };
    ParameterStepper muStepper{
        normalizedRatioQ16(muNumerator, denominator),
        normalizedRatioQ16(firstEndMuNumerator, firstEndDenominator),
        firstSpan
    };
    for (int row = segment.firstRow; row <= segment.lastRow; ++row) {
        const uint16_t rowOffset = uint16_t(row - segment.firstRow);
        if (rowOffset != 0 && (rowOffset & (AnchorRows - 1)) == 0) {
            const uint16_t remaining = uint16_t(segment.lastRow - row);
            const uint16_t anchorSpan = remaining < AnchorRows ? remaining : AnchorRows;
            const int64_t endDenominator = denominator + segment.denominatorStep * anchorSpan;
            const int64_t endMuNumerator = muNumerator + segment.muStep * anchorSpan;
            lambdaStepper = ParameterStepper{
                normalizedRatioQ16(segment.lambdaNumerator * 1024, denominator),
                normalizedRatioQ16(segment.lambdaNumerator * 1024, endDenominator),
                anchorSpan
            };
            muStepper = ParameterStepper{
                normalizedRatioQ16(muNumerator, denominator),
                normalizedRatioQ16(endMuNumerator, endDenominator),
                anchorSpan
            };
        }
        if (visibleAtRow(segment.lambdaNumerator, denominator, muNumerator)) {
            const int32_t lambda = lambdaStepper.current();
            if (lambda >= 256) {
                const int32_t mu = muStepper.current();
                for (uint8_t layer = 0; layer < 2; ++layer) {
                    const bsp::SidedefId sidedefId = segment.sidedefs[layer];
                    if (sidedefId == bsp::InvalidId) continue;
                    const auto& side = map.sidedefs[sidedefId];
                    const int64_t delta = int64_t(side.textureV1) - side.textureV0;
                    const int32_t localV = fixed::clampI64(
                        side.textureV0 + fixed::roundShiftAway(delta * mu, 16));
                    const RasterHit candidate{
                        RayScale::fromRaw(lambda), TextureCoord::fromRaw(localV),
                        seg.linedef, segment.seg, sidedefId, true, 0
                    };
                    if (better(candidate, rows[row].layers[layer]))
                        rows[row].layers[layer] = candidate;
                }
            }
        }
        denominator += segment.denominatorStep;
        muNumerator += segment.muStep;
        lambdaStepper.advance();
        muStepper.advance();
    }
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

void rasterizeView(const bsp::MapData& map, const Camera& camera,
                   bsp::SubsectorId subsectorId, RasterRow (&rows)[160]) {
    for (auto& row : rows) row = {};
    if (subsectorId >= map.subsectors.count) return;
    const auto& subsector = map.subsectors[subsectorId];
    if (subsector.stackCount == 0) return;

    const int32_t dQ8 = camera.projection.focalDistance;
    const int32_t baseY = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardY) * dQ8, 8));
    const int32_t baseZ = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardZ) * dQ8, 8));
    const ViewProjection view{
        fixed::clampI64(int64_t(baseY) + int64_t(camera.projection.upY) * 80),
        fixed::clampI64(int64_t(baseZ) + int64_t(camera.projection.upZ) * 80),
        -camera.projection.upY,
        -camera.projection.upZ
    };

    for (bsp::SegId seg = 0; seg < map.segs.count; ++seg) {
        ProjectedSegment projected{};
        if (projectSegment(map, camera, subsector, view, seg, projected))
            rasterizeSegment(map, projected, rows);
    }
}
