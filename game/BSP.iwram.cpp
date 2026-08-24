#include "BSP.hpp"
#include "World.hpp"

#include <climits>

#include "math/division.hpp"

bool clipAffineRows(uint8_t& first, uint8_t& last,
                    int64_t intercept, int64_t step, bool strictPositive) {
    const auto passes = [strictPositive](int64_t value) {
        return strictPositive ? value > 0 : value >= 0;
    };
    const auto valueAt = [intercept, step](uint8_t row) {
        return intercept + step * row;
    };
    if (first > last) return false;
    if (step == 0) return passes(intercept);
    if (step > 0) {
        if (!passes(valueAt(last))) return false;
        if (passes(valueAt(first))) return true;
        uint8_t low = first, high = last;
        while (low < high) {
            const uint8_t middle = uint8_t(low + (high - low) / 2);
            if (passes(valueAt(middle))) high = middle;
            else low = uint8_t(middle + 1);
        }
        first = low;
        return true;
    }
    if (!passes(valueAt(first))) return false;
    if (passes(valueAt(last))) return true;
    uint8_t low = first, high = last;
    while (low < high) {
        const uint8_t middle = uint8_t(low + (high - low + 1) / 2);
        if (passes(valueAt(middle))) low = middle;
        else high = uint8_t(middle - 1);
    }
    last = low;
    return true;
}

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
int64_t multiply32x64(int32_t factor, int64_t value) {
    const bool negative = (factor < 0) != (value < 0);
    uint32_t a = factor < 0
        ? uint32_t(-(factor + 1)) + 1u : uint32_t(factor);
    uint64_t b = magnitude(value);
    uint64_t product = 0;
    while (a != 0) {
        if (a & 1u) product += b;
        a >>= 1;
        b <<= 1;
    }
    return negative ? -int64_t(product) : int64_t(product);
}

struct RationalStepper {
    int64_t remainder;
    int64_t remainderStep;
    int64_t divisor;
    int16_t quotient;

    RationalStepper(int64_t first, int64_t step, uint64_t denominator)
        : remainder(first), remainderStep(step),
          divisor(int64_t(denominator)), quotient(0) {
        normalize();
    }

    void normalize() {
        while (quotient > -120 && remainder < 0) {
            --quotient;
            remainder += divisor;
        }
        while (quotient < 120 && remainder >= divisor) {
            ++quotient;
            remainder -= divisor;
        }
    }
    int64_t floor() const { return quotient; }
    int64_t ceil() const {
        if (quotient == -120 || quotient == 120) return quotient;
        return quotient + (remainder != 0);
    }
    void advance() {
        remainder += remainderStep;
        normalize();
    }
};
uint8_t windowCoordinate(int64_t offset) {
    const int64_t coordinate = 120 + offset;
    if (coordinate <= 0) return 0;
    if (coordinate >= 240) return 240;
    return uint8_t(coordinate);
}

