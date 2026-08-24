#include <cassert>
#include <climits>
#include <cstdint>
#include <cstring>

#include "game/World.hpp"
#include "game/generated/doorway_map.gen.hpp"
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
    int32_t depthLambda;
    int64_t lambdaNumerator;
    int64_t denominator;
    bsp::LinedefId linedef;
    bsp::SegId seg;
    bsp::SidedefId sidedef;
    uint8_t firstVisibleRow;
    bool valid;
};

bool better(const ReferenceHit& candidate, const ReferenceHit& current) {
    if (!current.valid) return true;
    if (candidate.depthLambda != current.depthLambda)
        return candidate.depthLambda < current.depthLambda;
    if (candidate.linedef != current.linedef) return candidate.linedef < current.linedef;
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

void referenceRaster(const bsp::MapData& map, const Camera& camera,
                     bsp::SectorId sectorId, ReferenceHit (&rows)[160][2]) {
    std::memset(rows, 0, sizeof(rows));
    assert(sectorId < map.sectors.count);
    const auto& sector = map.sectors[sectorId];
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
        const auto& a = map.vertices[seg.v0];
        const auto& b = map.vertices[seg.v1];
        const int32_t sy = b.y - a.y, sz = b.z - a.z;
        const int32_t cy = a.y - camera.y.raw(), cz = a.z - camera.z.raw();
        const int64_t lambdaNumerator = cross(cy, cz, sy, sz);
        const int64_t denominator0 = cross(rayY, rayZ, sy, sz);
        const int64_t denominatorStep = cross(rayStepY, rayStepZ, sy, sz);
        const int64_t muNumerator0 = cross(cy, cz, rayY, rayZ);
        const int64_t muStep = cross(cy, cz, rayStepY, rayStepZ);

        bsp::SidedefId surface[2]{bsp::InvalidId, bsp::InvalidId};
        const auto& line = map.linedefs[seg.linedef];
        const auto& lv0 = map.vertices[line.v0];
        const auto& lv1 = map.vertices[line.v1];
        const int64_t cameraCross = cross(
            lv1.y - lv0.y, lv1.z - lv0.z,
            camera.y.raw() - lv0.y, camera.z.raw() - lv0.z);
        const uint8_t cameraSide = cameraCross <= 0 ? 0 : 1;
        for (uint8_t sideIndex = 0; sideIndex < line.sidedefCount; ++sideIndex) {
            const bsp::SidedefId sideId = uint16_t(line.sidedefOffset + sideIndex);
            const auto& side = map.sidedefs[sideId];
            if (side.side != cameraSide) continue;
            for (uint8_t layer = 0; layer < sector.stackCount && layer < 2; ++layer)
                if (side.layer == map.layerStacks[sector.stackOffset + layer])
                    surface[layer] = sideId;
        }

        uint8_t firstVisible = 160;
        uint8_t lastVisible = 0;
        for (int row = 0; row < 160; ++row) {
            const int64_t denominator = denominator0 + denominatorStep * row;
            const int64_t muNumerator = muNumerator0 + muStep * row;
            if (!visibleAtRow(lambdaNumerator, denominator, muNumerator)) continue;
            if (referenceRatioQ16(lambdaNumerator * 1024, denominator) < 256) continue;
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
            const int32_t exactLambda =
                referenceRatioQ16(lambdaNumerator * 1024, denominator);
            const int32_t lambda = interpolateRatio(
                referenceRatioQ16(lambdaNumerator * 1024, anchorDenominator),
                referenceRatioQ16(lambdaNumerator * 1024, endDenominator),
                uint16_t(span), uint16_t(offset));
            if (lambda < 256) continue;
            const int32_t mu = interpolateRatio(
                referenceRatioQ16(anchorMuNumerator, anchorDenominator),
                referenceRatioQ16(endMuNumerator, endDenominator),
                uint16_t(span), uint16_t(offset));
            for (uint8_t layer = 0; layer < 2; ++layer) {
                const bsp::SidedefId sideId = surface[layer];
                if (sideId == bsp::InvalidId) continue;
                const auto& side = map.sidedefs[sideId];
                const int64_t delta = int64_t(side.textureV1) - side.textureV0;
                const int32_t localV = fixed::clampI64(
                    side.textureV0 + fixed::roundShiftAway(delta * mu, 16));
                const ReferenceHit candidate{
                    lambda, localV, exactLambda, lambdaNumerator, denominator,
                    seg.linedef, segId, sideId, firstVisible, true
                };
                if (better(candidate, rows[row][layer])) rows[row][layer] = candidate;
            }
        }
    }
}

