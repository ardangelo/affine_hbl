#include <cassert>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "game/Game.hpp"
#include "game/play/CameraMotion.hpp"
#include "game/level/SpatialQuery.hpp"
#include "game/render/VistaPalette.hpp"
#include "game/assets/TileStream.hpp"
#include "game/assets/SurfaceTextures.hpp"
#include "game/render/SoftwareRenderer.hpp"
#include "game/render/TurnTrack.hpp"
#include "game/World.hpp"
#include "game/generated/doorway_map.gen.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "math/division.hpp"

namespace {
constexpr turns::Elbow route[] = {{2,320,2560,true}, {24,2944,7040,false}};
constexpr turns::Elbow discontinuous[] = {{2,320,2560,true}, {24,2945,7040,false}};
constexpr turns::Elbow overlapping[] = {{2,320,2560,true}, {20,2688,7040,false}};
static_assert(turns::continuous(route));
static_assert(!turns::continuous(discontinuous));
static_assert(!turns::continuous(overlapping));

void checkCameraMotion() {
    using namespace play;
    CameraMotion right{}, left{}, center{}, neutral{};
    constexpr MotionProjection noRotation{};
    // A whole relative cycle covers both the stride and angular clocks.
    for (unsigned t=1; t<=16384; ++t) {
        const auto r = right.advance(Run,t,t*112);
        const auto l = left.advance(Run,t,t*112,leftShoulder);
        const auto c = center.advance(Run,t,t*112,centeredView);
        const auto n = neutral.advance(Run,t,t*112,noRotation);
        assert(r.x==l.x && r.y+l.y==2*n.y && r.z+l.z==2*n.z);
        assert(r.pitch+l.pitch==2*n.pitch && r.fov==-l.fov);
        assert(c.y==n.y && c.z==n.z && c.pitch==n.pitch && !c.fov);
        assert(r.x>=-82 && r.x<=82 && r.pitch>=-330 && r.pitch<=330);
        if (t==8) assert(right.gain==32);
    }
    // Reset and decay are per view. The clock wraps without a discontinuity.
    left = {};
    assert(right.gain==32 && !left.gain);
    auto a = right.drift(0), b = right.drift(16384);
    assert(a.yaw==b.yaw && a.roll==b.roll);
    for (unsigned t=1; t<=8; ++t) {
        auto r = right.advance(Stand,t,0);
        auto l = left.advance(Walk,t,t*64,leftShoulder);
        assert(!l.z && !l.fov);
        if (t==8) assert(!right.gain && !r.x && !r.y && !r.z && !r.pitch && !r.fov);
    }
    CameraOffset delta{32,-24,20,-128,48};
    delta.attenuate(128,128);
    assert(delta.x==16 && delta.y==-12 && delta.z==5 && delta.pitch==-64 && delta.fov==12);
    FollowConfig view{}, base{};
    delta.apply(view);
    for (auto member : {&FollowConfig::normal,&FollowConfig::aim}) {
        const auto& v = view.*member;
        const auto& original = base.*member;
        assert(v.shoulder==original.shoulder+16 && v.eye==original.eye-12);
        assert(v.distance==original.distance-5 && v.pitch==original.pitch-64);
        assert(v.fov==original.fov+12 && v.gain==original.gain);
    }
    delta.attenuate(256,-1);
    assert(delta.x==16 && !delta.z && !delta.fov);
    delta.attenuate(0);
    assert(!delta.x && !delta.y && !delta.pitch);
}

void checkTurnTrack() {
    turns::Cursor<route,42> c{};
    c.rewind();
    assert(c.left && c.z() == 192);
    c.move(1,false);
    c.move(1,false);
    c.move(1,false);
    assert(c.position == 2 && c.atEndpoint() && !c.turning());
    c.move(-1,false);
    assert(c.position == 1);
    c.move(1,true);
    c.move(1,true);
    assert(c.entering && c.redirect && !c.outgoing && c.z() == 320);
    c.move(0,true);
    assert(!c.entering && !c.redirect && c.outgoing && c.z() == 2560);
    c.move(1,true);
    c.move(-1,true);
    assert(c.backwards && c.redirect && c.turn().step == 1);
    c.move(-1,true);
    assert(!c.turning() && c.position == 2);
    for (int pos = 3; pos <= 19; ++pos) assert(!c.move(1,true));
    assert(c.move(1,true) && c.index == 1 && !c.left && c.z() == 2688);
    assert(c.move(-1,false) && c.index == 0 && c.z() == 2624);
    c.move(-1,false);
    c.move(-1,false);
    assert(c.position == 18 && c.outgoing);
    c.move(-1,true);
    assert(c.entering && c.backwards && c.outgoing && c.turn().step == 15);
    for (int i = 1; i <= turns::steps; ++i) {
        const auto a = turns::turnEye(i-1), b = turns::turnEye(i);
        const int dx = b.right-a.right, dz = b.forward-a.forward;
        assert(dx >= 0 && dz >= 0 && dx*dx+dz*dz >= 63*63 && dx*dx+dz*dz <= 65*65);
    }
}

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

    // Independently check both ends of every row, including the right
    // boundary, rather than assuming the extrema occur at the corners.
    bsp::LinedefId entry = bsp::InvalidId;
    if (map.sectors[sectorId].opening != bsp::InvalidId) {
        const auto& gate = map.openings[map.sectors[sectorId].opening];
        const int64_t dz = gate.z - camera.z.raw();
        bool open = dz > 0 && camera.z.raw() >= gate.startZ;
        for (int row = 0; open && row < 160; ++row) {
            const int64_t z = rayZ + rayStepZ * row;
            const int64_t y = camera.y.raw() * z + dz * (rayY + rayStepY * row);
            for (int x : {-120, 120}) {
                const int64_t u = camera.x.raw() * z + dz * x * (1 << 18);
                open &= z > 0 && u >= (gate.left + 128) * z && u <= (gate.right - 128) * z &&
                        y >= (gate.bottom + 128) * z && y <= (gate.top - 128) * z;
            }
        }
        if (open) {
            sectorId = gate.next;
            entry = gate.linedef;
        }
    }
    const auto& sector = map.sectors[sectorId];