void increment(uint16_t& value) {
    if (value != 0xffffu) ++value;
}
bool checkedAdd(int64_t a, int64_t b, int32_t& result) {
    const int64_t value = a + b;
    if (value < INT32_MIN || value > INT32_MAX) return false;
    result = int32_t(value);
    return true;
}
bool buildLayerLine(const bsp::RenderSurface& surface, const Camera& camera,
                    int32_t lambda, int32_t localV, uint8_t left, uint8_t right,
                    AffineLayerLine& output) {
    const int32_t pa = fixed::clampI64(fixed::roundShiftAway(
        int64_t(lambda) * surface.texelsPerUnitQ8, 16));
    if (pa < INT16_MIN || pa > INT16_MAX ||
        localV < 0 ||
        localV >= (int32_t(surface.materialV1 - surface.materialV0) << 8))
        return false;
    const int32_t lambda120Q8 = fixed::clampI64(
        fixed::roundShiftAway(int64_t(lambda) * 120, 8));
    int32_t relative;
    if (!checkedAdd(int64_t(camera.x.raw()) - surface.xLeftQ8,
                    -lambda120Q8, relative))
        return false;
    const int64_t xScaled = fixed::roundShiftAway(
        int64_t(relative) * surface.texelsPerUnitQ8, 8);
    int32_t x, y;
    if (!checkedAdd(int64_t(surface.materialU0) << 8, xScaled, x) ||
        !checkedAdd(int64_t(surface.materialV0) << 8, localV, y))
        return false;
    const auto affineX = AffineReference::fromRaw(x);
    const auto affineY = AffineReference::fromRaw(y);
    if (!affineX.ok || !affineY.ok) return false;
    output = {int16_t(pa), left, right, affineX.value.raw(), affineY.value.raw()};
    return true;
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
bool projectSegment(const bsp::MapData& map, const Camera& camera,
                    const bsp::Sector& sector, const ViewProjection& view,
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
        const auto& surface = map.renderSurfaces[sidedefId];
        if (surface.side != cameraSide) continue;
        for (uint8_t layerIndex = 0; layerIndex < sector.stackCount && layerIndex < 2; ++layerIndex) {
            if (surface.layer == map.layerStacks[sector.stackOffset + layerIndex])
                output.sidedefs[layerIndex] = sidedefId;
        }
    }
    if (output.sidedefs[0] == bsp::InvalidId && output.sidedefs[1] == bsp::InvalidId)
        return false;

    uint8_t first = 0, last = 159;
    const int64_t numerator = output.lambdaNumerator;
    // Normalize the Q16 segment cross to the ray denominator's Q32 scale.
    const int64_t nearNumerator = numerator * 65536;
    if (numerator > 0) {
        if (!clipAffineRows(first, last, output.denominator, output.denominatorStep, true) ||
            !clipAffineRows(first, last, output.muNumerator, output.muStep, false) ||
            !clipAffineRows(first, last, output.denominator - output.muNumerator,
                            output.denominatorStep - output.muStep, false) ||
            !clipAffineRows(first, last, 4 * nearNumerator - output.denominator,
                            -output.denominatorStep, false))
            return false;
    } else if (numerator < 0) {
        if (!clipAffineRows(first, last, -output.denominator, -output.denominatorStep, true) ||
            !clipAffineRows(first, last, -output.muNumerator, -output.muStep, false) ||
            !clipAffineRows(first, last, output.muNumerator - output.denominator,
                            output.muStep - output.denominatorStep, false) ||
            !clipAffineRows(first, last, output.denominator - 4 * nearNumerator,
                            output.denominatorStep, false))
            return false;
    } else {
        return false;
    }
    output.firstRow = first;
    output.lastRow = last;
    return true;
}
void rasterizeSegment(const bsp::MapData& map, const ProjectedSegment& segment,
                      const Camera& camera, RenderFrame& frame,
                      uint32_t (&coverage)[2][5], uint16_t& rejectedHits) {
    int64_t denominator = segment.denominator +
        segment.denominatorStep * segment.firstRow;
    int64_t muNumerator = segment.muNumerator +
        segment.muStep * segment.firstRow;
    const int64_t orientedDenominator =
        segment.lambdaNumerator > 0 ? denominator : -denominator;
    const int64_t orientedDenominatorStep =
        segment.lambdaNumerator > 0 ? segment.denominatorStep : -segment.denominatorStep;
    const uint64_t edgeDivisor = magnitude(segment.lambdaNumerator) * 262144u;
    int32_t leftDelta[2]{}, rightDelta[2]{};
    for (uint8_t layer = 0; layer < 2; ++layer) {
        if (segment.sidedefs[layer] == bsp::InvalidId) continue;
        const auto& surface = map.renderSurfaces[segment.sidedefs[layer]];
        leftDelta[layer] = surface.xLeftQ8 - camera.x.raw();
        rightDelta[layer] = surface.xRightQ8 - camera.x.raw();
    }
    RationalStepper leftEdges[2]{
        {multiply32x64(leftDelta[0], orientedDenominator),
         multiply32x64(leftDelta[0], orientedDenominatorStep), edgeDivisor},
        {multiply32x64(leftDelta[1], orientedDenominator),
         multiply32x64(leftDelta[1], orientedDenominatorStep), edgeDivisor}
    };
    RationalStepper rightEdges[2]{
        {multiply32x64(rightDelta[0], orientedDenominator),
         multiply32x64(rightDelta[0], orientedDenominatorStep), edgeDivisor},
        {multiply32x64(rightDelta[1], orientedDenominator),
         multiply32x64(rightDelta[1], orientedDenominatorStep), edgeDivisor}
    };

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
        const int32_t lambda = lambdaStepper.current();
        if (lambda >= 256) {
            const int32_t mu = muStepper.current();
            const uint32_t rowBit = uint32_t(1) << (row & 31);
            const uint8_t word = uint8_t(row >> 5);
            for (uint8_t layer = 0; layer < 2; ++layer) {
                if (coverage[layer][word] & rowBit) continue;
                const bsp::SidedefId sidedefId = segment.sidedefs[layer];
                if (sidedefId == bsp::InvalidId) continue;
                const uint8_t left = windowCoordinate(leftEdges[layer].floor());
                const uint8_t right = windowCoordinate(rightEdges[layer].ceil());
                if (left >= right) continue;
                const auto& surface = map.renderSurfaces[sidedefId];
                const int32_t localV = fixed::clampI64(
                    surface.textureV0Q8 +
                    fixed::roundShiftAway(int64_t(surface.textureVDeltaQ8) * mu, 16));
                AffineLayerLine output{};
                if (!buildLayerLine(surface, camera, lambda, localV, left, right,
                                    output)) {
                    increment(rejectedHits);
                    continue;
                }
                setRenderLayer(frame, uint16_t(row), layer, output);
                coverage[layer][word] |= rowBit;
                frame.flags[row] |= uint8_t(1u << layer);
            }
        }
        for (uint8_t layer = 0; layer < 2; ++layer) {
            leftEdges[layer].advance();
            rightEdges[layer].advance();
        }
        denominator += segment.denominatorStep;
        muNumerator += segment.muStep;
        lambdaStepper.advance();
        muStepper.advance();
    }
}
}

