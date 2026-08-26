#include <cassert>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/Game.hpp"
#include "game/World.hpp"
#include "game/generated/doorway_map.gen.hpp"
#include "game/generated/demo_assets.gen.hpp"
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
    while (value != 0) {
        value >>= 1;
        ++bits;
    }
    return bits;
}

int64_t shiftTowardZero(int64_t value, unsigned shift) {
    const uint64_t shifted = magnitude(value) >> shift;
    return value < 0 ? -int64_t(shifted) : int64_t(shifted);
}

int32_t referenceRatioQ16(int64_t numerator, int64_t denominator) {
    if (denominator == 0)
        return numerator == 0 ? 0 : numerator < 0 ? INT32_MIN : INT32_MAX;
    const uint64_t largest = magnitude(numerator) > magnitude(denominator)
        ? magnitude(numerator) : magnitude(denominator);
    const unsigned bits = bitLength(largest);
    if (bits > 30) {
        numerator = shiftTowardZero(numerator, bits - 30);
        denominator = shiftTowardZero(denominator, bits - 30);
    }
    return fixedRatioQ16(int32_t(numerator), int32_t(denominator));
}

bool visibleAtRow(int64_t lambdaNumerator, int64_t denominator, int64_t muNumerator) {
    if (denominator == 0 || lambdaNumerator == 0 ||
        (lambdaNumerator < 0) != (denominator < 0))
        return false;
    return denominator > 0
        ? muNumerator >= 0 && muNumerator <= denominator
        : muNumerator <= 0 && muNumerator >= denominator;
}

struct ReferenceHit {
    int32_t lambda;
    int32_t localV;
    int32_t mu;
    int64_t lambdaNumerator;
    int64_t denominator;
    bsp::LinedefId linedef;
    bsp::SegId seg;
    bsp::SidedefId sidedef;
    uint8_t left;
    uint8_t right;
    bool valid;
};

bool better(
        const ReferenceHit& candidate,
        const ReferenceHit& current) {
    if (!current.valid) return true;
    const unsigned __int128 candidateDepth =
        static_cast<unsigned __int128>(
            magnitude(
                candidate.lambdaNumerator)) *
        magnitude(current.denominator);
    const unsigned __int128 currentDepth =
        static_cast<unsigned __int128>(
            magnitude(
                current.lambdaNumerator)) *
        magnitude(candidate.denominator);
    if (candidateDepth != currentDepth)
        return candidateDepth < currentDepth;
    if (candidate.linedef != current.linedef)
        return candidate.linedef <
            current.linedef;
    return candidate.seg < current.seg;
}

int32_t interpolateRatio(int32_t first, int32_t last, uint16_t span, uint16_t offset) {
    if (span == 0) return first;
    const bool negative = last < first;
    const uint32_t distance = negative
        ? uint32_t(first - last) : uint32_t(last - first);
    const uint32_t whole = distance / span;
    const uint32_t fraction = (distance % span) * offset / span;
    const int32_t delta = int32_t(whole * offset + fraction);
    return negative ? first - delta : first + delta;
}

int64_t ceilDivide(
    int64_t numerator,
    int64_t denominator);