    for (bsp::SegId segId = 0; segId < map.segs.count; ++segId) {
        const auto& seg = map.segs[segId];
        if (seg.linedef == entry) continue;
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
                const int32_t endV = (surface.materialV1 - surface.materialV0) << 8;
                if (candidate.localV == endV) --candidate.localV;
                candidate.sidedef = sideId;
                rows[row][depth] = candidate;
                break;
            }
            if (destination != bsp::InvalidId && destination != active &&
                depth == 0 && sector.stackCount > 1) {
                // Check the artwork independently of the runtime's
                // precomputed aperture. Opaque rows terminate the ray.
                const auto& front = rows[row][0];
                if (front.valid && sector.opening != bsp::InvalidId &&
                    map.openings[sector.opening].linedef == front.linedef) {
                    const auto& material = map.materials[map.sidedefs[front.sidedef].material];
                    const int v = material.v0 + (front.localV >> 8);
                    bool open = false;
                    for (int u = material.u0; u < material.u1; ++u) {
                        const auto tile = generated::assets::tilemap[
                            (v >> 3) * generated::assets::affineMapSize + (u >> 3)];
                        open |= generated::assets::tiles[tile * 64 + (v & 7) * 8 + (u & 7)] == 0;
                    }
                    if (!open) break;
                }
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
            int baseV = surface.materialV0;
            if (layerIndex && surface.vistaV != bsp::InvalidId) {
                baseV = surface.vistaV;
            }
            const int32_t expectedY = (baseV << 8) + hit.localV;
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
            assert(outputWindow.winIn == (expectedFlags == 3 ? 0x343c : 0x3400));
        }
        else {
            assert(outputWindow.win1H == 0);
        }
        if (expectedFlags & 2) {
            assert(outputBack.left == expectedLeft[1]);
            assert(outputBack.right == expectedRight[1]);
            assert(outputWindow.win0H == packedWindow(expectedLeft[1], expectedRight[1]));
            assert(outputWindow.winIn == (expectedFlags == 3 ? 0x343c : 0x0038));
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
    MapDepthFrame depth;
    std::memset(&frame, 0xa5, sizeof(frame));
    std::memset(&lighting, 0xa5, sizeof(lighting));
    std::memset(&depth, 0xa5, sizeof(depth));
    world.Render(frame, lighting, depth);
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
        row = {{InvalidLightingGroup, 0, 0, 0}, {InvalidLightingGroup, 0, 0, 0}};
    return lighting;
}

uint16_t shadedPaletteColor(unsigned level, unsigned index) {
    const auto color = generated::assets::palette[index];
    unsigned out = 0;
    for (int shift : {0, 5, 10})
        out |= ((((color >> shift) & 31) * level + 15) / 31) << shift;
    return out;
}

void assertLightingBuilderContracts() {
    LightingFrame lighting = invalidLightingFrame();
    PaletteFrame palette{};
    lighting.rows[0] = {{1, 0, 0, 21}, {lighting::vistaGroup, 3, 2, 25}};
    lighting.rows[1] = {{0, 1, 0, 31}, {0, 2, 3, 15}};
    lighting.rows[2] = {{1, 0, 2, 25}, {1, 0, 3, 12}};
    // Changing the room behind C must never stripe the foreground gate.
    lighting.rows[3] = {{1, 0, 2, 25}, {0, 2, 3, 15}};
    buildLightingOutput(lighting, palette);
    assert(palette.effects.rows[3].blendControl == 0xcc8 && palette.effects.rows[3].blendY == 7);
    assert(gateShades.colors[palette.gateLevels[2]][10] == shadedPaletteColor(25, 10));
    assert(palette.controls[0].front == 0x9e81);
    assert(palette.controls[0].back == 0x9e8e);
    assert(palette.controls[1].front == 0x9e85);
    assert(palette.controls[1].back == 0x9e8a);
    assert(palette.gateLevels[0] == 21 && palette.gateLevels[1] == 19);
    assert(palette.gateLevels[2] == 25);
    assert(palette.effects.rows[0].blendControl == 0xc00 && palette.effects.rows[0].blendY == 0);
    assert(palette.effects.rows[1].blendControl == 0xcc8 && palette.effects.rows[1].blendY == 7);
    assert(palette.effects.rows[2].blendControl == 0xcc8 && palette.effects.rows[2].blendY == 8);
    for (unsigned i = 1; i < 16; ++i) {
        assert(backgroundColor(0x50 + i) == shadedPaletteColor(31, i));
        assert(backgroundColor(0x90 + i) == shadedPaletteColor(31, i));
        assert(backgroundColor(0xe0 + i) == shadedPaletteColor(12, i));
        assert(applyLightingEffect(backgroundColor(0x30 + i), 1, palette.effects.rows[0]) ==
               shadedPaletteColor(18, i));
    }
    LightingFrame changedLighting = lighting;
    changedLighting.rows[0].front.lightLevel = 28;
    changedLighting.rows[1].front.bank = 2;
    changedLighting.rows[4] = lighting.rows[0];
    PaletteFrame incrementalPalette = palette;
    updateLightingOutput(
        changedLighting, lighting,
        incrementalPalette);
    PaletteFrame rebuiltPalette{};
    buildLightingOutput(
        changedLighting,
        rebuiltPalette);
    assert(std::memcmp(
        &incrementalPalette, &rebuiltPalette,
        sizeof(rebuiltPalette)) == 0);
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
    MapDepthFrame depth{};
    assert(rasterizeView(generated::doorway::runtime, camera, sector,
                         frame, lighting, depth) == 0);
    bool found = false;
    for (uint16_t row = 0; row < 160; ++row) {
        if (frame.flags[row] != 3 ||
            lighting.rows[row].front.group != uint8_t(bsp::LightingGroup::Ambient) ||
            lighting.rows[row].back.group != (expectedBlendControl & 8 ? uint8_t(bsp::LightingGroup::Ambient)
                                                                  : lighting::vistaGroup))
            continue;
        assert(lighting.rows[row].front.lightLevel == frontLevel);
        assert(lighting.rows[row].back.lightLevel == backLevel);
        PaletteFrame palette{};
        buildLightingOutput(lighting, palette);
        assert(palette.effects.rows[row].blendControl == (0xc00 | expectedBlendControl));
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
        MapDepthFrame firstDepth{}, secondDepth{};
        rasterizeView(generated::doorway::runtime, camera, 0, first, firstLighting,
                      firstDepth);
        rasterizeView(generated::doorway::runtime, camera, 0, second, secondLighting,
                      secondDepth);
        assert(std::memcmp(&firstLighting, &secondLighting,
                           sizeof(firstLighting)) == 0);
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
                const auto hit = firstDepth.rows[row];
                const int lambda = depth == 0 ? hit.frontQ16 : hit.backQ16;
                const int distance = int((int64_t(lambda) * camera.projection.focalDistance
                                          + 32768) >> 16);
                // The fast per-row path must match the scalar curve.
                assert(light.lightLevel == lighting::level(base, distance, true));
                ++samples;
            }
        }
        assert(samples != 0);
    }
}

int32_t referenceRound(int64_t value, unsigned bits) {
    return fixed::clampI64(fixed::roundShiftAway(value, bits));
}

ProjectedPoint referenceProject(const Camera& camera, WorldX x,
                                MapCoord y, MapCoord z) {
    const int32_t dx = x.raw() - camera.x.raw();
    const int32_t dy = y.raw() - camera.y.raw();
    const int32_t dz = z.raw() - camera.z.raw();
    const int32_t depth = referenceRound(
        int64_t(dy) * camera.projection.forwardY +
        int64_t(dz) * camera.projection.forwardZ, 18);
    const int32_t up = referenceRound(
        int64_t(dy) * camera.projection.upY +
        int64_t(dz) * camera.projection.upZ, 18);
    return {
        fixed::saturatingAdd(120 << 8, referenceRound(
            int64_t(camera.projection.focalDistance) *
            referenceRatioQ16(dx, depth), 16)),
        fixed::saturatingSub(80 << 8, referenceRound(
            int64_t(camera.projection.focalDistance) *
            referenceRatioQ16(up, depth), 16)),
        depth,
    };
}

void assertSpritePointProjection() {
    Camera camera{
        WorldX::fromInteger(0), MapCoord::fromInteger(0),
        MapCoord::fromInteger(4), Projection{}
    };
    camera.projection.setVerticalFov(angle60);
    for (int16_t pitch : {int16_t(-0x1555), int16_t(0), int16_t(0x1555)}) {
        camera.projection.setPitch(SignedAngle{pitch});
        ProjectedPoint actual{};
        assert(projectWorldPoint(
            camera, WorldX::fromInteger(2), MapCoord::fromInteger(3),
            MapCoord::fromInteger(12), actual));
        const auto expected = referenceProject(
            camera, WorldX::fromInteger(2), MapCoord::fromInteger(3),
            MapCoord::fromInteger(12));
        assert(actual.xQ8 == expected.xQ8);
        assert(actual.yQ8 == expected.yQ8);
        assert(actual.depthQ8 == expected.depthQ8);
    }
    ProjectedPoint rejected{};
    camera.projection.setPitch(SignedAngle{});
    assert(!projectWorldPoint(camera, WorldX{}, MapCoord{},
                              MapCoord::fromRaw(4 * 256 + ObjNearDepthQ8),
                              rejected));
}

void assertBillboardRotations() {
    Mobj mobj{};
    mobj.facing = Angle{};
    Camera camera{};
    const int32_t coordinates[8][2] = {
        {0, 10}, {10, 10}, {10, 0}, {10, -10}, {0, -10}, {-10, -10}, {-10, 0}, {-10, 10},
    };
    for (uint8_t rotation = 0; rotation < 8; ++rotation) {
        camera.x = WorldX::fromInteger(coordinates[rotation][0]);
        camera.z = MapCoord::fromInteger(coordinates[rotation][1]);
        assert(billboardRotation(camera, mobj) == rotation);
    }
}

void assertIndependentOam() {
    ObjFrame frame{};
    uint16_t memory[128 * 4]{};
    for (int i = 0; i < 40; ++i) {
        unsigned id = internMatrix(frame, {int16_t(i % 2 ? 256 : -256), 0, 0, 256});
        assert(id == unsigned(i % 2));
        frame.oam[i].attr0 = 0x100 | i;
        frame.oam[i].attr1 = id << 9;
        ++frame.entryCount;
    }
    uploadOam(memory, frame, 0);
    assert(frame.matrixCount == 2 && memory[39 * 4] == (0x100 | 39));
    frame.entryCount = 1;
    for (int i = 2; i < 32; ++i)
        assert(internMatrix(frame, {int16_t(i), 1, 2, 3}) == unsigned(i));
    frame.oam[0].attr1 = 31 << 9;
    uploadOam(memory, frame, 40);
    assert(memory[1] == (31 << 9) && memory[124 * 4 + 3] == 31 && memory[511] == 3);
    for (int i = 1; i < 40; ++i)
        assert(memory[i * 4] == 0x200);
    uint16_t previous[512];
    std::memcpy(previous, memory, sizeof(memory));
    uploadOam(memory, frame, 1);
    assert(!std::memcmp(previous, memory, sizeof(memory)));
    frame.entryCount = frame.matrixCount = 0;
    uploadOam(memory, frame, 1);
    assert(memory[0] == 0x200 && memory[511] == 3);
}

