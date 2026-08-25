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
    int16_t quotientStep;

    RationalStepper(int64_t first, int64_t step, uint64_t denominator)
        : remainder(first), remainderStep(step),
          divisor(int64_t(denominator)), quotient(0), quotientStep(0) {
        normalize(remainder, quotient, 120);
        normalize(remainderStep, quotientStep, 240);
    }

    void normalize(int64_t& value, int16_t& whole, int16_t limit) {
        const int16_t minimum = int16_t(-limit);
        const int16_t maximum = limit;
        while (whole > minimum && value < 0) {
            --whole;
            value += divisor;
        }
        while (whole < maximum && value >= divisor) {
            ++whole;
            value -= divisor;
        }
    }
    int32_t floor() const { return quotient; }
    int32_t ceil() const {
        if (quotient == -120) return quotient + (remainder > 0);
        if (quotient == 120) return quotient;
        return quotient + (remainder != 0);
    }
    void advance() {
        quotient = int16_t(quotient + quotientStep);
        remainder += remainderStep;
        if (remainder < 0 || remainder >= divisor)
            normalize(remainder, quotient, 120);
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
    int32_t pa = fixed::clampI64(shiftTowardZero(
        int64_t(lambda) * surface.texelsPerUnitQ8, 16));
    if (pa < INT16_MIN || pa > INT16_MAX ||
        localV < 0 ||
        localV >= (int32_t(surface.materialV1 - surface.materialV0) << 8))
        return false;
    const int64_t cameraOffsetScaled = fixed::roundShiftAway(
        (int64_t(camera.x.raw()) - surface.xLeftQ8) *
            surface.texelsPerUnitQ8,
        8);
    int32_t xBase, x, y, uEnd;
    if (!checkedAdd(int64_t(surface.materialU0) << 8,
                    cameraOffsetScaled, xBase) ||
        !checkedAdd(int64_t(surface.materialV0) << 8, localV, y) ||
        !checkedAdd(
            int64_t(surface.materialU0) << 8,
            fixed::roundShiftAway(
                int64_t(surface.xRightQ8 - surface.xLeftQ8) *
                    surface.texelsPerUnitQ8,
                8),
            uEnd))
        return false;
    const int32_t uBegin = int32_t(surface.materialU0) << 8;
    const int32_t sampleSpan = int32_t(right - left - 1);
    while (pa > 0 && pa * sampleSpan >= uEnd - uBegin) --pa;
    if (!checkedAdd(xBase, -int64_t(pa) * 120, x)) return false;
    const int32_t xMinimum = uBegin - pa * int32_t(left);
    const int32_t xMaximum = uEnd - 1 - pa * int32_t(right - 1);
    if (x < xMinimum) x = xMinimum;
    if (x > xMaximum) x = xMaximum;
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
    uint8_t firstRow;
    uint8_t lastRow;
};
struct PortalRow {
    bsp::SectorId sector;
    bsp::LinedefId enteredThrough;
    uint8_t depth;
    uint8_t clipLeft;
    uint8_t clipRight;
};
struct PortalCandidate {
    int32_t lambda;
    int32_t localV;
    bsp::SegId seg;
    bsp::SidedefId sidedef;
    bsp::SectorId destination;
    uint8_t left;
    uint8_t right;
    bool valid;
};
constexpr bsp::SidedefId surfaceFor(const bsp::MapData& map,
                                    const bsp::Linedef& line,
                                    uint8_t side, bsp::LayerId layer) {
    for (uint8_t index = 0; index < line.sidedefCount; ++index) {
        const bsp::SidedefId id = uint16_t(line.sidedefOffset + index);
        const auto& surface = map.renderSurfaces[id];
        if (surface.side == side && surface.layer == layer) return id;
    }
    return bsp::InvalidId;
}
uint8_t surfaceLightLevel(const bsp::RenderSurface& surface,
                          const bsp::Sector& sector, uint16_t row,
                          uint8_t horizonRow) {
    uint8_t level = sector.lightLevel;
    if (surface.lightingGroup == uint8_t(bsp::LightingGroup::Horizontal)) {
        const uint16_t distance = row > horizonRow
            ? uint16_t(row - horizonRow) : uint16_t(horizonRow - row);
        const uint8_t boost = uint8_t(distance / 10u) < 8
            ? uint8_t(distance / 10u) : 8;
        level = uint8_t(level + boost) < 31
            ? uint8_t(level + boost) : 31;
    }
    return level;
}