void referenceRaster(const bsp::MapData& map, const Camera& camera,
                     bsp::SectorId sectorId, ReferenceHit (&rows)[160][2]) {
    std::memset(rows, 0, sizeof(rows));
    assert(sectorId < map.sectors.count);
    const auto& sector = map.sectors[sectorId];
    assert(map.segs.count <= 64);
    ReferenceHit candidates[160][64]{};
    uint8_t candidateCounts[160]{};
    const int32_t dQ8 = camera.projection.focalDistance;
    const int32_t baseY = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardY) * dQ8, 8));
    const int32_t baseZ = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardZ) * dQ8, 8));
    const int32_t rayY = fixed::clampI64(
        int64_t(baseY) + int64_t(camera.projection.upY) * 80);
    const int32_t rayZ = fixed::clampI64(
        int64_t(baseZ) + int64_t(camera.projection.upZ) * 80);
    const int32_t rayStepY = -camera.projection.upY;
    const int32_t rayStepZ = -camera.projection.upZ;

    for (bsp::SegId segId = 0; segId < map.segs.count; ++segId) {
        const auto& seg = map.segs[segId];
        const bool clipsNear =
            map.linedefs[seg.linedef].backSector == bsp::InvalidId;
        const auto& a = map.vertices[seg.v0];
        const auto& b = map.vertices[seg.v1];
        const int32_t sy = b.y - a.y, sz = b.z - a.z;
        const int32_t cy = a.y - camera.y.raw(), cz = a.z - camera.z.raw();
        const int64_t lambdaNumerator = cross(cy, cz, sy, sz);
        const int64_t denominator0 = cross(rayY, rayZ, sy, sz);
        const int64_t denominatorStep = cross(rayStepY, rayStepZ, sy, sz);
        const int64_t muNumerator0 = cross(cy, cz, rayY, rayZ);
        const int64_t muStep = cross(cy, cz, rayStepY, rayStepZ);

        uint8_t firstVisible = 160;
        uint8_t lastVisible = 0;
        for (int row = 0; row < 160; ++row) {
            const int64_t denominator = denominator0 + denominatorStep * row;
            const int64_t muNumerator = muNumerator0 + muStep * row;
            if (!visibleAtRow(lambdaNumerator, denominator, muNumerator)) continue;
            const int32_t lambda =
                referenceRatioQ16(lambdaNumerator * 1024, denominator);
            if (clipsNear ? lambda < 256 : lambda <= 0) continue;
            if (firstVisible == 160) firstVisible = uint8_t(row);
            lastVisible = uint8_t(row);
        }
        if (firstVisible == 160) continue;

        for (int row = firstVisible; row <= lastVisible; ++row) {
            const int64_t denominator = denominator0 + denominatorStep * row;
            const int64_t muNumerator = muNumerator0 + muStep * row;
            if (!visibleAtRow(lambdaNumerator, denominator, muNumerator)) continue;
            const int anchor = firstVisible + ((row - firstVisible) / 16) * 16;
            const int span = (lastVisible - anchor) < 16 ? lastVisible - anchor : 16;
            const int offset = row - anchor;
            const int64_t anchorDenominator = denominator0 + denominatorStep * anchor;
            const int64_t endDenominator = anchorDenominator + denominatorStep * span;
            const int64_t anchorMuNumerator = muNumerator0 + muStep * anchor;
            const int64_t endMuNumerator = anchorMuNumerator + muStep * span;
            const int32_t lambda = interpolateRatio(
                referenceRatioQ16(lambdaNumerator * 1024, anchorDenominator),
                referenceRatioQ16(lambdaNumerator * 1024, endDenominator),
                uint16_t(span), uint16_t(offset));
            if (clipsNear ? lambda < 256 : lambda <= 0) continue;
            const int32_t mu = interpolateRatio(
                referenceRatioQ16(anchorMuNumerator, anchorDenominator),
                referenceRatioQ16(endMuNumerator, endDenominator),
                uint16_t(span), uint16_t(offset));
            assert(candidateCounts[row] < 64);
            candidates[row][
                candidateCounts[row]++] = {
                lambda, 0, mu,
                lambdaNumerator, denominator,
                seg.linedef, segId,
                bsp::InvalidId, 0, 0, true
            };
        }
    }

    for (int row = 0; row < 160; ++row) {
        for (uint8_t i = 1; i < candidateCounts[row]; ++i) {
            const ReferenceHit candidate = candidates[row][i];
            uint8_t position = i;
            while (position != 0 && better(candidate, candidates[row][position - 1])) {
                candidates[row][position] = candidates[row][position - 1];
                --position;
            }
            candidates[row][position] = candidate;
        }
        bsp::SectorId active = sectorId;
        uint8_t depth = 0;
        uint8_t clipLeft = 0;
        uint8_t clipRight = 240;
        for (uint8_t i = 0; i < candidateCounts[row]; ++i) {
            ReferenceHit candidate = candidates[row][i];
            const auto& line = map.linedefs[candidate.linedef];
            uint8_t side = 0;
            bsp::SectorId destination = bsp::InvalidId;
            if (line.frontSector == active) {
                destination = line.backSector;
            } else if (line.backSector == active) {
                side = 1;
                destination = line.frontSector;
            } else {
                continue;
            }
            const bsp::LayerId layer =
                map.layerStacks[uint16_t(sector.stackOffset + depth)];
            const auto& layerData =
                map.layers[layer];
            const int64_t orientedDenominator =
                candidate.lambdaNumerator > 0
                    ? candidate.denominator
                    : -candidate.denominator;
            const int64_t edgeDivisor =
                int64_t(magnitude(
                    candidate.lambdaNumerator)) *
                262144;
            int64_t left = 120 + ceilDivide(
                int64_t(
                    layerData.xOffset -
                    camera.x.raw()) *
                    orientedDenominator,
                edgeDivisor);
            int64_t right = 120 + ceilDivide(
                int64_t(
                    layerData.xOffset +
                    layerData.xWidth -
                    camera.x.raw()) *
                    orientedDenominator,
                edgeDivisor);
            if (left < clipLeft)
                left = clipLeft;
            if (right > clipRight)
                right = clipRight;
            if (left >= right) continue;
            candidate.left = uint8_t(left);
            candidate.right = uint8_t(right);
            for (uint8_t sideIndex = 0; sideIndex < line.sidedefCount; ++sideIndex) {
                const bsp::SidedefId sideId = uint16_t(line.sidedefOffset + sideIndex);
                const auto& surface = map.renderSurfaces[sideId];
                if (surface.side != side || surface.layer != layer) continue;
                int32_t mu = candidate.mu;
                if (mu < 0) mu = 0;
                if (mu > 65535) mu = 65535;
                candidate.localV = fixed::clampI64(
                    surface.textureV0Q8 +
                    fixed::roundShiftAway(int64_t(surface.textureVDeltaQ8) * mu, 16));
                candidate.sidedef = sideId;
                rows[row][depth] = candidate;
                break;
            }
            if (destination != bsp::InvalidId && destination != active &&
                depth == 0 && sector.stackCount > 1) {
                active = destination;
                clipLeft = uint8_t(left);
                clipRight = uint8_t(right);
                depth = 1;
            } else {
                break;
            }
        }
    }
}