void assertMobjLifecycle() {
    const auto& map = generated::doorway::runtime;
    Mobj pool[MaxMobjs]{};
    play::SpawnMapThings(map, pool);
    auto& sentry = pool[0];
    const auto initial = sentry.state;
    sentry.x = WorldX::fromInteger(4);
    for (int i = 0; i < map.spriteStates[initial].tics; ++i)
        play::TickMobj(map, sentry);
    assert(sentry.velocityX.raw() < 0 && sentry.state == map.spriteStates[initial].next);
    auto& urn = pool[3];
    const auto idle = urn.state;
    play::TickMobj(map, urn);
    assert(urn.active && !urn.stateTics && urn.state == idle);
    play::RemoveMobj(sentry);
    const auto last = sentry.x;
    play::TickMobj(map, sentry);
    assert(!sentry.active && sentry.x == last);
    assert(play::SpawnMobj(map, sentry, map.mapThings[0]));
    assert(sentry.state == initial && sentry.x.raw() == map.mapThings[0].xQ8);
    play::SetMobjState(map, sentry, bsp::InvalidId);
    assert(!sentry.active);
}

void assertWorldMobjTiming() {
    World world;
    Input input;
    input.Respond({event::EventType::KeyDown, event::Key::A});
    input.Respond({event::EventType::KeyDown, event::Key::B});
    assert(input.command().pitch == 0);
    ObjFrame a{}, b{};
    RenderFrame frame{};
    LightingFrame light{};
    MapDepthFrame depth{};
    world.Render(frame, light, depth, &a);
    const auto initial = world.spriteDiagnostics;
    assert(initial.activeMobjs == generated::doorway::runtime.mapThings.count);
    assert(initial.shadows && !initial.droppedObjects);
    input.Respond({event::EventType::KeyDown, event::Key::L});
    input.Respond({event::EventType::KeyDown, event::Key::R});
    assert(input.command().vertical == 0 && !input.shadows);
    assert(input.command().vertical == 0 && !input.shadows);
    world.Render(frame, light, depth, &b, nullptr, input.shadows);
    assert(!world.spriteDiagnostics.shadows && initial.shadows + b.actorCount == a.actorCount);
    for (int i = 0; i < b.actorCount; ++i) {
        assert(a.oam[i].attr0 == b.oam[i].attr0 && a.oam[i].attr1 == b.oam[i].attr1 &&
               a.oam[i].attr2 == b.oam[i].attr2);
    }
    for (int i = b.actorCount; i < a.actorCount; ++i)
        assert((a.oam[i].attr0 & 0xc00) == 0x400);
    PaletteFrame palette{};
    buildLightingOutput(light, palette);
    uint32_t first[240 * 160], second[240 * 160];
    renderSoftwareFrame(frame, palette, a, first);
    renderSoftwareFrame(frame, palette, b, second);
    unsigned changed = 0;
    for (int i = 0; i < 240 * 160; ++i)
        if (first[i] != second[i]) {
            ++changed;
            for (unsigned shift : {0, 8, 16})
                assert(((first[i] >> shift) & 255) <= ((second[i] >> shift) & 255));
        }
    assert(changed > 10);
    for (int i = 0; i < 6; ++i)
        world.Tick();
    world.Render(frame, light, depth, &a);
    assert(a.oam[0].attr2 != b.oam[0].attr2);
}

void hideOam(ObjFrame& frame) {
    frame.entryCount = frame.matrixCount = 0;
    for (auto& entry : frame.oam) entry = {0x0200, 0, 0, 0};
}

void identityObject(ObjFrame& frame, uint8_t entryIndex, uint8_t matrix,
                    int16_t left, int16_t top, uint16_t tile,
                    uint8_t priority, uint8_t paletteBank) {
    if (entryIndex >= frame.entryCount) frame.entryCount = entryIndex + 1;
    if (matrix >= frame.matrixCount) frame.matrixCount = matrix + 1;
    frame.oam[entryIndex].attr0 = uint16_t((top & 0xff) | 0x0100);
    frame.oam[entryIndex].attr1 = uint16_t((left & 0x1ff) |
        (uint16_t(matrix) << 9) | (2u << 14));
    frame.oam[entryIndex].attr2 = uint16_t(
        tile | (uint16_t(priority) << 10) |
        (uint16_t(paletteBank) << 12));
    frame.oam[matrix * 4 + 0].affine = 0x0100;
    frame.oam[matrix * 4 + 1].affine = 0;
    frame.oam[matrix * 4 + 2].affine = 0;
    frame.oam[matrix * 4 + 3].affine = 0x0100;
}

void assertSoftwareObjSemantics() {
    RenderFrame mapFrame{};
    PaletteFrame palette{};
    ObjFrame objects{};
    uint32_t baseline[240 * 160]{};
    uint32_t pixels[240 * 160]{};
    hideOam(objects);
    renderSoftwareFrame(mapFrame, palette, objects, baseline);
    identityObject(objects, 0, 0, 0, 0, 0, 1, 15);
    renderSoftwareFrame(mapFrame, palette, objects, pixels);
    // Identity projection must reproduce each of the eight rows of a
    // 4bpp tile, including rows that approach the following tile.
    for (unsigned y = 0; y < 32; ++y) {
        for (unsigned x = 0; x < 32; ++x) {
            const unsigned tile = (y / 8) * 4 + x / 8;
            const unsigned pixel = tile * 64 + (y % 8) * 8 + x % 8;
            const auto packed = generated::assets::objTiles[pixel / 4];
            const unsigned index = (packed >> ((pixel % 4) * 4)) & 15;
            const auto color = generated::assets::objPalette[240 + index];
            const auto channel = [](unsigned component) {
                return (component & 31u) * 255u / 31u;
            };
            const auto expected = 0xff000000u | channel(color) |
                (channel(color >> 5) << 8) | (channel(color >> 10) << 16);
            assert(pixels[y * 240 + x] == (index ? expected : baseline[0]));
        }
    }
    assert(pixels[0] == baseline[0]);
    assert(pixels[16 * 240 + 16] != baseline[16 * 240 + 16]);

    for (uint16_t row = 0; row < 160; ++row) {
        mapFrame.flags[row] = 1;
        mapFrame.window[row].win1H = 240;
        mapFrame.affine[row].bg2X = 0;
        mapFrame.affine[row].bg2Y = 0;
        palette.controls[row].front = 0x9e81;
    }
    uint32_t equalPriority[240 * 160]{};
    renderSoftwareFrame(mapFrame, palette, objects, equalPriority);
    assert(equalPriority[16 * 240 + 16] == pixels[16 * 240 + 16]);

    ObjFrame overlap{};
    hideOam(overlap);
    identityObject(overlap, 0, 0, 0, 0, 0, 3, 15);
    identityObject(overlap, 1, 1, 0, 0, 16 * 16, 0, 15);
    uint32_t overlapPixels[240 * 160]{};
    renderSoftwareFrame(RenderFrame{}, PaletteFrame{},
                        overlap, overlapPixels);
    assert(overlapPixels[16 * 240 + 16] == pixels[16 * 240 + 16]);
    // A shorter publication retires the old attributes without clearing
    // the interleaved affine matrix storage.
    overlap.entryCount = 0;
    renderSoftwareFrame(RenderFrame{}, PaletteFrame{},
                        overlap, overlapPixels);
    assert(std::memcmp(overlapPixels, baseline, sizeof(baseline)) == 0);

    ObjFrame wrapped{};
    hideOam(wrapped);
    identityObject(wrapped, 0, 0, -16, -16, 0, 1, 15);
    uint32_t wrappedPixels[240 * 160]{};
    renderSoftwareFrame(RenderFrame{}, PaletteFrame{},
                        wrapped, wrappedPixels);
    bool any = false;
    for (uint16_t y = 0; y < 16; ++y)
        for (uint16_t x = 0; x < 16; ++x)
            any = any || wrappedPixels[y * 240 + x] != baseline[0];
    assert(any);
}

constexpr unsigned wallTileBase = sizeof(generated::assets::objTiles) / 32;
static_assert(wallTileBase == 24 * 16 + 2 + 8 + 32);