bsp::SectorId locateSector(const bsp::MapData& map, MapCoord y, MapCoord z) {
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
    return bsp::InvalidId;
}

uint16_t rasterizeView(const bsp::MapData& map, const Camera& camera,
                       bsp::SectorId sectorId, RenderFrame& frame) {
    frame = {};
    uint32_t coverage[2][5]{};
    uint16_t rejectedHits = 0;
    if (sectorId >= map.sectors.count) return rejectedHits;
    const auto& sector = map.sectors[sectorId];
    if (sector.stackCount == 0) return rejectedHits;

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

    struct TraversalEntry {
        bsp::NodeId node;
        uint8_t stage;
        uint8_t cameraFront;
    };
    TraversalEntry stack[32]{};
    uint8_t depth = 0;
    if (map.root != bsp::InvalidId) stack[depth++] = {map.root, 0, 0};
    while (depth != 0) {
        auto& entry = stack[depth - 1];
        const auto& node = map.nodes[entry.node];
        if (entry.stage == 0) {
            const int64_t cameraSide = cross(
                node.dy, node.dz, camera.y.raw() - node.y, camera.z.raw() - node.z);
            entry.cameraFront = cameraSide <= 0;
            entry.stage = 1;
            const bsp::NodeId near = entry.cameraFront ? node.front : node.back;
            if (near != bsp::InvalidId) {
                if (depth >= 32) return rejectedHits;
                stack[depth++] = {near, 0, 0};
            }
            continue;
        }
        if (entry.stage == 1) {
            entry.stage = 2;
            for (uint8_t offset = 0; offset < node.segCount; ++offset) {
                const bsp::SegId seg = uint16_t(node.segOffset + offset);
                ProjectedSegment projected{};
                if (projectSegment(map, camera, sector, view, seg, projected))
                    rasterizeSegment(
                        map, projected, camera, frame, coverage, rejectedHits);
            }
            continue;
        }
        const bsp::NodeId far = entry.cameraFront ? node.back : node.front;
        --depth;
        if (far != bsp::InvalidId) {
            if (depth >= 32) return rejectedHits;
            stack[depth++] = {far, 0, 0};
        }
    }
    return rejectedHits;
}