int64_t ceilDivide(int64_t numerator, int64_t denominator) {
    assert(denominator > 0);
    int64_t quotient = numerator / denominator;
    if (numerator > 0 && numerator % denominator != 0) ++quotient;
    return quotient;
}
uint16_t packedWindow(uint8_t left, uint8_t right) {
    return uint16_t(uint16_t(left) << 8 | right);
}

void assertFrameWindows(const bsp::MapData& map, const Camera& camera,
                        const ReferenceHit (&reference)[160][2],
                        const RenderFrame& frame) {
    for (int row = 0; row < 160; ++row) {
        const auto& outputWindow = frame.window[row];
        const auto outputFront = renderLayer(frame, uint16_t(row), 0);
        const auto outputBack = renderLayer(frame, uint16_t(row), 1);
        uint8_t expectedLeft[2]{}, expectedRight[2]{};
        bool expectedValid[2]{};
        for (uint8_t layerIndex = 0; layerIndex < 2; ++layerIndex) {
            const auto& hit = reference[row][layerIndex];
            if (!hit.valid) continue;
            const auto& line = map.linedefs[hit.linedef];
            assert(line.backSector != bsp::InvalidId
                ? hit.lambda > 0 : hit.lambda >= 256);
            const auto& side = map.sidedefs[hit.sidedef];
            const auto& material = map.materials[side.material];
            const int32_t uBegin =
                int32_t(material.u0) << 8;
            const int32_t uEnd =
                int32_t(material.u1) << 8;
            if (hit.localV < 0 ||
                hit.localV >= (int32_t(material.v1 - material.v0) << 8))
                continue;
            const auto& surface = map.renderSurfaces[hit.sidedef];
            const int64_t left = hit.left;
            const int64_t right = hit.right;
            expectedLeft[layerIndex] = uint8_t(left);
            expectedRight[layerIndex] = uint8_t(right);
            int32_t expectedPA = fixed::clampI64(
                shiftTowardZero(
                    int64_t(hit.lambda) *
                        surface.texelsPerUnitQ8,
                    16));
            const int32_t sampleSpan =
                int32_t(right - left - 1);
            const int32_t surfaceUEnd =
                uBegin + fixed::roundShiftAway(
                    int64_t(
                        surface.xRightQ8 -
                        surface.xLeftQ8) *
                        surface.texelsPerUnitQ8,
                    8);
            while (expectedPA > 0 &&
                   expectedPA * sampleSpan >=
                       surfaceUEnd - uBegin)
                --expectedPA;
            int64_t expectedX =
                int64_t(uBegin) +
                fixed::roundShiftAway(
                    int64_t(
                        camera.x.raw() -
                        surface.xLeftQ8) *
                        surface.texelsPerUnitQ8,
                    8) -
                int64_t(expectedPA) * 120;
            const int32_t xMinimum =
                uBegin -
                expectedPA * int32_t(left);
            const int32_t xMaximum =
                surfaceUEnd - 1 -
                expectedPA *
                    int32_t(right - 1);
            if (expectedX < xMinimum)
                expectedX = xMinimum;
            if (expectedX > xMaximum)
                expectedX = xMaximum;
            const int32_t expectedY =
                (int32_t(surface.materialV0) << 8) +
                hit.localV;
            const auto output =
                renderLayer(
                    frame, uint16_t(row),
                    layerIndex);
            if (output.PA != expectedPA ||
                output.X != expectedX ||
                output.Y != expectedY)
                std::fprintf(
                    stderr,
                    "cameraX=%d row=%d layer=%u PA=%d/%d X=%d/%lld Y=%d/%d window=[%u,%u) expected=[%lld,%lld)\n",
                    camera.x.raw(), row,
                    layerIndex, output.PA,
                    expectedPA, output.X,
                    static_cast<long long>(
                        expectedX),
                    output.Y, expectedY,
                    output.left, output.right,
                    static_cast<long long>(left),
                    static_cast<long long>(
                        right));
            assert(output.PA == expectedPA);
            assert(output.X == expectedX);
            assert(output.Y == expectedY);
            for (int x = output.left; x < output.right; ++x) {
                const int32_t u = output.X + int32_t(output.PA) * x;
                if (!(u >= uBegin && u < uEnd))
                    std::fprintf(
                        stderr,
                        "row=%d layer=%u x=%d u=%d range=[%d,%d) PA=%d X=%d window=[%u,%u)\n",
                        row, layerIndex, x, u, uBegin,
                        uEnd, output.PA, output.X,
                        output.left, output.right);
                assert(u >= uBegin && u < uEnd);
            }
            expectedValid[layerIndex] = true;
        }
        if (expectedValid[0] && expectedValid[1]) {
            if (expectedLeft[1] < expectedLeft[0]) expectedLeft[1] = expectedLeft[0];
            if (expectedRight[1] > expectedRight[0]) expectedRight[1] = expectedRight[0];
            if (expectedLeft[1] >= expectedRight[1]) expectedValid[1] = false;
        }

        uint16_t expectedFlags = 0;
        if (expectedValid[0] && expectedValid[1] &&
            expectedLeft[1] >= expectedLeft[0] && expectedRight[1] <= expectedRight[0])
            expectedFlags = 3;
        else if (expectedValid[0])
            expectedFlags = 1;
        else if (expectedValid[1])
            expectedFlags = 2;
        assert(frame.flags[row] == expectedFlags);
        assert(outputWindow.win0V == 0x00a0);
        assert(outputWindow.win1V == 0x00a0);
        if (expectedFlags & 1) {
            assert(outputFront.left == expectedLeft[0]);
            assert(outputFront.right == expectedRight[0]);
            assert(outputWindow.win1H == packedWindow(expectedLeft[0], expectedRight[0]));
            assert(outputWindow.winIn == (expectedFlags == 3 ? 0x242c : 0x2400));
        }
        else {
            assert(outputWindow.win1H == 0);
        }
        if (expectedFlags & 2) {
            assert(outputBack.left == expectedLeft[1]);
            assert(outputBack.right == expectedRight[1]);
            assert(outputWindow.win0H == packedWindow(expectedLeft[1], expectedRight[1]));
            assert(outputWindow.winIn == (expectedFlags == 3 ? 0x242c : 0x0028));
        }
        else {
            assert(outputWindow.win0H == 0);
        }
        if (expectedFlags == 3) {
            assert(outputBack.left >= outputFront.left);
            assert(outputBack.right <= outputFront.right);
        }
    }
}