// Reconstruct scanline charges from the published hardware attributes,
// independently of the renderer's admission bookkeeping.
void checkObjBudget(const ObjFrame& objects) {
    static constexpr int widths[3][4] = {{8,16,32,64}, {16,32,32,64}, {8,8,16,32}};
    static constexpr int heights[3][4] = {{8,16,32,64}, {8,8,16,32}, {16,32,32,64}};
    int cycles[160]{};
    assert(objects.matrixCount <= MaxObjAffineMatrices);
    for (unsigned i = 0; i < objects.entryCount; ++i) {
        const auto& obj = objects.oam[i];
        if ((obj.attr0 & 0x300) == 0x200) continue;
        const bool affine = obj.attr0 & 0x100;
        const int shape = obj.attr0 >> 14, size = obj.attr1 >> 14;
        assert(shape < 3);
        const int width = widths[shape][size], height = heights[shape][size];
        const int scale = obj.attr0 & 0x200 ? 2 : 1;
        const unsigned tile = obj.attr2 & 1023;
        assert(!affine || ((obj.attr1 >> 9) & 31) < objects.matrixCount);
        assert(((obj.attr2 >> 12) >= 8) == (i < objects.actorCount));
        assert(objects.fragmentWords <= FragmentWords);
        if (tile < wallTileBase)
            assert(tile + width * height / 64 <= wallTileBase);
        else {
            assert(objects.wallWordCount <= WallWordCapacity);
            assert(tile < wallTileBase + (objects.wallWordCount + objects.fragmentWords) / 8);
            assert(tile + width * height / 64 <= 1024);
        }
        for (int row = 0; row < 160; ++row) {
            if (((row - obj.attr0) & 255) >= height * scale) continue;
            cycles[row] += affine ? 10 + 2 * width * scale : width;
            assert(cycles[row] <= ObjScanlineCycles);
        }
    }
}

template<size_t N, size_t P>
void assertTileBytes(const uint8_t (&bytes)[N], const uint16_t (&packed)[P]) {
    static_assert(N % 2 == 0);
    uint16_t output[N / 2]{};
    unpackTiles(output, packed);
    for (unsigned i = 0; i < N; i += 2)
        assert(output[i / 2] == (bytes[i] | (bytes[i+1] << 8)));
}

void assertTileStreams() {
    using namespace generated::assets;
    uint16_t blocks[sizeof(tiles) / 2]{};
    unpackTiles(blocks, boot.packedBG0);
    unpackTiles(blocks + 8192, boot.packedBG1);
    unpackTiles(blocks + 16384, boot.packedBG2);
    unpackTiles(blocks + 24576, boot.packedBG3);
    assert(std::memcmp(tiles, blocks, sizeof(tiles)) == 0);
    assertTileBytes(tilemap, boot.packedMap);
    // The software page must sample the same texels as the live
    // backgrounds on both sides of a handoff, including ceiling V.
    World world;
    const auto checkFace = [](unsigned base, unsigned room, unsigned face, bool transpose) {
        const auto& material = generated::doorway::materials[room * 3 + face];
        const unsigned width = material.u1 - material.u0;
        for (unsigned y = 0; y < 64; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                const unsigned u = material.u0 + x;
                const unsigned v = material.v0 + (face == 2 || transpose ? 63 - y : y);
                const unsigned tile = tilemap[v / 8 * affineMapSize + u / 8] + (v / 64) * 256;
                const unsigned pixel = tiles[tile * 64 + (v % 8) * 8 + u % 8];
                constexpr unsigned margin = generated::profile::jambMargin;
                if (transpose && x >= margin && x < width - margin) continue;
                const unsigned column = x < margin ? x : x - (width - 2 * margin);
                const unsigned offset = transpose ? 64 * column + y : width * y + x;
                const unsigned expected = transpose ? jambIndices[pixel & 15] : pixel & 15;
                const auto raw = textures::pixels()[base + offset];
                const unsigned actual = generated::profile::packedFlats && face
                    ? (raw >> (face == 2 ? 4 : 0)) & 15 : raw;
                assert(actual == expected);
            }
        }
    };
    checkFace(generated::profile::jambOffset, 1, 0, true);
    for (unsigned face = 0; face < 3; ++face) {
        const unsigned plane = generated::profile::packedFlats && face == 2 ? 1 : face;
        checkFace(generated::profile::middleOffset + plane * 4096, 2, face, false);
        checkFace(generated::profile::lastOffset + plane * 8192, 3, face, false);
    }
    uint16_t output[sizeof(objTiles) / 2]{};
    unpackTiles(output, boot.packedObj);
    assert(std::memcmp(output, objTiles, sizeof(objTiles)) == 0);
}

void assertSideWalls() {
    World world;
    RenderFrame frame{};
    LightingFrame lighting{};
    MapDepthFrame depth{};
    ObjFrame objects{};
    PaletteFrame palette{};
    uint32_t pixels[240 * 160];
    world.camera.projection.setVerticalFov(angle90);
    for (int pitch : {-5461, -2000, 0, 2000, 5461}) {
        world.camera.projection.setPitch(SignedAngle{int16_t(pitch)});
        for (int x : {-6, 0, 6}) {
            world.camera.x = WorldX::fromInteger(x);
            world.Render(frame, lighting, depth, &objects);
            checkObjBudget(objects);
            if (x || pitch) continue;
            buildLightingOutput(lighting, palette);
            renderSoftwareFrame(frame, palette, objects, pixels);
            // Distinct compositions must be present at both sides, even
            // with a centered camera. Neither can use an actor palette.
            for (unsigned i = objects.actorCount; i < objects.entryCount; ++i)
                assert((objects.oam[i].attr2 >> 12) < 8);
            ObjFrame empty{};
            hideOam(empty);
            uint32_t shadow[240 * 160];
            renderSoftwareFrame(RenderFrame{}, palette, empty, shadow);
            for (unsigned side : {0u, 239u}) {
                bool varied = false;
                for (unsigned y = 0; y < 160; ++y) {
                    unsigned at = 240 * y + side;
                    assert(pixels[at] != shadow[at]);
                    varied |= pixels[at] != pixels[side];
                }
                assert(varied);
            }
        }
    }
    // Four world units only cover a quarter of the gatehouse elevation.
    // Compare the two independently oriented walls outside both windows.
    world.camera.projection.setPitch(SignedAngle{0});
    world.camera.x = WorldX::fromInteger(0);
    uint32_t first[160][12]{};
    unsigned asymmetric = 0, changed = 0;
    for (int step = 0; step <= 32; ++step) {
        world.camera.z = MapCoord::fromRaw(4 * 256 + step * 32);
        world.Render(frame, lighting, depth, &objects);
        checkObjBudget(objects);
        buildLightingOutput(lighting, palette);
        renderSoftwareFrame(frame, palette, objects, pixels);
        for (unsigned y = 24; y < 136; ++y) {
            for (unsigned col = 0; col < 12; ++col) {
                unsigned x = 4 + col;
                assert(x < renderLeft(frame, y, 0));
                uint32_t sample = pixels[y * 240 + x];
                asymmetric += sample != pixels[y * 240 + 240 - x];
                if (!step) first[y][col] = sample;
                if (step == 32) changed += sample != first[y][col];
            }
        }
    }
    assert(changed > 100 && asymmetric > 100);
    // Near the first handoff, the two windows show a wide entrance and
    // a narrower room. Its inner wall must be visible through both.
    world.camera.projection.setVerticalFov(angle60);
    world.camera.projection.setPitch(SignedAngle{0});
    world.camera.x = WorldX::fromInteger(0);
    world.camera.z = MapCoord::fromInteger(14);
    world.Render(frame, lighting, depth, &objects);
    checkObjBudget(objects);
    buildLightingOutput(lighting, palette);
    renderSoftwareFrame(frame, palette, objects, pixels);
    for (unsigned i = objects.actorCount; i < objects.entryCount; ++i)
        if ((objects.oam[i].attr2 & 1023) >= wallTileBase)
            objects.oam[i].attr0 = 0x0200;
    uint32_t withoutWalls[240 * 160];
    renderSoftwareFrame(frame, palette, objects, withoutWalls);
    bool seen = false;
    const auto back = renderLayer(frame, 80, 1);
    for (unsigned x = 70; x < back.left; ++x)
        seen |= pixels[80 * 240 + x] != withoutWalls[80 * 240 + x];
    assert(seen);
}