int64_t floorDivide(int64_t numerator, int64_t denominator) {
    assert(denominator > 0);
    int64_t quotient = numerator / denominator;
    if (numerator < 0 && numerator % denominator != 0) --quotient;
    return quotient;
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
        const auto& output = frame.lines[row];
        uint8_t expectedLeft[2]{}, expectedRight[2]{};
        bool expectedValid[2]{};
        for (uint8_t layerIndex = 0; layerIndex < 2; ++layerIndex) {
            const auto& hit = reference[row][layerIndex];
            if (!hit.valid) continue;
            assert(hit.lambda >= 256);
            const auto& side = map.sidedefs[hit.sidedef];
            const auto& material = map.materials[side.material];
            if (hit.localV < 0 ||
                hit.localV >= (int32_t(material.v1 - material.v0) << 8))
                continue;
            const auto& surface = map.renderSurfaces[hit.sidedef];
            const int64_t orientedDenominator =
                hit.lambdaNumerator > 0 ? hit.denominator : -hit.denominator;
            const int64_t edgeDivisor =
                int64_t(hit.lambdaNumerator > 0
                    ? hit.lambdaNumerator : -hit.lambdaNumerator) * 262144;
            int64_t left = 120 + floorDivide(
                int64_t(surface.xLeftQ8 - camera.x.raw()) * orientedDenominator,
                edgeDivisor);
            int64_t right = 120 + ceilDivide(
                int64_t(surface.xRightQ8 - camera.x.raw()) * orientedDenominator,
                edgeDivisor);
            if (left < 0) left = 0;
            if (left > 240) left = 240;
            if (right < 0) right = 0;
            if (right > 240) right = 240;
            if (left >= right) continue;
            expectedLeft[layerIndex] = uint8_t(left);
            expectedRight[layerIndex] = uint8_t(right);
            expectedValid[layerIndex] = true;
        }

        uint16_t expectedFlags = 0;
        if (expectedValid[0] && expectedValid[1] &&
            expectedLeft[1] >= expectedLeft[0] && expectedRight[1] <= expectedRight[0])
            expectedFlags = 3;
        else if (expectedValid[0])
            expectedFlags = 1;
        else if (expectedValid[1])
            expectedFlags = 2;
        assert(output.flags == expectedFlags);
        if (expectedFlags & 1) {
            assert(output.layers[0].left == expectedLeft[0]);
            assert(output.layers[0].right == expectedRight[0]);
            assert(output.win1H == packedWindow(expectedLeft[0], expectedRight[0]));
            assert(output.winIn == (expectedFlags == 3 ? 0x0408 : 0x0400));
        }
        if (expectedFlags & 2) {
            assert(output.layers[1].left == expectedLeft[1]);
            assert(output.layers[1].right == expectedRight[1]);
            assert(output.win0H == packedWindow(expectedLeft[1], expectedRight[1]));
            assert(output.winIn == (expectedFlags == 3 ? 0x0408 : 0x0008));
        }
        if (expectedFlags == 3) {
            assert(output.layers[1].left >= output.layers[0].left);
            assert(output.layers[1].right <= output.layers[0].right);
        }
    }
}