void assertDoorwayPose(const Camera& camera) {
    const auto& map = generated::doorway::map;
    const auto sector = locateSector(map, camera.y, camera.z);
    assert(sector < map.sectors.count);
    ReferenceHit reference[160][2]{};
    referenceRaster(map, camera, sector, reference);

    World world;
    world.camera = camera;
    world.Tick();
    RenderFrame frame;
    LightingFrame lighting;
    std::memset(&frame, 0xa5, sizeof(frame));
    std::memset(&lighting, 0xa5, sizeof(lighting));
    world.Render(frame, lighting);
    assertFrameWindows(map, camera, reference, frame);
    const AffineRegisters blankAffine{};
    const WindowRegisters blankWindow{};
    assert(std::memcmp(&frame.affine[160], &blankAffine, sizeof(blankAffine)) == 0);
    assert(std::memcmp(&frame.window[160], &blankWindow, sizeof(blankWindow)) == 0);
    assert(frame.flags[160] == 0);
    assert(lighting.rows[160].front.group == InvalidLightingGroup);
    assert(lighting.rows[160].back.group == InvalidLightingGroup);
}
uint8_t bspDepth(const bsp::MapData& map, bsp::NodeId node) {
    if (node == bsp::InvalidId) return 0;
    const auto& current = map.nodes[node];
    const uint8_t front = bspDepth(map, current.front);
    const uint8_t back = bspDepth(map, current.back);
    return uint8_t(1 + (front > back ? front : back));
}

void assertBspTraversal(MapCoord y, MapCoord z) {
    const auto& map = generated::doorway::map;
    assert(map.nodes.count <= 64 && map.segs.count <= 64);
    bool visitedNodes[64]{};
    bool visitedSegs[64]{};
    bsp::NodeId order[64]{};
    uint8_t orderCount = 0, maximumStack = 0;
    struct Entry { bsp::NodeId node; uint8_t stage; bool front; };
    Entry stack[32]{};
    uint8_t depth = 0;
    stack[depth++] = {map.root, 0, false};
    while (depth != 0) {
        if (depth > maximumStack) maximumStack = depth;
        auto& entry = stack[depth - 1];
        const auto& node = map.nodes[entry.node];
        if (entry.stage == 0) {
            assert(!visitedNodes[entry.node]);
            visitedNodes[entry.node] = true;
            order[orderCount++] = entry.node;
            entry.front = cross(node.dy, node.dz, y.raw() - node.y, z.raw() - node.z) <= 0;
            entry.stage = 1;
            const auto near = entry.front ? node.front : node.back;
            if (near != bsp::InvalidId) stack[depth++] = {near, 0, false};
        } else if (entry.stage == 1) {
            entry.stage = 2;
            for (uint8_t offset = 0; offset < node.segCount; ++offset) {
                const auto seg = uint16_t(node.segOffset + offset);
                assert(!visitedSegs[seg]);
                visitedSegs[seg] = true;
            }
        } else {
            const auto far = entry.front ? node.back : node.front;
            --depth;
            if (far != bsp::InvalidId) stack[depth++] = {far, 0, false};
        }
    }
    for (uint16_t node = 0; node < map.nodes.count; ++node) assert(visitedNodes[node]);
    for (uint16_t seg = 0; seg < map.segs.count; ++seg) assert(visitedSegs[seg]);
    assert(maximumStack <= bspDepth(map, map.root));

    const auto& root = map.nodes[map.root];
    const bool cameraFront =
        cross(root.dy, root.dz, y.raw() - root.y, z.raw() - root.z) <= 0;
    const auto near = cameraFront ? root.front : root.back;
    if (near != bsp::InvalidId) assert(orderCount > 1 && order[1] == near);
}