void assertStrafeProjection() {
    World world;
    const auto& reference = generated::doorway::map;
    struct Output {
        RenderFrame frame{};
        LightingFrame lights{};
        MapDepthFrame depth{};
        ObjFrame obj{};
    };
    auto draw = [&](const bsp::MapData& map, Output& out) {
        assert(!rasterizeView(map, world.camera, 0, out.frame, out.lights, out.depth, &out.obj));
    };
    // Compare a sequence of strafes and changes of lens/eye against
    // independent projections of the same static geometry.
    for (auto fov : {angle30, angle60, angle90}) {
        world.camera.projection.setVerticalFov(fov);
        for (int pitch : {-900, 0, 900}) {
            world.camera.projection.setPitch(SignedAngle{int16_t(pitch)});
            for (int z : {90, 92}) {
                world.camera.z = MapCoord::fromRaw(z * 32);
                for (int y : {0, 128}) {
                    world.camera.y = MapCoord::fromRaw(y);
                    Output prime, strafe, fresh;
                    world.camera.x = WorldX::fromInteger(-2);
                    draw(generated::doorway::runtime, prime);
                    world.camera.x = WorldX::fromInteger(2);
                    draw(generated::doorway::runtime, strafe);
                    draw(reference, fresh);
                    assert(!std::memcmp(&strafe.frame, &fresh.frame, sizeof(RenderFrame)));
                    assert(!std::memcmp(&strafe.lights, &fresh.lights, sizeof(LightingFrame)));
                    assert(!std::memcmp(&strafe.depth, &fresh.depth, sizeof(MapDepthFrame)));
                    assert(!std::memcmp(&strafe.obj, &fresh.obj, sizeof(ObjFrame)));
                }
            }
        }
    }
}

void assertDoorwaySeams() {
    World world;
    ObjFrame objects{};
    RenderFrame frame{};
    LightingFrame lights{};
    MapDepthFrame depth{};
    PaletteFrame palette{};
    uint32_t pixels[240 * 160];
    // Room B looking through the wide gate to C. At the horizon both
    // edges of the opening must be covered all the way to the jamb.
    world.camera.z = MapCoord::fromRaw(23 * 256 + 128);
    for (int pitch : {-1000, 0, 1000}) {
        world.camera.projection.setPitch(SignedAngle{int16_t(pitch)});
        objects = {};
        assert(rasterizeView(generated::doorway::runtime, world.camera, 1,
                             frame, lights, depth, &objects) == 0);
        checkObjBudget(objects);
        buildLightingOutput(lights, palette);
        for (unsigned i = 0; i < objects.entryCount; ++i)
            objects.oam[i].attr2 &= 0x0fff;
        // Recolor only present wall texels so dark stone cannot be
        // confused with the similarly colored backdrop.
        for (unsigned i = 0; i < objects.wallWordCount; ++i)
            for (unsigned shift = 0; shift < 32; shift += 4)
                if (objects.words[i] & (15u << shift))
                    objects.words[i] |= 15u << shift;
        renderSoftwareFrame(frame, palette, objects, pixels);
        for (unsigned x : {16u, 17u, 18u, 222u, 223u, 224u})
            assert((pixels[80 * 240 + x] & 255) == (generated::assets::objPalette[15] & 31) * 255 / 31);
    }

    // At 30 degrees B's jambs occupy the outer edges of A's opening.
    // With C on BG3, both sides must be supplied by the streamed strips.
    world.camera.z = MapCoord::fromInteger(4);
    world.camera.projection.setVerticalFov(angle30);
    world.camera.projection.setPitch(SignedAngle{0});
    objects = {};
    assert(!rasterizeView(generated::doorway::runtime, world.camera, 0,
                          frame, lights, depth, &objects));
    assert(objects.portal.tileCount() == 24);
    checkObjBudget(objects);
    buildLightingOutput(lights, palette);
    renderSoftwareFrame(frame, palette, objects, pixels);
    auto jambs = objects;
    hideOam(jambs);
    uint32_t uncovered[240 * 160];
    renderSoftwareFrame(frame, palette, jambs, uncovered);
    for (int x = 24; x < 38; ++x)
        for (int col : {x, 239 - x})
            assert(pixels[80 * 240 + col] != uncovered[80 * 240 + col]);
    world.camera.projection.setVerticalFov(angle60);

    // As B takes over BG2, C's red spillway must stay brighter than
    // the dark jamb. Isolate the structural layers for this comparison.
    int previous = 0;
    for (int z : {90, 92}) {
        world.camera.z = MapCoord::fromRaw(z * 32);
        world.Render(frame, lights, depth, &objects);
        assert(lights.rows[80].front.room == (z == 90 ? 0 : 1));
        assert(lights.rows[80].back.room == 2);
        buildLightingOutput(lights, palette);
        for (unsigned i = 0; i < objects.actorCount; ++i) objects.oam[i].attr0 = 0x200;
        renderSoftwareFrame(frame, palette, objects, pixels);
        const auto meanRed = [&](int left, int right) {
            int sum = 0;
            for (int y = 65; y < 95; ++y)
                for (int x = left; x < right; ++x)
                    sum += pixels[y * 240 + x] & 255;
            return sum / (30 * (right - left));
        };
        const int spillway = meanRed(75, 87);
        assert(spillway > meanRed(32, 64) + 20);
        if (previous) assert(std::abs(spillway - previous) < 16);
        previous = spillway;
    }

    // A small strafe across the former X = -4 cutoff must preserve
    // the distant room's plane and the same bank across both paths.
    world.camera.z = MapCoord::fromRaw(10 * 256 + 32);
    world.camera.projection.setPitch(SignedAngle{0});
    for (int x = -39; x <= -29; ++x) {
        world.camera.x = WorldX::fromRaw(x * 32);
        world.Render(frame, lights, depth, &objects);
        assert(objects.portal.tileCount() == 24);
        checkObjBudget(objects);
        assert(lights.rows[80].back.group == lighting::vistaGroup);
        assert(lights.rows[80].front.lightLevel == 25);
        assert(lights.rows[80].back.lightLevel == 18);
    }
    // The same color in B and C has two sector-specific
    // intensities, independent of either dynamic palette group.
    assert(backgroundColor(0x27) == shadedPaletteColor(6, 7));
    assert(backgroundColor(0x37) == shadedPaletteColor(18, 7));
}

void assertPitchedFloorContinuity() {
    World world;
    // Follow a descending approach through three overlapping rooms.
    world.camera.projection.setPitch(SignedAngle{-3367});
    ObjFrame objects{};
    RenderFrame frame{};
    LightingFrame lights{};
    MapDepthFrame depth{};
    PaletteFrame palette{};
    uint32_t pixels[240 * 160];
    int lastEdge = -1;
    for (int step = -12; step <= 12; ++step) {
        world.camera.y = MapCoord::fromRaw(1057 - 10 * step);
        world.camera.z = MapCoord::fromRaw(2260 + 30 * step);
        world.Render(frame, lights, depth, &objects);
        checkObjBudget(objects);
        assert(objects.portal.tileCount() == 24);
        buildLightingOutput(lights, palette);
        for (unsigned i = 0; i < objects.actorCount; ++i) objects.oam[i].attr0 = 0x200;
        renderSoftwareFrame(frame, palette, objects, pixels);
        // Track the red floor near the center. The baked wall
        // used to push its far edge down by about ten pixels, then back.
        int edge = 40;
        for (; edge < 90; ++edge) {
            const auto pixel = pixels[240 * edge + 116];
            if ((pixel & 255) > ((pixel >> 8) & 255) + 60) break;
        }
        assert(edge < 90);
        if (lastEdge >= 0) assert(edge >= lastEdge - 2 && edge <= lastEdge + 2);
        lastEdge = edge;
    }
    // A lower approach. C's wall crosses the top of the display and
    // its ceiling is offscreen before the BG handoff. The wall/floor
    // boundary must stay continuous even when it changes hardware layer.
    world.camera.projection.setPitch(SignedAngle{-2821});
    lastEdge = -1;
    for (int step = -6; step <= 7; ++step) {
        world.camera.y = MapCoord::fromRaw(-884 - 9 * step);
        world.camera.z = MapCoord::fromRaw(3151 + 31 * step);
        world.Render(frame, lights, depth, &objects);
        checkObjBudget(objects);
        buildLightingOutput(lights, palette);
        for (unsigned i = 0; i < objects.actorCount; ++i) objects.oam[i].attr0 = 0x200;
        renderSoftwareFrame(frame, palette, objects, pixels);
        // The distant red trim has a 49-point red/green difference
        // with the deeper falloff. A threshold of 60 skips that edge.
        int edge = 24;
        for (; edge < 60; ++edge) {
            const auto pixel = pixels[240 * edge + 116];
            if ((pixel & 255) > ((pixel >> 8) & 255) + 40) break;
        }
        assert(edge < 60);
        if (lastEdge >= 0) assert(edge >= lastEdge - 2 && edge <= lastEdge + 2);
        lastEdge = edge;
    }
}