bool projectSegment(const bsp::MapData& map, const Camera& camera,
                    const ViewProjection& view, bsp::SegId segId,
                    ProjectedSegment& output) {
    if (segId >= map.segs.count) return false;
    const auto& seg = map.segs[segId];
    if (seg.v0 >= map.vertices.count || seg.v1 >= map.vertices.count ||
        seg.linedef >= map.linedefs.count)
        return false;
    const auto& line = map.linedefs[seg.linedef];
    const bool clipsNear = line.backSector == bsp::InvalidId;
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

    uint8_t first = 0, last = 159;
    const int64_t numerator = output.lambdaNumerator;
    // Normalize the Q16 segment cross to the ray denominator's Q32 scale.
    const int64_t nearNumerator = numerator * 65536;
    if (numerator > 0) {
        if (!clipAffineRows(first, last, output.denominator, output.denominatorStep, true) ||
            !clipAffineRows(first, last, output.muNumerator, output.muStep, false) ||
            !clipAffineRows(first, last, output.denominator - output.muNumerator,
                            output.denominatorStep - output.muStep, false) ||
            (clipsNear &&
             !clipAffineRows(first, last, 4 * nearNumerator - output.denominator,
                             -output.denominatorStep, false)))
            return false;
    } else if (numerator < 0) {
        if (!clipAffineRows(first, last, -output.denominator, -output.denominatorStep, true) ||
            !clipAffineRows(first, last, -output.muNumerator, -output.muStep, false) ||
            !clipAffineRows(first, last, output.muNumerator - output.denominator,
                            output.muStep - output.denominatorStep, false) ||
            (clipsNear &&
             !clipAffineRows(first, last, output.denominator - 4 * nearNumerator,
                             output.denominatorStep, false)))
            return false;
    } else {
        return false;
    }
    output.firstRow = first;
    output.lastRow = last;
    return true;
}
void selectSegment(const bsp::MapData& map, const ProjectedSegment& segment,
                   const Camera& camera, const bsp::Sector& rootSector,
                   uint8_t renderDepth, const PortalRow (&rows)[160],
                   PortalCandidate (&candidates)[160]) {
    const auto& seg = map.segs[segment.seg];
    const auto& line = map.linedefs[seg.linedef];
    bool relevant = false;
    for (uint16_t row = segment.firstRow; row <= segment.lastRow; ++row) {
        const auto& state = rows[row];
        if (state.depth == renderDepth && seg.linedef != state.enteredThrough &&
            (line.frontSector == state.sector || line.backSector == state.sector)) {
            relevant = true;
            break;
        }
    }
    if (!relevant) return;
    int64_t denominator = segment.denominator +
        segment.denominatorStep * segment.firstRow;
    int64_t muNumerator = segment.muNumerator +
        segment.muStep * segment.firstRow;
    const int64_t orientedDenominator =
        segment.lambdaNumerator > 0 ? denominator : -denominator;
    const int64_t orientedDenominatorStep =
        segment.lambdaNumerator > 0 ? segment.denominatorStep : -segment.denominatorStep;
    const uint64_t edgeDivisor = magnitude(segment.lambdaNumerator) * 262144u;
    const bsp::LayerId layerId =
        map.layerStacks[uint16_t(rootSector.stackOffset + renderDepth)];
    const auto& layer = map.layers[layerId];
    const int32_t leftDelta = layer.xOffset - camera.x.raw();
    const int32_t rightDelta = layer.xOffset + layer.xWidth - camera.x.raw();
    const bool symmetricEdges = int64_t(leftDelta) + rightDelta == 0;
    RationalStepper leftEdge{
        multiply32x64(leftDelta, orientedDenominator),
        multiply32x64(leftDelta, orientedDenominatorStep), edgeDivisor
    };
    RationalStepper rightEdge{
        symmetricEdges ? 0 : multiply32x64(rightDelta, orientedDenominator),
        symmetricEdges ? 0 : multiply32x64(rightDelta, orientedDenominatorStep),
        edgeDivisor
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
            const int32_t anchorLambda = lambdaStepper.current();
            const int32_t anchorMu = muStepper.current();
            lambdaStepper = ParameterStepper{
                anchorLambda,
                normalizedRatioQ16(segment.lambdaNumerator * 1024, endDenominator),
                anchorSpan
            };
            muStepper = ParameterStepper{
                anchorMu,
                normalizedRatioQ16(endMuNumerator, endDenominator),
                anchorSpan
            };
        }
        const auto& state = rows[row];
        const int32_t lambda = lambdaStepper.current();
        const bool clearsNearPlane =
            line.backSector != bsp::InvalidId ? lambda > 0 : lambda >= 256;
        if (clearsNearPlane && state.sector != bsp::InvalidId &&
            state.depth == renderDepth && seg.linedef != state.enteredThrough) {
            uint8_t side = 0;
            bsp::SectorId destination = bsp::InvalidId;
            if (line.frontSector == state.sector) {
                destination = line.backSector;
            } else if (line.backSector == state.sector) {
                side = 1;
                destination = line.frontSector;
            } else {
                goto advance;
            }
            auto& candidate = candidates[row];
            const bool nearer = !candidate.valid || lambda < candidate.lambda ||
                (lambda == candidate.lambda &&
                 seg.authoredOrder < map.segs[candidate.seg].authoredOrder);
            if (!nearer) goto advance;

            uint8_t left = windowCoordinate(leftEdge.ceil());
            uint8_t right = windowCoordinate(
                symmetricEdges ? -leftEdge.floor() : rightEdge.ceil());
            if (left < state.clipLeft) left = state.clipLeft;
            if (right > state.clipRight) right = state.clipRight;
            if (left >= right) goto advance;

            const bsp::SidedefId sidedef = surfaceFor(map, line, side, layerId);
            int32_t localV = 0;
            if (sidedef != bsp::InvalidId) {
                const auto& surface = map.renderSurfaces[sidedef];
                int32_t mu = muStepper.current();
                if (mu < 0) mu = 0;
                if (mu > 65535) mu = 65535;
                localV = fixed::clampI64(
                    surface.textureV0Q8 +
                    fixed::roundShiftAway(
                        int64_t(surface.textureVDeltaQ8) * mu, 16));
            }
            candidate = {
                lambda, localV, segment.seg, sidedef, destination,
                left, right, true
            };
        }
advance:
        leftEdge.advance();
        if (!symmetricEdges) rightEdge.advance();
        denominator += segment.denominatorStep;
        muNumerator += segment.muStep;
        lambdaStepper.advance();
        muStepper.advance();
    }
}