void assertAffineRowClipping() {
    const uint8_t ranges[][2] = {{0, 159}, {15, 32}, {31, 132}};
    for (const auto& range : ranges) {
        for (int64_t intercept = -400; intercept <= 400; ++intercept) {
            for (int64_t step = -20; step <= 20; ++step) {
                for (int strictValue = 0; strictValue < 2; ++strictValue) {
                    const bool strict = strictValue != 0;
                    int expectedFirst = 160, expectedLast = -1;
                    for (int row = range[0]; row <= range[1]; ++row) {
                        const int64_t value = intercept + step * row;
                        if (strict ? value > 0 : value >= 0) {
                            if (expectedFirst == 160) expectedFirst = row;
                            expectedLast = row;
                        }
                    }
                    uint8_t first = range[0], last = range[1];
                    const bool populated =
                        clipAffineRows(first, last, intercept, step, strict);
                    assert(populated == (expectedLast >= expectedFirst));
                    if (populated) {
                        assert(first == expectedFirst);
                        assert(last == expectedLast);
                    }
                }
            }
        }
    }
    uint8_t first = 0, last = 159;
    assert(clipAffineRows(first, last, 0, 0, false));
    first = 0; last = 159;
    assert(!clipAffineRows(first, last, 0, 0, true));
    first = 0; last = 159;
    assert(clipAffineRows(first, last, INT64_C(1) << 50, 0, true));
    first = 0; last = 159;
    assert(clipAffineRows(first, last, -(INT64_C(1) << 50), INT64_C(1) << 44, false));
}
LightingFrame invalidLightingFrame() {
    LightingFrame lighting{};
    for (auto& row : lighting.rows)
        row = {{InvalidLightingGroup, 0}, {InvalidLightingGroup, 0}};
    return lighting;
}

uint16_t shadedPaletteColor(uint8_t level, uint8_t paletteIndex) {
    assert(paletteIndex != 0 && paletteIndex <= LightingPaletteColors);
    return generated::assets::shadePalette[
        uint16_t(level) * LightingPaletteColors + paletteIndex - 1];
}