void assertForwardHandoff() {
    // Distant ornament colors retain their palette separation.
    for (unsigned i = 1; i < 4; ++i)
        assert(backgroundColor(0x45 + 2 * i) != backgroundColor(0x43 + 2 * i));

    // One strafe step from center. Changing billboard bounds used to
    // replace C with the baked view and back during forward travel.
    for (int ticks : {0, 100, 200}) {
        World world;
        for (int i = 0; i < ticks; ++i) world.Tick();
        world.camera.x = WorldX::fromRaw(-32);
        ObjFrame objects{};
        RenderFrame frame{};
        LightingFrame lights{};
        MapDepthFrame depth{};
        // C stays on BG3 as B takes over from A on BG2.
        for (int step = 32; step <= 97; ++step) {
            if (!(step & 1)) world.Tick();
            world.camera.z = MapCoord::fromRaw(step * 32);
            world.Render(frame, lights, depth, &objects);
            checkObjBudget(objects);
            assert(objects.portal.tileCount() == 24);
            assert(lights.rows[80].back.group == lighting::vistaGroup);
            assert(frame.affine[80].bg3Y >= 256 * 256 && frame.affine[80].bg3Y < 320 * 256);
            assert(lights.rows[80].back.lightLevel == 18);
        }
    }
}

void assertPortalHandoff() {
    World world;
    ObjFrame objects{};
    RenderFrame frame{}, reference{};
    LightingFrame lighting{};
    MapDepthFrame depth{};
    world.Render(reference, lighting, depth);
    world.Render(frame, lighting, depth, &objects);
    assert(objects.portal.tileCount() == 24);
    assert(objects.actorCount>0);
    checkObjBudget(objects);
    assert(reference.affine[80].bg3Y >= 192 * 256 && reference.affine[80].bg3Y < 256 * 256);
    assert(frame.affine[80].bg3Y >= 256 * 256 && frame.affine[80].bg3Y < 320 * 256);
    assert(lighting.rows[80].back.lightLevel == 18);
    assert(frame.window[80].win1H == reference.window[80].win1H);
    assert(frame.window[80].win0H != reference.window[80].win0H);

    // A pitched view near B retains its surround and draws C + D in the aperture.
    world.camera.z = MapCoord::fromInteger(13);
    world.camera.x = WorldX::fromInteger(4);
    world.camera.projection.setPitch(SignedAngle{512});
    world.Render(reference, lighting, depth);
    world.Render(frame, lighting, depth, &objects);
    checkObjBudget(objects);
    assert(objects.portal.tileCount() == 12);
    for (int y = 0; y < 160; ++y) {
        const auto& actual = frame.affine[y];
        const auto& original = reference.affine[y];
        if (lighting.rows[y].back.group == lighting::vistaGroup) {
            assert(actual.bg3Pa == original.bg3Pa / 2);
            assert(actual.bg3Y == (original.bg3Y >> 1) + (96 << 8));
            assert(2 * (actual.bg3X + actual.bg3Pa * 120) ==
                   ((original.bg3X + original.bg3Pa * 120) & ~1));
        }
    }

    world.camera.projection.setPitch(SignedAngle{0});
    world.camera.x = WorldX::fromInteger(0);
    // A centered walk with the initial actors must stay live all the
    // way from A through B, including wide views with both panels visible.
    for (auto fov : {angle30, angle60, angle90}) {
        world.camera.projection.setVerticalFov(fov);
        int previous = 0;
        bool onBackground = false;
        for (int z = 4 * 256; z < 34 * 256; z += 32) {
            world.camera.z = MapCoord::fromRaw(z);
            const auto sector = z < 16 * 256 ? 0 : 1;
            assert(rasterizeView(generated::doorway::runtime, world.camera, sector,
                                 frame, lighting, depth, &objects) == 0);
            checkObjBudget(objects);
            const auto wallZ = [&](int lambda) {
                return (z + ((int64_t(lambda) * world.camera.projection.focalDistance) >> 16)
                        + 128) >> 8;
            };
            const int front = wallZ(depth.rows[80].frontQ16);
            const int back = wallZ(depth.rows[80].backQ16);
            if (back == 68) {
                assert(front == 50 && objects.portal.tileCount() == 0);
                onBackground = true;
                continue;
            }
            assert(!onBackground && objects.portal.tileCount() == 24);
            assert((front == 16 || front == 34) && back == 50);
            assert(lighting.rows[80].back.group == lighting::vistaGroup);
            assert(frame.affine[80].bg3Y >= 256 * 256 && frame.affine[80].bg3Y < 320 * 256);
            if (z % (4 * 256) == 0) {
                const int pa = frame.affine[80].bg3Pa;
                assert(pa > 0 && (!previous || pa < previous));
                previous = pa;
            }
            if (fov.raw() == angle30.raw() && z == 4 * 256) {
                // B's lintel still occupies BG3 above the cut.
                bool lintel = false;
                for (int y = 0; y < 80; ++y)
                    lintel |= frame.flags[y] == 3 && wallZ(depth.rows[y].backQ16) == 34;
                assert(lintel);
                assert(objects.wallWordCount > 0);
            }
        }
        assert(onBackground);
    }
}

void assertSoftwarePortals() {
    World world;
    LightingFrame lighting{};
    MapDepthFrame depth{};
    RenderFrame frame{};
    ObjFrame obj{};
    world.camera.projection.setVerticalFov(angle30);
    for (int sector : {0, 1}) {
        world.camera.projection.setPitch(SignedAngle{512});
        world.camera.z = MapCoord::fromInteger(sector ? 23 : 13);
        auto capture = [&](int x) {
            world.camera.x = WorldX::fromRaw(x);
            obj = {};
            assert(!rasterizeView(generated::doorway::runtime, world.camera, sector, frame,
                                  lighting, depth, &obj));
            const auto& p = obj.portal;
            assert(p.tileCount() == (sector ? 24 : 48));
            assert(p.firstTile * 64 == sizeof(generated::assets::tiles));
            unsigned banks = 0;
            for (unsigned i = 0; i < p.tileCount() * 16u; ++i) {
                for (int j = 0; j < 32; j += 8) {
                    uint8_t color = uint8_t(p.words[i] >> j);
                    assert((color & 15) >= 1 && (color & 15) <= 15);
                    banks |= 1u << (color >> 4);
                }
            }
            assert(banks & (1u << 4));
            assert(banks & (1u << 14));
            if (!sector) assert((banks & (1u << 3)) && (banks & (1u << 13)));
            assert(!(banks & ~((1u << 3) | (1u << 4) | (1u << 13) | (1u << 14))));
            return p;
        };
        const auto a = capture(sector ? -1536 : 1024);
        const auto b = capture(sector ? -1408 : 1152);
        assert(std::memcmp(a.words, b.words, 64 * a.tileCount()) != 0);
    }
    // Reusing a frame for a view with no portal must cancel the upload.
    world.camera.z = MapCoord::fromInteger(56);
    rasterizeView(generated::doorway::runtime, world.camera, 3, frame, lighting, depth, &obj);
    assert(obj.portal.tileCount() == 0);
}

// Compare the submitted silhouette to the original source texels at
// exact integer zooms. Decode the gate independently via BG tile data.
void assertActorMasks() {
    const auto& map = generated::doorway::runtime;
    World world;
    auto& cam = world.camera;
    cam.projection.setVerticalFov(angle90);
    Mobj pool[MaxMobjs]{};
    auto& m = pool[0];
    m.active = 1;
    m.type = 1;
    m.state = map.thingTypes[m.type].spawnState;
    m.y = MapCoord::fromRaw(-640);
    const auto& patch =
        map.spritePatches[map.spriteFrames[map.spriteStates[m.state].frame].patches[0]];
    RenderFrame bg{};
    MapDepthFrame depth{};
    LightingFrame light{};
    PaletteFrame pal{};
    uint32_t pixels[240 * 160]{}, blank[240 * 160]{};
    ObjFrame obj{};
    renderSoftwareFrame({}, pal, obj, blank);
    unsigned lost = 0, leaked = 0, visible = 0;
    for (int zoom : {1, 2, 4, 8})
        for (int offset : {-5, -4, -3, 0, 3, 4, 5}) {
            m.z = MapCoord::fromRaw(1024 + 3200 / zoom);
            m.sector = zoom == 1 ? 1 : 0;
            m.x = WorldX::fromInteger(offset);
            rasterizeView(map, cam, 0, bg, light, depth, &obj);
            if (zoom == 2) {
                // An opaque, nearer tread intersects the lower silhouette.
                for (int y = 86; y < 160; ++y)
                    depth.rows[y].frontQ16 = 100;
            }
            SpriteDiagnostics diag{};
            emitActors(map, cam, pool, bg, light, depth, obj, diag, false);
            checkObjBudget(obj);
            assert(!diag.droppedObjects);
            obj.entryCount = obj.actorCount;
            renderSoftwareFrame({}, pal, obj, pixels);
            const int cx = 120 + (offset * 32 * zoom + 5002) / 5 - 1000;
            for (int y = 0; y < 160; ++y)
                for (int x = 0; x < 240; ++x) {
                    const int u = 16 + ((x - cx) * 256 / zoom >> 8),
                              v = 16 + ((y - 80) * 256 / zoom >> 8);
                    bool expected =
                        unsigned(u) < 32 && unsigned(v) < 32 && (patch.rows[v] & (1u << u));
                    if (zoom == 1) {
                        const auto gate = renderLayer(bg, y, 0);
                        const int a = (gate.X + x * gate.PA) >> 8, b = gate.Y >> 8;
                        if (x < gate.left || x >= gate.right)
                            expected = false;
                        else {
                            const int tile = generated::assets::tilemap[b / 8 * 64 + a / 8];
                            if (generated::assets::tiles[tile * 64 + (b & 7) * 8 + (a & 7)])
                                expected = false;
                        }
                    }
                    if (zoom == 2 && y >= 86) expected = false;
                    const bool actual = pixels[y * 240 + x] != blank[y * 240 + x];
                    visible += expected;
                    lost += expected && !actual;
                    leaked += actual && !expected;
                }
        }
    std::printf("Actor mask: %u expected, %u lost, %u leaked\n", visible, lost, leaked);
    assert(visible > 10000 && !lost && !leaked);
}