void assertDoorwayPose(const Camera& camera) {
    const auto& map = generated::doorway::map;
    const auto sector = locateSector(map, camera.y, camera.z);
    assert(sector < map.sectors.count);
    RasterRow actual[160]{};
    ReferenceHit reference[160][2]{};
    rasterizeView(map, camera, sector, actual);
    referenceRaster(map, camera, sector, reference);
    for (int row = 0; row < 160; ++row) {
        for (uint8_t layer = 0; layer < 2; ++layer) {
            const auto& expected = reference[row][layer];
            const auto& observed = actual[row].layers[layer];
            assert((observed.left < observed.right) == expected.valid);
            if (!expected.valid) continue;
            assert(observed.linedef == expected.linedef);
            assert(observed.seg == expected.seg);
            assert(observed.sidedef == expected.sidedef);
            const int32_t lambdaError = observed.lambda.raw() - expected.lambda;
            const int32_t localVError = observed.localV.raw() - expected.localV;
            assert(lambdaError >= -1 && lambdaError <= 1);
            assert(localVError >= -1 && localVError <= 1);
            if ((row - expected.firstVisibleRow) % 16 == 0) {
                assert(lambdaError == 0);
                assert(localVError == 0);
            }
        }
    }

    World world;
    world.camera = camera;
    world.Tick();
    RenderFrame frame;
    std::memset(&frame, 0xa5, sizeof(frame));
    world.Render(frame);
    assertFrameWindows(map, camera, reference, frame);
    for (const auto& line : frame.lines)
        assert(std::memcmp(&line, "\xa5\xa5\xa5\xa5", 4) != 0);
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
}

int main() {
    static_assert(hblankPublishedRow(0) == 1);
    static_assert(hblankPublishedRow(158) == 159);
    static_assert(hblankPublishedRow(159) == -1);
    static_assert(hblankPublishedRow(160) == -1);
    static_assert(hblankPublishedRow(227) == -1);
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
    RasterRow raster[160]{};

    const auto& door = generated::doorway::map;
    assert(locateSector(door, MapCoord::fromInteger(0), MapCoord::fromInteger(12)) == 0);
    assert(locateSector(door, MapCoord::fromInteger(0), MapCoord::fromInteger(20)) == 1);
    rasterizeView(door, camera, 0, raster);
    const auto& doorHits = raster[80].layers;
    assert(doorHits[0].left < doorHits[0].right &&
           doorHits[1].left < doorHits[1].right);
    assert(doorHits[0].linedef == 2);
    assert(doorHits[1].linedef == 5);
    assert(doorHits[0].lambda < doorHits[1].lambda);

    const int xPositions[] = {-8, 0, 8};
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

    World world;
    RenderFrame frame{};
    world.Render(frame);
    assert(world.diagnostics.primaryHits != 0);
    assert(world.diagnostics.secondaryHits != 0);
    assert(world.diagnostics.compositionConflicts == 0);
    assert(frame.lines[80].flags == 3);
    assert(frame.lines[80].layers[1].left >= frame.lines[80].layers[0].left);
    assert(frame.lines[80].layers[1].right <= frame.lines[80].layers[0].right);

    event::Queue queue;
    for (int i = 0; i < 16; ++i)
        assert(queue.push({event::EventType::KeyDown, event::Key::A}));
    assert(!queue.push({event::EventType::KeyDown, event::Key::B}));

    world.Respond({event::EventType::KeyDown, event::Key::Up});
    for (int tick = 0; tick < 60; ++tick) world.Tick();
    assert(world.camera.z == MapCoord::fromInteger(19));
    for (int tick = 0; tick < 4; ++tick) world.Tick();
    assert(world.camera.z == MapCoord::fromInteger(20));
    assert(world.diagnostics.currentSector == 1);
    assert(world.diagnostics.stackTransitions == 1);
    world.Respond({event::EventType::KeyUp, event::Key::Up});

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