void assertLightingBuilderContracts() {
    LightingFrame lighting = invalidLightingFrame();
    PaletteFrame palette{};
    EffectFrame effects{};

    lighting.rows[0].front = {uint8_t(bsp::LightingGroup::Ambient), 10};
    lighting.rows[1] = {
        {uint8_t(bsp::LightingGroup::Horizontal), 10},
        {uint8_t(bsp::LightingGroup::Ambient), 28}
    };
    lighting.rows[2] = {
        {uint8_t(bsp::LightingGroup::Ambient), 14},
        {uint8_t(bsp::LightingGroup::Ambient), 14}
    };
    lighting.rows[3] = {
        {uint8_t(bsp::LightingGroup::Ambient), 28},
        {uint8_t(bsp::LightingGroup::Ambient), 10}
    };
    lighting.rows[4] = {
        {uint8_t(bsp::LightingGroup::Ambient), 10},
        {uint8_t(bsp::LightingGroup::Ambient), 28}
    };
    lighting.rows[5] = {
        {uint8_t(bsp::LightingGroup::Ambient), 10},
        {InvalidLightingGroup, 0}
    };
    buildLightingOutput(lighting, palette, effects);

    const uint8_t ambientOffset =
        generated::assets::lightingGroupOffsets[
            uint8_t(bsp::LightingGroup::Ambient)];
    const uint8_t ambientCount =
        generated::assets::lightingGroupCounts[
            uint8_t(bsp::LightingGroup::Ambient)];
    const uint8_t horizontalOffset =
        generated::assets::lightingGroupOffsets[
            uint8_t(bsp::LightingGroup::Horizontal)];
    const uint8_t horizontalCount =
        generated::assets::lightingGroupCounts[
            uint8_t(bsp::LightingGroup::Horizontal)];
    for (uint8_t index = ambientOffset;
         index < uint8_t(ambientOffset + ambientCount); ++index) {
        assert(palette.rows[0].colors[index - 1] == shadedPaletteColor(10, index));
        assert(palette.rows[1].colors[index - 1] == shadedPaletteColor(28, index));
        assert(palette.rows[2].colors[index - 1] == shadedPaletteColor(14, index));
        assert(palette.rows[3].colors[index - 1] == shadedPaletteColor(28, index));
        assert(palette.rows[4].colors[index - 1] == shadedPaletteColor(28, index));
    }
    for (uint8_t index = horizontalOffset;
         index < uint8_t(horizontalOffset + horizontalCount); ++index)
        assert(palette.rows[1].colors[index - 1] == shadedPaletteColor(10, index));
    assert(effects.rows[0].blendControl == 0);
    assert(effects.rows[1].blendControl == 0);
    assert(effects.rows[2].blendControl == 0);
    assert(effects.rows[3].blendControl == 0x00c8);
    assert(effects.rows[4].blendControl == 0x00c4);
    assert(effects.rows[5].blendControl == 0);
    for (uint8_t row = 0; row < 6; ++row)
        assert(effects.rows[row].blendAlpha == 0);
    assert(effects.rows[3].blendY <= 16);
    assert(effects.rows[4].blendY == effects.rows[3].blendY);

    for (uint8_t index = ambientOffset;
         index < uint8_t(ambientOffset + ambientCount); ++index) {
        const uint16_t bright = paletteColor(palette.rows[4], index);
        const uint16_t dark = applyLightingEffect(bright, 0, effects.rows[4]);
        const uint16_t expected = shadedPaletteColor(10, index);
        for (uint8_t shift : {uint8_t(0), uint8_t(5), uint8_t(10)}) {
            const int actualChannel = (dark >> shift) & 31;
            const int expectedChannel = (expected >> shift) & 31;
            assert(actualChannel - expectedChannel <= 1);
            assert(expectedChannel - actualChannel <= 1);
        }
        assert(applyLightingEffect(bright, 1, effects.rows[4]) == bright);
    }
    assert(paletteColor(palette.rows[4], 0) == 0);

    LightingFrame changedLighting = lighting;
    changedLighting.rows[0] = {
        {uint8_t(bsp::LightingGroup::Horizontal), 17},
        {uint8_t(bsp::LightingGroup::Ambient), 9}
    };
    changedLighting.rows[4] = {
        {uint8_t(bsp::LightingGroup::Ambient), 22},
        {uint8_t(bsp::LightingGroup::Ambient), 11}
    };
    PaletteFrame incrementalPalette = palette;
    EffectFrame incrementalEffects = effects;
    updateLightingOutput(
        changedLighting, lighting,
        incrementalPalette, incrementalEffects);
    PaletteFrame rebuiltPalette{};
    EffectFrame rebuiltEffects{};
    buildLightingOutput(
        changedLighting,
        rebuiltPalette, rebuiltEffects);
    assert(std::memcmp(
        &incrementalPalette, &rebuiltPalette,
        sizeof(rebuiltPalette)) == 0);
    assert(std::memcmp(
        &incrementalEffects, &rebuiltEffects,
        sizeof(rebuiltEffects)) == 0);
}

void assertPortalLighting(int cameraZ, bsp::SectorId sector,
                          uint8_t frontLevel, uint8_t backLevel,
                          uint16_t expectedBlendControl) {
    Camera camera{
        WorldX::fromInteger(0), MapCoord::fromInteger(0),
        MapCoord::fromInteger(cameraZ), Projection{}
    };
    camera.projection.setVerticalFov(angle60);
    RenderFrame frame{};
    LightingFrame lighting{};
    assert(rasterizeView(generated::doorway::map, camera, sector,
                         frame, lighting) == 0);
    bool found = false;
    for (uint16_t row = 0; row < 160; ++row) {
        if (frame.flags[row] != 3 ||
            lighting.rows[row].front.group != uint8_t(bsp::LightingGroup::Ambient) ||
            lighting.rows[row].back.group != uint8_t(bsp::LightingGroup::Ambient))
            continue;
        assert(lighting.rows[row].front.lightLevel == frontLevel);
        assert(lighting.rows[row].back.lightLevel == backLevel);
        PaletteFrame palette{};
        EffectFrame effects{};
        buildLightingOutput(lighting, palette, effects);
        assert(effects.rows[row].blendControl == expectedBlendControl);
        found = true;
        break;
    }
    assert(found);
}