void assertGeometryReuse() {
    World world;
    GeometryReuse reuse{};
    struct Output {
        RenderFrame bg{};
        LightingFrame light{};
        MapDepthFrame depth{};
        ObjFrame obj{};
        uint32_t pixels[240 * 160];
        void render(World& w, GeometryReuse* cache, bool shadows) {
            w.Render(bg, light, depth, &obj, cache, shadows);
            PaletteFrame palette{};
            buildLightingOutput(light, palette);
            renderSoftwareFrame(bg, palette, obj, pixels);
        }
    } cached, fresh;
    for (int i = 0; i < 60; ++i) {
        if (i == 12) world.camera.z = MapCoord::fromInteger(13);
        if (i == 18) world.camera.x = WorldX::fromInteger(4);
        if (i == 24) world.camera.projection.setPitch(SignedAngle{512});
        if (i == 32) world.camera.projection.setVerticalFov(angle30);
        if (i == 40) world.camera.y = MapCoord::fromInteger(1);
        if (i == 48) world.camera.z = MapCoord::fromInteger(23);
        const bool shadows = i % 3 != 0;
        world.Tick();
        cached.render(world, &reuse, shadows);
        fresh.render(world, nullptr, shadows);
        assert(cached.obj.matrixCount == fresh.obj.matrixCount);
        assert(cached.obj.entryCount == fresh.obj.entryCount);
        assert(!std::memcmp(cached.pixels, fresh.pixels, sizeof(fresh.pixels)));
    }
}

void assertVistaActors() {
    const auto& map = generated::doorway::runtime;
    World world;
    auto& cam = world.camera;
    cam.z = MapCoord::fromInteger(13);
    cam.x = WorldX::fromInteger(4);
    cam.projection.setPitch(SignedAngle{512});
    RenderFrame bg{};
    MapDepthFrame depth{};
    LightingFrame light{};
    PaletteFrame pal{};
    uint32_t pixels[240 * 160]{}, blank[240 * 160]{};
    ObjFrame obj{};
    renderSoftwareFrame({}, pal, obj, blank);
    Mobj pool[MaxMobjs]{};
    auto& m = pool[0];
    m.active = 1;
    m.type = 1;
    m.state = map.thingTypes[m.type].spawnState;
    m.y = MapCoord::fromInteger(-3);
    for (auto fov : {angle30, angle60})
        for (int room : {2, 3}) {
            cam.projection.setVerticalFov(fov);
            m.sector = room;
            m.z = MapCoord::fromInteger(room == 2 ? 40 : 56);
            unsigned seen = 0;
            for (int x = -8; x <= 8; ++x) {
                m.x = WorldX::fromInteger(x);
                rasterizeView(map, cam, 0, bg, light, depth, &obj);
                buildLightingOutput(light, pal);
                SpriteDiagnostics diag{};
                emitActors(map, cam, pool, bg, light, depth, obj, diag, false);
                assert(!diag.droppedObjects);
                obj.entryCount = obj.actorCount;
                renderSoftwareFrame({}, pal, obj, pixels);
                for (int j = 0; j < 160; ++j)
                    for (int i = 0; i < 240; ++i) {
                        if (pixels[j * 240 + i] == blank[j * 240 + i]) continue;
                        ++seen;
                        const auto line = renderLayer(bg, j, 1);
                        assert(line.left <= i && i < line.right);
                        int u = (line.X + line.PA * i) >> 8, v = line.Y >> 8;
                        unsigned tile = ((pal.controls[j].back >> 2) & 3) * 256 +
                                        generated::assets::tilemap[(v / 8) * 64 + u / 8];
                        const unsigned offset = tile - obj.portal.firstTile;
                        assert(offset < obj.portal.tileCount());
                        if (room == 3) {
                            unsigned pixel = (v & 7) * 8 + (u & 7);
                            int bank = (obj.portal.words[16 * offset + pixel / 4] >>
                                        (8 * (pixel & 3) + 4)) &
                                       15;
                            assert(bank == 4 || bank == 14);
                        }
                    }
            }
            assert(seen);
        }
}

void assertShadowWidth() {
    // Look down at the hovering wraith in D. Measure the painted spans,
    // excluding the transparent margins of the affine bounding boxes.
    World world;
    world.camera.z = MapCoord::fromRaw(13216);
    world.camera.projection.setPitch(SignedAngle{-3367});
    world.Tick();
    RenderFrame bg{};
    LightingFrame light{};
    MapDepthFrame depth{};
    ObjFrame obj{};
    world.Render(bg, light, depth, &obj);
    assert(world.spriteDiagnostics.admittedObjects == 1);
    assert(world.spriteDiagnostics.shadows == 1);
    PaletteFrame palette{};
    buildLightingOutput(light, palette);
    uint32_t full[240 * 160], actor[240 * 160], empty[240 * 160];
    obj.entryCount = obj.actorCount;
    renderSoftwareFrame(bg, palette, obj, full);
    --obj.entryCount;
    renderSoftwareFrame(bg, palette, obj, actor);
    obj.entryCount = 0;
    renderSoftwareFrame(bg, palette, obj, empty);
    auto width = [](const uint32_t* a, const uint32_t* b) {
        int left = 240, right = -1;
        for (int i = 0; i < 240 * 160; ++i) {
            if (a[i] == b[i]) continue;
            if (i % 240 < left) left = i % 240;
            if (i % 240 > right) right = i % 240;
        }
        return right - left + 1;
    };
    const int body = width(actor, empty), disc = width(full, actor);
    assert(disc > 32 && disc >= body - 4 && disc <= body + 4);
}

void assertResourceDrops() {
    World world;
    Mobj pool[MaxMobjs]{};
    for (auto& m : pool) {
        m.active = 1;
        m.sector = 0;
        m.z = MapCoord::fromInteger(14);
        m.y = MapCoord::fromInteger(-2);
        m.type = 1;
        m.state = generated::doorway::thingTypes[1].spawnState;
    }
    world.camera.projection.setVerticalFov(angle90);
    RenderFrame frame{};
    LightingFrame lights{};
    MapDepthFrame depth{};
    ObjFrame objects{};
    const auto& map = generated::doorway::runtime;
    rasterizeView(map, world.camera, 0, frame, lights, depth, &objects);
    const auto walls = objects;
    SpriteDiagnostics diag{};
    emitActors(map, world.camera, pool, frame, lights, depth, objects, diag, false);
    assert(diag.lineDrops && diag.lineDrops + diag.admittedObjects == MaxMobjs);
    assert(objects.matrixCount == walls.matrixCount + 1);
    assert(objects.entryCount == walls.entryCount + diag.admittedObjects);
    assert(objects.wallWordCount == walls.wallWordCount);
    for (unsigned i = 0; i < walls.entryCount; ++i)
        assert(!std::memcmp(objects.oam + objects.actorCount + i, walls.oam + i, 6));
    checkObjBudget(objects);

    // A late subject and focus take the two remaining slots. The nearer
    // focus must still precede the subject, including on equal-depth ties.
    auto priority = walls;
    pool[30].x = WorldX::fromInteger(-1);
    pool[31].x = WorldX::fromInteger(1);
    const SpritePlan plan{31, 30, uint8_t(MaxObjEntries - walls.entryCount - 2), 96};
    emitActors(map, world.camera, pool, frame, lights, depth, priority, diag, true, plan);
    assert(diag.admittedObjects == 2 && diag.entryDrops == MaxMobjs - 2 && !diag.shadows);
    assert(priority.entryCount + plan.overlayEntries == MaxObjEntries);
    assert(diag.peakCycles <= ObjScanlineCycles);
    auto expected = walls;
    for (int i = 0; i < 30; ++i) pool[i].active = false;
    SpriteDiagnostics reference{};
    emitActors(map, world.camera, pool, frame, lights, depth, expected, reference, false);
    assert(diag.peakCycles == reference.peakCycles + plan.overlayCycles);
    assert(priority.actorCount == expected.actorCount);
    for (int i = 0; i < expected.entryCount; ++i)
        assert(!std::memcmp(priority.oam + i, expected.oam + i, 6));

}
}