void publishDepth(const bsp::MapData& map, const Camera& camera,
                  const bsp::Sector& rootSector, uint8_t renderDepth,
                  uint8_t horizonRow, PortalRow (&rows)[160],
                  const PortalCandidate (&candidates)[160],
                  RenderFrame& frame, LightingFrame& lighting,
                  uint16_t& rejectedHits) {
    for (uint16_t row = 0; row < 160; ++row) {
        auto& state = rows[row];
        const auto& candidate = candidates[row];
        const bsp::SectorId publishedSector = state.sector;
        if (!candidate.valid || state.sector == bsp::InvalidId ||
            state.depth != renderDepth)
            continue;
        uint8_t publishedLeft = candidate.left;
        uint8_t publishedRight = candidate.right;
        if (candidate.sidedef != bsp::InvalidId) {
            AffineLayerLine output{};
            const auto& surface = map.renderSurfaces[candidate.sidedef];
            if (buildLayerLine(surface, camera, candidate.lambda, candidate.localV,
                               candidate.left, candidate.right, output)) {
                setRenderLayer(frame, row, renderDepth, output);
                publishedLeft = output.left;
                publishedRight = output.right;
                frame.flags[row] |= uint8_t(1u << renderDepth);
                LayerLighting& outputLighting = renderDepth == 0
                    ? lighting.rows[row].front : lighting.rows[row].back;
                outputLighting = {
                    surface.lightingGroup,
                    surfaceLightLevel(surface, map.sectors[publishedSector],
                                      row, horizonRow)
                };
            } else {
                increment(rejectedHits);
            }
        }
        if (candidate.destination != bsp::InvalidId &&
            candidate.destination != state.sector && renderDepth == 0 &&
            rootSector.stackCount > 1) {
            state.sector = candidate.destination;
            state.enteredThrough = map.segs[candidate.seg].linedef;
            state.depth = 1;
            state.clipLeft = publishedLeft;
            state.clipRight = publishedRight;
        } else {
            state.sector = bsp::InvalidId;
        }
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
                       bsp::SectorId sectorId, RenderFrame& frame,
                       LightingFrame& lighting) {
    for (uint16_t row = 0; row < 161; ++row) {
        frame.flags[row] = 0;
        lighting.rows[row] = {
            {InvalidLightingGroup, 0}, {InvalidLightingGroup, 0}
        };
        frame.window[row].win0H = 0;
        frame.window[row].win1H = 0;
    }
    frame.affine[160] = {};
    frame.window[160] = {};
    uint16_t rejectedHits = 0;
    if (sectorId >= map.sectors.count) return rejectedHits;
    const auto& sector = map.sectors[sectorId];
    if (sector.stackCount == 0) return rejectedHits;
    PortalRow rows[160]{};
    for (uint16_t row = 0; row < 160; ++row)
        rows[row] = {sectorId, bsp::InvalidId, 0, 0, 240};

    const int32_t dQ8 = camera.projection.focalDistance;
    const int32_t baseY = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardY) * dQ8, 8));
    const int32_t baseZ = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardZ) * dQ8, 8));
    int32_t horizon = 80 + fixed::roundShiftAway(
        normalizedRatioQ16(baseY, camera.projection.upY), 16);
    if (horizon < 0) horizon = 0;
    if (horizon > 159) horizon = 159;
    const uint8_t horizonRow = uint8_t(horizon);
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
    if (map.segs.count > bsp::MaxRenderSegments) return 1;
    ProjectedSegment projectedSegments[bsp::MaxRenderSegments];
    uint8_t projectedCount = 0;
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
                auto& projected = projectedSegments[projectedCount];
                if (projectSegment(map, camera, view, seg, projected))
                    ++projectedCount;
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

    const uint8_t renderDepths = sector.stackCount < 2 ? sector.stackCount : 2;
    for (uint8_t renderDepth = 0; renderDepth < renderDepths; ++renderDepth) {
        PortalCandidate candidates[160]{};
        for (uint8_t index = 0; index < projectedCount; ++index)
            selectSegment(map, projectedSegments[index], camera, sector, renderDepth,
                          rows, candidates);
        publishDepth(map, camera, sector, renderDepth, horizonRow, rows, candidates,
                     frame, lighting, rejectedHits);
    }
    return rejectedHits;
}