void assertHorizontalResponse() {
    for (int16_t pitch : {int16_t(-0x0800), int16_t(0), int16_t(0x0800)}) {
        Camera camera{
            WorldX::fromInteger(0), MapCoord::fromInteger(0),
            MapCoord::fromInteger(4), Projection{}
        };
        camera.projection.setVerticalFov(angle60);
        camera.projection.setPitch(SignedAngle{pitch});
        RenderFrame first{}, second{};
        LightingFrame firstLighting{}, secondLighting{};
        rasterizeView(generated::doorway::map, camera, 0, first, firstLighting);
        rasterizeView(generated::doorway::map, camera, 0, second, secondLighting);
        assert(std::memcmp(&firstLighting, &secondLighting,
                           sizeof(firstLighting)) == 0);
        const int32_t baseY = fixed::clampI64(fixed::roundShiftAway(
            int64_t(camera.projection.forwardY) *
                camera.projection.focalDistance, 8));
        int horizon = 80 + fixed::roundShiftAway(
            referenceRatioQ16(baseY, camera.projection.upY), 16);
        if (horizon < 0) horizon = 0;
        if (horizon > 159) horizon = 159;
        unsigned samples = 0;
        for (uint16_t row = 0; row < 160; ++row) {
            const LayerLighting entries[2] = {
                firstLighting.rows[row].front, firstLighting.rows[row].back
            };
            for (uint8_t depth = 0; depth < 2; ++depth) {
                if ((first.flags[row] &
                     uint8_t(1u << depth)) == 0)
                    continue;
                const auto& light = entries[depth];
                if (light.group != uint8_t(bsp::LightingGroup::Horizontal))
                    continue;
                const uint8_t base = depth == 0 ? 24 : 10;
                const int distance = row > horizon
                    ? row - horizon : horizon - row;
                const uint8_t expected = uint8_t(base + distance / 10) < 31
                    ? uint8_t(base + distance / 10) : 31;
                assert(light.lightLevel == expected);
                ++samples;
            }
        }
        assert(samples != 0);
    }
}

}