int main() {
    checkCameraMotion();
    checkTurnTrack();
    {
        using namespace spatial;
        constexpr Body body{128,1088,64,64};
        assert(sample(0,1024,1024).floor == -2048);
        assert(sample(0,3072,3200).floor == -2432);
        assert(sample(0,3000,3600).ceiling == 1856);
        assert(sample(2,8704,10752).floor == -1344);
        assert(sample(2,8705,8705).floor == -1663);
        assert(sample(3,12801,12801).ceiling == 2303);
        Point p{0,-2048,5248,1};
        assert(!step(p,body,0,32) && p.z == 5248);
        assert(step(p,{128,1088,128,64},0,32) && p.y == -1920);
        assert(!step(p,body,0,-32));
        p = {0,-2048,4064,0};
        assert(step(p,body,0,32) && p.sector == 1);
        assert(step(p,body,0,-32) && p.sector == 0);
        assert(!fits({900,-2048,4064,0},body));
        assert(!fits({0,0,4064,0},body));
        assert(clearSegment({0,0,3000,0},{0,0,9000,2}));
        assert(!clearSegment({1200,0,3000,0},{1200,0,9000,2}));
        assert(!clearSegment({0,1950,3000,0},{0,1950,3700,0}));
    }

    {
        TicClock clock;
        Input input;
        World world;
        for (auto key : {event::Key::Up, event::Key::Right, event::Key::R, event::Key::Select})
            input.Respond({event::EventType::KeyDown, key});
        clock.advance(3);
        assert(clock.consume());
        world.Tick(input.command());
        assert(clock.consume());
        world.Tick(input.command());
        assert(!clock.consume());
        clock.advance(3);
        while (clock.consume()) world.Tick(input.command());
        assert(world.camera.z.raw() == 1024 + 3 * 64);
        assert(world.camera.x.raw() == 192 && world.camera.y.raw() == 192);
        assert(world.camera.projection.verticalFov == angle90);
        input.Respond({event::EventType::KeyDown, event::Key::Start});
        world.Tick(input.command());
        assert(world.camera.z == World{}.camera.z);
        assert(!input.command().reset);
    }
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
    for (unsigned sector : {10u, 14u, 24u, 28u}) {
        for (unsigned d = 1; d <= lighting::farDepthQ8; ++d)
            assert(lighting::level(sector, d) <= lighting::level(sector, d - 1));
        assert(lighting::level(sector, 0) >= lighting::level(sector, lighting::farDepthQ8) + 13);
    }
    assert(darkenColor(0x7fffu, 8) == 0x4210u);
    assertPortalLighting(10, 0, 25, 6, 0);
    // The first doorway fills the screen here. The two live slots now
    // contain rooms B and C even though the player is still in A.
    assertPortalLighting(14, 0, 6, 18, 0);
    assertPortalLighting(28, 1, 14, 18, 0);
    assertPortalLighting(32, 1, 18, 9, 0x00c8);
    assertPortalLighting(43, 2, 25, 9, 0x00c8);
    assertHorizontalResponse();
    assertSpritePointProjection();
    assertBillboardRotations();
    assertIndependentOam();
    assertMobjLifecycle();
    assertWorldMobjTiming();
    assertSoftwareObjSemantics();
    assertStrafeProjection();
    assertDoorwaySeams();
    assertForwardHandoff();
    assertPitchedFloorContinuity();
    assertPortalHandoff();
    assertSoftwarePortals();
    assertTileStreams();
    assertSideWalls();
    assertResourceDrops();
    assertShadowWidth();
    assertActorMasks();
    assertVistaActors();
    assertGeometryReuse();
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

    const auto& door = generated::doorway::runtime;
    assert(locateSector(door, MapCoord::fromInteger(0), MapCoord::fromInteger(12)) == 0);
    assert(locateSector(door, MapCoord::fromInteger(0), MapCoord::fromInteger(20)) == 1);
    RenderFrame rasterFrame{};
    LightingFrame rasterLighting{};
    MapDepthFrame rasterDepth{};
    assert(rasterizeView(door, camera, 0, rasterFrame, rasterLighting,
                         rasterDepth) == 0);
    assert(rasterLighting.rows[160].front.group == InvalidLightingGroup);
    assert(rasterLighting.rows[160].back.group == InvalidLightingGroup);
    const auto doorFront = renderLayer(rasterFrame, 80, 0);
    const auto doorBack = renderLayer(rasterFrame, 80, 1);
    assert(rasterFrame.flags[80] == 3);
    assert(doorFront.PA < doorBack.PA);

    const int xPositions[] = {
        -16, -8, 0, 8, 16};
    const int yPositions[] = {-7, 0, 7};
    const int zPositions[] = {4, 12, 15, 17, 28, 32, 43, 49};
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
                            WorldX::fromInteger(x),
                            // The rising floor is above -7 in the far rooms.
                            MapCoord::fromInteger(z >= 32 && y == -7 ? -3 : y),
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
    MapDepthFrame depth{};
    world.Render(frame, lighting, depth);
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

    Input input;
    input.Respond({event::EventType::KeyDown, event::Key::Up});
    for (int tick = 0; tick < 47; ++tick) world.Tick(input.command());
    assert(world.camera.z == MapCoord::fromRaw(4032));
    world.Render(frame, lighting, depth);
    assert(world.diagnostics.emptyRows == 0);
    world.Tick(input.command());
    assert(world.camera.z == MapCoord::fromInteger(16));
    assert(world.diagnostics.currentSector == 1);
    world.Render(frame, lighting, depth);
    assert(world.diagnostics.emptyRows == 0);
    for (int tick = 0; tick < 12; ++tick) world.Tick(input.command());
    assert(world.camera.z == MapCoord::fromInteger(19));
    for (int tick = 0; tick < 4; ++tick) world.Tick(input.command());
    assert(world.camera.z == MapCoord::fromInteger(20));
    assert(world.diagnostics.currentSector == 1);
    assert(world.diagnostics.stackTransitions == 1);
    input.Respond({event::EventType::KeyUp, event::Key::Up});
    input.Respond({event::EventType::KeyDown, event::Key::Down});
    for (int tick = 0; tick < 15; ++tick) world.Tick(input.command());
    assert(world.camera.z == MapCoord::fromRaw(4160));
    world.Render(frame, lighting, depth);
    assert(world.diagnostics.emptyRows == 0);
    world.Tick(input.command());
    assert(world.camera.z == MapCoord::fromInteger(16));
    assert(world.diagnostics.currentSector == 0);
    world.Render(frame, lighting, depth);
    assert(world.diagnostics.emptyRows == 0);
    world.Tick(input.command());
    assert(world.camera.z == MapCoord::fromRaw(4032));
    world.Render(frame, lighting, depth);
    assert(world.diagnostics.emptyRows == 0);
    input.Respond({event::EventType::KeyUp, event::Key::Down});

    input.Respond({event::EventType::KeyDown, event::Key::L});
    world.Tick(input.command());
    assert(world.camera.y == MapCoord::fromRaw(-64));
    input.Respond({event::EventType::KeyDown, event::Key::R});
    input.Respond({event::EventType::KeyDown, event::Key::Start});
    world.Tick(input.command());
    assert(world.camera.x == WorldX::fromInteger(0));
    assert(world.camera.y == MapCoord::fromInteger(0));
    assert(world.camera.z == MapCoord::fromInteger(4));
    assert(world.diagnostics.currentSector == 0);
    input.Respond({event::EventType::KeyUp, event::Key::Start});
    input.Respond({event::EventType::KeyUp, event::Key::L});
    input.Respond({event::EventType::KeyUp, event::Key::R});

    input.Respond({event::EventType::KeyDown, event::Key::Select});
    world.Tick(input.command());
    assert(world.camera.projection.verticalFov == angle90);
    input.Respond({event::EventType::KeyUp, event::Key::Select});
    input.Respond({event::EventType::KeyDown, event::Key::B});
    world.Tick(input.command());
    assert(world.camera.projection.pitch.raw() == 0x00b6);
    return 0;
}