int main() {
    static_assert(offsetof(RenderFrame, affine) + sizeof(AffineRegisters) ==
                  sizeof(AffineRegisters));
    static_assert(offsetof(RenderFrame, window) + sizeof(WindowRegisters) ==
                  sizeof(AffineRegisters) * 161 + sizeof(WindowRegisters));
    static_assert(sizeof(((RenderFrame*)nullptr)->affine) /
                  sizeof(AffineRegisters) == 161);
    static_assert(sizeof(((RenderFrame*)nullptr)->window) /
                  sizeof(WindowRegisters) == 161);
    uint8_t buildIndex = 0, displayIndex = 1;
    swapFrameIndices(buildIndex, displayIndex);
    assert(buildIndex == 1 && displayIndex == 0 && buildIndex != displayIndex);
    swapFrameIndices(buildIndex, displayIndex);
    assert(buildIndex == 0 && displayIndex == 1 && buildIndex != displayIndex);
    static_assert(sizeof(((RenderFrame*)nullptr)->flags) == 161);
    static_assert(sizeof(PaletteLine) == LightingPaletteColors * sizeof(uint16_t));
    static_assert(sizeof(EffectLine) == 6);
    static_assert(offsetof(EffectLine, blendAlpha) == 2);
    static_assert(offsetof(EffectLine, blendY) == 4);
    assertLightingBuilderContracts();
    assert(darkenColor(0x7fffu, 8) == 0x4210u);
    assertPortalLighting(14, 0, 24, 10, 0x00c8);
    assertPortalLighting(32, 1, 10, 28, 0x00c4);
    assertPortalLighting(48, 2, 28, 14, 0x00c8);
    assertHorizontalResponse();
    assertBspTraversal(MapCoord::fromInteger(-8), MapCoord::fromInteger(15));
    assertBspTraversal(MapCoord::fromInteger(-8), MapCoord::fromInteger(16));
    assertBspTraversal(MapCoord::fromInteger(-8), MapCoord::fromInteger(17));
    assertAffineRowClipping();
    Projection projection;
    projection.setVerticalFov(angle90);
    assert(projection.focalDistance == (80 << 8));
    projection.setPitch(SignedAngle{0x1555});
    assert(projection.forwardY > 0);
    assert(projection.forwardZ > 0);
    assert(projection.upY > 0);
    assert(projection.upZ < 0);

    Camera camera{
        WorldX::fromInteger(0), MapCoord::fromInteger(0),
        MapCoord::fromInteger(4), Projection{}
    };
    camera.projection.setVerticalFov(angle60);

    const auto& door = generated::doorway::map;
    assert(locateSector(door, MapCoord::fromInteger(0), MapCoord::fromInteger(12)) == 0);
    assert(locateSector(door, MapCoord::fromInteger(0), MapCoord::fromInteger(20)) == 1);
    RenderFrame rasterFrame{};
    LightingFrame rasterLighting{};
    assert(rasterizeView(door, camera, 0, rasterFrame, rasterLighting) == 0);
    assert(rasterLighting.rows[160].front.group == InvalidLightingGroup);
    assert(rasterLighting.rows[160].back.group == InvalidLightingGroup);
    const auto doorFront = renderLayer(rasterFrame, 80, 0);
    const auto doorBack = renderLayer(rasterFrame, 80, 1);
    assert(rasterFrame.flags[80] == 3);
    assert(doorFront.PA < doorBack.PA);

    const int xPositions[] = {
        -16, -8, 0, 8, 16};
    const int yPositions[] = {-7, 0, 7};
    const int zPositions[] = {4, 15, 17, 28};
    const Angle fovs[] = {angle30, angle60, angle90};
    const SignedAngle pitches[] = {
        SignedAngle{int16_t(-0x1555)}, SignedAngle{0}, SignedAngle{0x1555}
    };
    for (int x : xPositions)
        for (int y : yPositions)
            for (int z : zPositions)
                for (Angle fov : fovs)
                    for (SignedAngle pitch : pitches) {
                        Camera pose{
                            WorldX::fromInteger(x), MapCoord::fromInteger(y),
                            MapCoord::fromInteger(z), Projection{}
                        };
                        pose.projection.setVerticalFov(fov);
                        pose.projection.setPitch(pitch);
                        assertDoorwayPose(pose);
                    }
    Camera lastRoomPose{
        WorldX::fromInteger(0), MapCoord::fromInteger(0),
        MapCoord::fromInteger(56), Projection{}
    };
    lastRoomPose.projection.setVerticalFov(angle60);
    lastRoomPose.projection.setPitch(SignedAngle{int16_t(-4551)});
    assertDoorwayPose(lastRoomPose);

    World world;
    RenderFrame frame{};
    LightingFrame lighting{};
    world.Render(frame, lighting);
    assert(world.diagnostics.primaryHits != 0);
    assert(world.diagnostics.secondaryHits != 0);
    assert(world.diagnostics.compositionConflicts == 0);
    assert(frame.flags[80] == 3);
    assert(renderLeft(frame, 80, 1) >= renderLeft(frame, 80, 0));
    assert(renderRight(frame, 80, 1) <= renderRight(frame, 80, 0));

    event::Queue queue;
    for (int i = 0; i < 16; ++i)
        assert(queue.push({event::EventType::KeyDown, event::Key::A}));
    assert(!queue.push({event::EventType::KeyDown, event::Key::B}));

    world.Respond({event::EventType::KeyDown, event::Key::Up});
    for (int tick = 0; tick < 47; ++tick) world.Tick();
    assert(world.camera.z == MapCoord::fromRaw(4032));
    world.Render(frame, lighting);
    assert(world.diagnostics.emptyRows == 0);
    world.Tick();
    assert(world.camera.z == MapCoord::fromInteger(16));
    assert(world.diagnostics.currentSector == 1);
    world.Render(frame, lighting);
    assert(world.diagnostics.emptyRows == 0);
    for (int tick = 0; tick < 12; ++tick) world.Tick();
    assert(world.camera.z == MapCoord::fromInteger(19));
    for (int tick = 0; tick < 4; ++tick) world.Tick();
    assert(world.camera.z == MapCoord::fromInteger(20));
    assert(world.diagnostics.currentSector == 1);
    assert(world.diagnostics.stackTransitions == 1);
    world.Respond({event::EventType::KeyUp, event::Key::Up});
    world.Respond({event::EventType::KeyDown, event::Key::Down});
    for (int tick = 0; tick < 15; ++tick) world.Tick();
    assert(world.camera.z == MapCoord::fromRaw(4160));
    world.Render(frame, lighting);
    assert(world.diagnostics.emptyRows == 0);
    world.Tick();
    assert(world.camera.z == MapCoord::fromInteger(16));
    assert(world.diagnostics.currentSector == 0);
    world.Render(frame, lighting);
    assert(world.diagnostics.emptyRows == 0);
    world.Tick();
    assert(world.camera.z == MapCoord::fromRaw(4032));
    world.Render(frame, lighting);
    assert(world.diagnostics.emptyRows == 0);
    world.Respond({event::EventType::KeyUp, event::Key::Down});

    world.Respond({event::EventType::KeyDown, event::Key::L});
    world.Tick();
    assert(world.camera.y == MapCoord::fromRaw(-64));
    world.Respond({event::EventType::KeyDown, event::Key::R});
    world.Respond({event::EventType::KeyDown, event::Key::Start});
    world.Tick();
    assert(world.camera.x == WorldX::fromInteger(0));
    assert(world.camera.y == MapCoord::fromInteger(0));
    assert(world.camera.z == MapCoord::fromInteger(4));
    assert(world.diagnostics.currentSector == 0);
    world.Respond({event::EventType::KeyUp, event::Key::Start});
    world.Respond({event::EventType::KeyUp, event::Key::L});
    world.Respond({event::EventType::KeyUp, event::Key::R});

    world.Respond({event::EventType::KeyDown, event::Key::Select});
    world.Tick();
    assert(world.camera.projection.verticalFov == angle90);
    world.Respond({event::EventType::KeyUp, event::Key::Select});
    world.Respond({event::EventType::KeyDown, event::Key::B});
    world.Tick();
    assert(world.camera.projection.pitch.raw() == 0x00b6);
    return 0;
}
