#include "Sprites.hpp"

#include <climits>

#include "World.hpp"
#include "Lighting.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "game/generated/doorway_map.gen.hpp"
#include "math/division.hpp"
#include "system/Optimize.hpp"
#include "math/trig.hpp"
#if defined(SYS_GBA)
#include "system/System.hpp"
#else
#define IWRAM_CODE
#endif

namespace {
struct Vec3 {
    int32_t x, y, z;
};

struct VisiblePrimitive {
    ObjAffine affine;
    int32_t lambdaQ16;
    int32_t centerXQ8;
    int32_t centerYQ8;
    int16_t left;
    int16_t top;
    uint8_t width;
    uint8_t height;
    uint16_t tileIndex;
    int8_t lightOffset;
    uint8_t shape;
    uint8_t size;
    uint8_t doubleSize;
    uint8_t clipped;
    MobjId mobj;
    uint8_t face;
    uint8_t paletteBank = 0;
};

struct VisibleMobj {
    int32_t nearestDepthQ8;
    MobjId id;
    uint8_t primitiveCount;
    uint8_t reserved[2];
};

struct SpriteBuildScratch {
    VisibleMobj visibleMobjs[MaxMobjs];
    VisiblePrimitive projected[MaxMobjs][3];
    const VisiblePrimitive* visiblePrimitives[MaxVisiblePrimitives];
};

EWRAM_BSS SpriteBuildScratch spriteBuildScratch{};

__attribute__((always_inline)) inline int32_t roundShift(int64_t value, unsigned bits) {
    // Products here have headroom for the half-unit bias. Arithmetic
    // shift rounds down, so subtract one for negative half-way cases.
    const int64_t bias = (1 << (bits - 1)) - int(value < 0);
    return fixed::clampI64((value + bias) >> bits);
}

__attribute__((always_inline)) inline int32_t cameraDepth(const Camera& camera, const Vec3& point) {
    const int32_t dy = point.y - camera.y.raw();
    const int32_t dz = point.z - camera.z.raw();
    return roundShift(int64_t(dy) * camera.projection.forwardY +
                      int64_t(dz) * camera.projection.forwardZ, 18);
}

__attribute__((always_inline)) inline bool
projectPoint(const Camera& camera, const Vec3& point, ProjectedPoint& projected) {
    return projectWorldPoint(camera, WorldX::fromRaw(point.x),
                             MapCoord::fromRaw(point.y),
                             MapCoord::fromRaw(point.z), projected);
}

__attribute__((noinline)) bool objShapeSize(uint8_t width, uint8_t height, uint8_t& shape, uint8_t& size) {
    if (width == height) {
        shape = 0;
        if (width == 8) size = 0;
        else if (width == 16) size = 1;
        else if (width == 32) size = 2;
        else if (width == 64) size = 3;
        else return false;
        return true;
    }
    if (width > height) {
        shape = 1;
        if (width == 16 && height == 8) size = 0;
        else if (width == 32 && height == 8) size = 1;
        else if (width == 32 && height == 16) size = 2;
        else if (width == 64 && height == 32) size = 3;
        else return false;
        return true;
    }
    shape = 2;
    if (width == 8 && height == 16) size = 0;
    else if (width == 8 && height == 32) size = 1;
    else if (width == 16 && height == 32) size = 2;
    else if (width == 32 && height == 64) size = 3;
    else return false;
    return true;
}

IWRAM_CODE GBA_OPTIMIZE("Os") bool buildPlane(const Camera& camera, const bsp::SpritePatch& patch,
                           const Vec3& center, const Vec3& uHalf, const Vec3& vHalf,
                           MobjId mobj, uint8_t face, int8_t lightOffset,
                           VisiblePrimitive& result) {
    // All patch axes are world-aligned. Depth is independent of X,
    // so only the nearest YZ corner needs the near-plane test.
    const int dy = __builtin_abs(uHalf.y) + __builtin_abs(vHalf.y);
    const int dz = __builtin_abs(uHalf.z) + __builtin_abs(vHalf.z);
    const Vec3 closest{center.x, center.y + (camera.projection.forwardY < 0 ? dy : -dy),
                       center.z - dz};
    if (cameraDepth(camera, closest) <= ObjNearDepthQ8) return false;

    ProjectedPoint projectedCenter{}, projectedU{}, projectedV{};
    if (!projectPoint(camera, center, projectedCenter) ||
        !projectPoint(camera, {center.x + uHalf.x, center.y + uHalf.y,
                               center.z + uHalf.z}, projectedU) ||
        !projectPoint(camera, {center.x + vHalf.x, center.y + vHalf.y,
                               center.z + vHalf.z}, projectedV))
        return false;

    uint8_t shape = 0, size = 0;
    if (patch.width == 32 && patch.height == 32) size = 2;
    else if (!objShapeSize(patch.width, patch.height, shape, size)) return false;
    const int32_t halfWidth = patch.width / 2;
    const int32_t halfHeight = patch.height / 2;
    // Legal patch sizes are powers of two. The Q16 ratio cancels
    // exactly against the final Q8 rounding, even for a negative axis.
    static constexpr uint8_t shifts[] = {2, 3, 4, 0, 5};
    const auto axis = [](int delta, int half) __attribute__((always_inline)) {
        const int bias = half / 2 - int(delta < 0);
        return (delta + bias) >> shifts[half / 8];
    };
    const int32_t a = axis(projectedU.xQ8 - projectedCenter.xQ8, halfWidth);
    const int32_t c = axis(projectedU.yQ8 - projectedCenter.yQ8, halfWidth);
    const int32_t b = axis(projectedV.xQ8 - projectedCenter.xQ8, halfHeight);
    const int32_t d = axis(projectedV.yQ8 - projectedCenter.yQ8, halfHeight);
    const int64_t determinant = int64_t(a) * d - int64_t(b) * c;
    if (determinant == 0) return false;
    const int32_t pa = normalizedRatioQ16(d, determinant);
    const int32_t pb = normalizedRatioQ16(-b, determinant);
    const int32_t pc = normalizedRatioQ16(-c, determinant);
    const int32_t pd = normalizedRatioQ16(a, determinant);
    if (pa < INT16_MIN || pa > INT16_MAX || pb < INT16_MIN || pb > INT16_MAX ||
        pc < INT16_MIN || pc > INT16_MAX || pd < INT16_MIN || pd > INT16_MAX)
        return false;

    if (a == INT32_MIN || b == INT32_MIN || c == INT32_MIN || d == INT32_MIN)
        return false;
    const int64_t extentX = int64_t(a < 0 ? -a : a) * halfWidth +
                            int64_t(b < 0 ? -b : b) * halfHeight;
    const int64_t extentY = int64_t(c < 0 ? -c : c) * halfWidth +
                            int64_t(d < 0 ? -d : d) * halfHeight;
    const bool doubleSize = extentX * 2 > int64_t(patch.width) * 256 ||
                            extentY * 2 > int64_t(patch.height) * 256;
    const int32_t boundWidth = patch.width * (doubleSize ? 2 : 1);
    const int32_t boundHeight = patch.height * (doubleSize ? 2 : 1);
    const int32_t centerX = roundShift(projectedCenter.xQ8, 8);
    const int32_t centerY = roundShift(projectedCenter.yQ8, 8);
    const int32_t left = centerX - boundWidth / 2;
    const int32_t top = centerY - boundHeight / 2;
    if (left >= 240 || top >= 160 || left + boundWidth <= 0 || top + boundHeight <= 0)
        return false;

    result = {{int16_t(pa), int16_t(pb), int16_t(pc), int16_t(pd)},
              fixedRatioQ16(projectedCenter.depthQ8,
                            camera.projection.focalDistance),
              projectedCenter.xQ8, projectedCenter.yQ8,
              int16_t(left), int16_t(top), uint8_t(boundWidth),
              uint8_t(boundHeight), patch.tileIndex, lightOffset, shape, size,
              uint8_t(doubleSize),
              uint8_t(extentX > int64_t(patch.width) * 256 ||
                      extentY > int64_t(patch.height) * 256),
              mobj, face};
    return true;
}

// A billboard is parallel to the camera's right axis. Both endpoints of
// the horizontal basis have the same depth and screen Y. For 32x32 art
// the forward matrix is triangular and its columns are simple shifts.
IWRAM_CODE __attribute__((noinline)) GBA_OPTIMIZE("Os") bool
billboard32(const Camera& camera, const bsp::SpritePatch& patch, const Vec3& center, int halfX,
            int halfY, MobjId id, VisiblePrimitive& result) {
    ProjectedPoint p, q;
    if (!projectPoint(camera, center, p)) return false;
    const int x = roundShift(p.xQ8, 8), y = roundShift(p.yQ8, 8);
    if (x <= -32 || x >= 272 || y <= -32 || y >= 192) return false;
    if (cameraDepth(camera, {center.x, center.y + halfY, center.z}) <= ObjNearDepthQ8 ||
        !projectPoint(camera, {center.x, center.y - halfY, center.z}, q))
        return false;
    const int right =
        roundShift(int64_t(camera.projection.focalDistance) *
                       fixedRatioQ16(center.x - camera.x.raw() + halfX, p.depthQ8),
                   16) +
        (120 << 8);
    const int a = roundShift(right - p.xQ8, 4);
    const int b = roundShift(q.xQ8 - p.xQ8, 4);
    const int d = roundShift(q.yQ8 - p.yQ8, 4);
    if (!a || !d) return false;
    int width = a + (b < 0 ? -b : b), height = d < 0 ? -d : d;
    bool twice = width > 256 || height > 256;
    int half = twice ? 32 : 16;
    if (x <= -half || x >= 240 + half || y <= -half || y >= 160 + half) return false;
    const int64_t det = int64_t(a) * d;
    const int pa = normalizedRatioQ16(d, det), pd = normalizedRatioQ16(a, det);
    const int pb = b ? normalizedRatioQ16(-b, det) : 0;
    if (pa < int(INT16_MIN) || pa > INT16_MAX || pb < int(INT16_MIN) || pb > INT16_MAX ||
        pd < int(INT16_MIN) || pd > INT16_MAX)
        return false;
    result = {{int16_t(pa), int16_t(pb), 0, int16_t(pd)},
              fixedRatioQ16(p.depthQ8, camera.projection.focalDistance),
              p.xQ8,
              p.yQ8,
              int16_t(x - half),
              int16_t(y - half),
              uint8_t(half * 2),
              uint8_t(half * 2),
              patch.tileIndex,
              0,
              0,
              2,
              uint8_t(twice),
              uint8_t(width > 512 || height > 512),
              id,
              0};
    return true;
}

// Each admitted face changes the line cost at most twice. Keep sorted
// boundaries, splitting at the candidate's endpoints, even on rejection.
// There can be at most three faces per object plus the row-160 sentinel.
struct Band {
    unsigned short row, cost;
};
struct LineBudget {
    Band bands[2 + 6 * MaxMobjs];
    unsigned last;
    unsigned split(int row) {
        unsigned i = 0;
        while (bands[i].row < row) ++i;
        if (bands[i].row != row) {
            ++last;
            for (unsigned j = last; j > i; --j) bands[j] = bands[j - 1];
            bands[i] = {uint16_t(row), bands[i - 1].cost};
        }
        return i;
    }
    // All three faces must fit together. Roll back earlier charges on failure.
    // The uncommon over-budget path can run from ROM.
    __attribute__((noinline)) bool reserve(const VisiblePrimitive* p, int n) {
        for (int i = 0; i < n; ++i) {
            const auto& a = p[i];
            const int y0 = a.top < 0 ? 0 : a.top;
            const int y1 = a.top + a.height > 160 ? 160 : a.top + a.height;
            const unsigned cost = 10 + 2 * a.width;
            const unsigned begin = split(y0), end = split(y1);
            for (unsigned j = begin; j < end; ++j) {
                if (bands[j].cost + cost > ObjScanlineCycles) {
                    for (int k = 0; k < i; ++k) {
                        const auto& b = p[k];
                        for (unsigned m = 0; m < last; ++m)
                            if (bands[m].row >= b.top && bands[m].row < b.top + b.height)
                                bands[m].cost -= 10 + 2 * b.width;
                    }
                    return false;
                }
            }
            for (unsigned j = begin; j < end; ++j) bands[j].cost += cost;
        }
        return true;
    }
};
EWRAM_BSS static LineBudget budget;

uint8_t buildMobjPrimitives(const bsp::MapData& map, const Camera& camera,
                            const Mobj& mobj, MobjId id,
                            VisiblePrimitive (&output)[3]) {
    if (!mobj.active || mobj.type >= map.thingTypes.count ||
        mobj.state >= map.spriteStates.count)
        return 0;
    const auto& type = map.thingTypes[mobj.type];
    const auto& state = map.spriteStates[mobj.state];
    if (state.frame >= map.spriteFrames.count) return 0;
    const auto& frame = map.spriteFrames[state.frame];
    if (frame.kind != type.kind) return 0;

    const int32_t halfX = type.sizeXQ8 / 2;
    const int32_t halfY = type.sizeYQ8 / 2;
    const int32_t halfZ = type.sizeZQ8 / 2;
    const Vec3 modelCenter{mobj.x.raw(), mobj.y.raw() + halfY, mobj.z.raw()};
    if (type.kind == bsp::ThingKind::Billboard) {
        const uint8_t rotation = frame.patchCount == 8 ? billboardRotation(camera, mobj) : 0;
        if (rotation >= frame.patchCount || frame.patches[rotation] >= map.spritePatches.count)
            return 0;
        const auto& patch = map.spritePatches[frame.patches[rotation]];
        if (patch.width == 32 && patch.height == 32)
            return billboard32(camera, patch, modelCenter, halfX, halfY, id, output[0])
                       ? 1
                       : 0;
        return buildPlane(camera, patch, modelCenter, {halfX, 0, 0}, {0, -halfY, 0}, id, 0,
                          0, output[0])
                   ? 1
                   : 0;
    }

    if (frame.patchCount != 6) return 0;
    const Vec3 centers[6] = {
        {modelCenter.x + halfX, modelCenter.y, modelCenter.z},
        {modelCenter.x - halfX, modelCenter.y, modelCenter.z},
        {modelCenter.x, modelCenter.y + halfY, modelCenter.z},
        {modelCenter.x, modelCenter.y - halfY, modelCenter.z},
        {modelCenter.x, modelCenter.y, modelCenter.z + halfZ},
        {modelCenter.x, modelCenter.y, modelCenter.z - halfZ},
    };
    const bool visible[6] = {
        camera.x.raw() > centers[0].x,
        camera.x.raw() < centers[1].x,
        camera.y.raw() > centers[2].y,
        camera.y.raw() < centers[3].y,
        camera.z.raw() > centers[4].z,
        camera.z.raw() < centers[5].z,
    };
    const Vec3 uHalf[6] = {
        {0, 0, halfZ}, {0, 0, -halfZ}, {halfX, 0, 0},
        {halfX, 0, 0}, {halfX, 0, 0}, {halfX, 0, 0},
    };
    const Vec3 vHalf[6] = {
        {0, -halfY, 0}, {0, -halfY, 0}, {0, 0, halfZ},
        {0, 0, -halfZ}, {0, -halfY, 0}, {0, -halfY, 0},
    };
    const int8_t lightOffset[6] = {-1, -1, 2, -4, 0, 0};
    uint8_t count = 0;
    for (uint8_t face = 0; face < 6; ++face) {
        if (!visible[face] || frame.patches[face] >= map.spritePatches.count) continue;
        if (buildPlane(camera, map.spritePatches[frame.patches[face]], centers[face],
                       uHalf[face], vHalf[face], id, face,
                       lightOffset[face], output[count]))
            ++count;
    }
    return count;
}

bool primitiveNearer(const VisiblePrimitive& left, const VisiblePrimitive& right) {
    if (left.lambdaQ16 != right.lambdaQ16) return left.lambdaQ16 < right.lambdaQ16;
    if (left.mobj != right.mobj) return left.mobj < right.mobj;
    return left.face < right.face;
}
}

// Keep a single fast copy. Inlining the projection into the plane
// builder's helpers can put a second copy in slower external memory.
IWRAM_CODE __attribute__((noinline)) bool
projectWorldPoint(const Camera& camera, WorldX x, MapCoord y, MapCoord z, ProjectedPoint& result) {
    const int32_t dx = x.raw() - camera.x.raw();
    const int32_t dy = y.raw() - camera.y.raw();
    const int32_t dz = z.raw() - camera.z.raw();
    const int32_t depth = roundShift(
        int64_t(dy) * camera.projection.forwardY +
        int64_t(dz) * camera.projection.forwardZ, 18);
    if (depth <= ObjNearDepthQ8) return false;
    const int32_t up = roundShift(
        int64_t(dy) * camera.projection.upY +
        int64_t(dz) * camera.projection.upZ, 18);
    const int32_t lateralRatioQ16 = fixedRatioQ16(dx, depth);
    const int32_t upRatioQ16 = fixedRatioQ16(up, depth);
    result.xQ8 = fixed::saturatingAdd(120 << 8, roundShift(
        int64_t(camera.projection.focalDistance) * lateralRatioQ16, 16));
    result.yQ8 = fixed::saturatingSub(80 << 8, roundShift(
        int64_t(camera.projection.focalDistance) * upRatioQ16, 16));
    result.depthQ8 = depth;
    return true;
}

uint8_t billboardRotation(const Camera& camera, const Mobj& mobj) {
    const uint16_t view = uint16_t(_cordic_atan2(
        camera.z.raw() - mobj.z.raw(), camera.x.raw() - mobj.x.raw()));
    const uint16_t relative = uint16_t(view - mobj.facing.raw());
    return uint8_t(((uint32_t(relative) + 0x1000u) >> 13) & 7u);
}

IWRAM_CODE GBA_OPTIMIZE("Os")
void buildObjFrame(const bsp::MapData& map, const Camera& camera,
                   const Mobj (&mobjs)[MaxMobjs], ObjFrame& frame,
                   SpriteDiagnostics& diagnostics) {
    diagnostics = {};
    frame.primitiveCount = 0;
    frame.matrixCount = 0;
    frame.wallWordCount = 0;
    unsigned maxCycles = WallCycles;

    uint8_t visibleCount = 0;
    for (MobjId id = 0; id < MaxMobjs; ++id) {
        if (!mobjs[id].active) continue;
        ++diagnostics.activeMobjs;
        auto& primitives = spriteBuildScratch.projected[id];
        const uint8_t primitiveCount = buildMobjPrimitives(
            map, camera, mobjs[id], id, primitives);
        if (primitiveCount == 0) continue;
        ++diagnostics.visibleObjects;
        int32_t nearest = INT32_MAX;
        for (uint8_t primitive = 0; primitive < primitiveCount; ++primitive) {
            maxCycles += 10 + 2 * primitives[primitive].width;
            const int32_t depth = roundShift(int64_t(primitives[primitive].lambdaQ16) *
                                             camera.projection.focalDistance, 16);
            if (depth < nearest) nearest = depth;
            const auto sector = mobjs[id].sector;
            const unsigned base = sector < map.sectors.count ? map.sectors[sector].lightLevel : 0;
            const int bank = int(lighting::objBank(lighting::level(base, depth))) +
                             primitives[primitive].lightOffset;
            primitives[primitive].paletteBank = uint8_t(bank < 2 ? 2 : bank > 15 ? 15 : bank);
        }
        VisibleMobj candidate{nearest, id, primitiveCount, {0, 0}};
        uint8_t position = visibleCount;
        while (position > 0) {
            const auto& previous = spriteBuildScratch.visibleMobjs[position - 1];
            if (previous.nearestDepthQ8 < candidate.nearestDepthQ8 ||
                (previous.nearestDepthQ8 == candidate.nearestDepthQ8 &&
                 previous.id < candidate.id))
                break;
            spriteBuildScratch.visibleMobjs[position] = previous;
            --position;
        }
        spriteBuildScratch.visibleMobjs[position] = candidate;
        ++visibleCount;
    }

    // Even a partially clipped affine sprite is charged its full bound.
    // The sum of unclipped widths is an upper bound for any one row.
    // Construct the interval budget only when that proof fails.
    frame.spriteCycleBound = uint16_t(maxCycles);
    const bool guaranteed = maxCycles <= ObjScanlineCycles;
    if (!guaranteed) {
        budget.last = 1;
        budget.bands[0] = {0, WallCycles};
        budget.bands[1] = {160, 0};
    }
    uint8_t admittedCount = 0;
    for (uint8_t candidateIndex = 0; candidateIndex < visibleCount; ++candidateIndex) {
        const auto candidate = spriteBuildScratch.visibleMobjs[candidateIndex];
        const auto& primitives = spriteBuildScratch.projected[candidate.id];
        const uint8_t primitiveCount = candidate.primitiveCount;
        const bool fits = admittedCount + primitiveCount <= MaxVisiblePrimitives - WallSlots &&
                          (guaranteed || budget.reserve(primitives, primitiveCount));
        if (!fits) {
            ++diagnostics.droppedObjects;
            continue;
        }
        for (uint8_t primitive = 0; primitive < primitiveCount; ++primitive)
            spriteBuildScratch.visiblePrimitives[admittedCount++] = &primitives[primitive];
    }

    for (uint8_t i = 1; i < admittedCount; ++i) {
        const auto primitive = spriteBuildScratch.visiblePrimitives[i];
        uint8_t position = i;
        while (
            position > 0 &&
            primitiveNearer(*primitive, *spriteBuildScratch.visiblePrimitives[position - 1])) {
            spriteBuildScratch.visiblePrimitives[position] =
                spriteBuildScratch.visiblePrimitives[position - 1];
            --position;
        }
        spriteBuildScratch.visiblePrimitives[position] = primitive;
    }

    for (uint8_t index = 0; index < admittedCount; ++index) {
        const auto& primitive = *spriteBuildScratch.visiblePrimitives[index];
        auto& entry = frame.oam[index];
        entry.attr0 = uint16_t((primitive.top & 0x00ff) | 0x0100 |
            (primitive.doubleSize ? 0x0200 : 0) | (uint16_t(primitive.shape) << 14));
        entry.attr1 = uint16_t((primitive.left & 0x01ff) |
            (uint16_t(index) << 9) | (uint16_t(primitive.size) << 14));
        entry.attr2 = uint16_t(primitive.tileIndex |
            (uint16_t(primitive.paletteBank) << 12) | (1u << 10));
        frame.oam[index * 4 + 0].affine = primitive.affine.pa;
        frame.oam[index * 4 + 1].affine = primitive.affine.pb;
        frame.oam[index * 4 + 2].affine = primitive.affine.pc;
        frame.oam[index * 4 + 3].affine = primitive.affine.pd;
        frame.primitives[index] = {primitive.lambdaQ16, primitive.centerXQ8,
                                   primitive.centerYQ8, index, {0, 0, 0}};
        diagnostics.clippedPrimitives = uint16_t(
            diagnostics.clippedPrimitives + primitive.clipped);
    }
    frame.primitiveCount = admittedCount;
    frame.matrixCount = admittedCount;
    diagnostics.visiblePrimitives = admittedCount;
}

IWRAM_CODE GBA_OPTIMIZE("Os")
void finalizeObjPriorities(const RenderFrame& mapFrame,
                           const MapDepthFrame& depthFrame, ObjFrame& objFrame) {
    for (uint8_t primitiveIndex = 0;
         primitiveIndex < objFrame.primitiveCount; ++primitiveIndex) {
        const auto& primitive = objFrame.primitives[primitiveIndex];
        int32_t x = roundShift(primitive.centerXQ8, 8);
        int32_t y = roundShift(primitive.centerYQ8, 8);
        if (x < 0) x = 0;
        else if (x > 239) x = 239;
        if (y < 0) y = 0;
        else if (y > 159) y = 159;
        uint8_t priority = 1;
        const MapDepthLine& depths = depthFrame.rows[y];
        if (depths.frontQ16 > 0 && x >= renderLeft(mapFrame, y, 0) &&
            x < renderRight(mapFrame, y, 0) &&
            primitive.lambdaQ16 >= depths.frontQ16)
            priority = 2;
        if (depths.backQ16 > 0 && x >= renderLeft(mapFrame, y, 1) &&
            x < renderRight(mapFrame, y, 1) &&
            primitive.lambdaQ16 >= depths.backQ16)
            priority = 3;
        auto& entry = objFrame.oam[primitive.entryIndex];
        entry.attr2 = uint16_t((entry.attr2 & ~(3u << 10)) |
                               (uint16_t(priority) << 10));
    }
}

namespace {
namespace planes = generated::assets::roomPlanes;

// Project the center and half-width of a 16-unit cross-section in Q8.
struct Section {
    int x, y, half;
};

IWRAM_CODE GBA_OPTIMIZE("Os") __attribute__((noinline))
Section projectSection(const Camera& camera, const bsp::Vertex& v) {
    const auto& p = camera.projection;
    const int dy = v.y - camera.y.raw(), dz = v.z - camera.z.raw();
    const int depth = roundShift((int64_t(dy) * p.forwardY) + (int64_t(dz) * p.forwardZ), 18);
    const int up = roundShift((int64_t(dy) * p.upY) + (int64_t(dz) * p.upZ), 18);
    if (depth <= ObjNearDepthQ8)
        return {};
    const int scale = fixedRatioQ16(p.focalDistance, depth);
    return {(120 << 8) - roundShift((int64_t(camera.x.raw()) * scale), 16),
            (80 << 8) - roundShift((int64_t(up) * scale), 16), scale >> 5};
}

// a and b are the top and bottom of a texture in screen space, Q8.
// Map the center line with shear, and let prewarped texels give the slope
// its taper. Both sloped patches have the near edge at texture V = 0.
bool place(ObjFrame& frame, int index, Section a, Section b, int tile, bool wall, int& cost) {
    // Test the projected surface before rounding up to the hardware
    // bounding box. A fully hidden slope needs no scanline reservation.
    if ((a.y < -256 && b.y < -256) || (a.y > 161 * 256 && b.y > 161 * 256))
        return true;
    int delta = b.y - a.y;
    int height = delta < 0 ? -delta : delta;
    int width = wall ? a.half + b.half : a.half * 2;
    int dx = b.x - a.x;
    if (height < 256 || width < 256)
        return false;
    int x = (a.x + b.x + 256) >> 9;
    int y = (a.y + b.y + 256) >> 9;
    // Overlap the independently rounded wall and slope edges.
    height += wall ? 256 : 512;
    int bound = wall ? 64 : 32;
    int extent = width + (dx < 0 ? -dx : dx) + 512;
    // The strips overlap the rear wall on each side. Allow one pixel
    // of clipping there instead of doubling a nearly 64-pixel OBJ.
    const int limit = wall ? (65 << 8) + 512 : 64 << 8;
    bool twice = extent > limit || height > (bound << 8);
    if (extent > (128 << 8) || height > (bound << 9))
        return false;
    int halfW = twice ? 64 : 32;
    int halfH = twice ? bound : bound / 2;
    if (y + halfH <= 0 || y - halfH >= 160)
        return true;
    // A 128-row OBJ starting above the screen wraps safely as long
    // as its encoded top is in [160,255]. Below -96 it appears twice.
    if (halfH == 64 && (y < -32 || y > 192))
        return false;
    cost += 10 + 4 * halfW;
    if (cost > ObjScanlineCycles + int(WallCycles))
        return false;
    int pa = fixedRatioQ16(64, width);
    int pd = fixedRatioQ16(bound, height);
    int pb = dx == 0 ? 0 : -roundShift((int64_t(pa) * fixedRatioQ16(dx, delta)), 16);
    if (pb < -32768 || pb > 32767)
        return false;
    auto& entry = frame.oam[index];
    entry.attr0 =
        uint16_t(((y - halfH) & 255) | 0x100 | (twice ? 0x200 : 0) | (wall ? 0 : 0x4000));
    entry.attr1 = uint16_t(((x - halfW) & 511) | (index << 9) | 0xc000);
    const auto bank = wall ? lighting::farWallBank : lighting::slopeBank;
    entry.attr2 = uint16_t(tile | (3 << 10) | (bank << 12));
    frame.oam[4 * index].affine = int16_t(pa);
    frame.oam[4 * index + 1].affine = int16_t(pb);
    frame.oam[4 * index + 2].affine = 0;
    frame.oam[4 * index + 3].affine = int16_t(delta < 0 ? -pd : pd);
    return true;
}

// D's 32-unit wall uses the same screen origin for both texture widths.
// Through C's 8-unit opening, even the outermost ray reaches the end
// wall at |X| <= 4 + (4 + 6) * 18 / 16. D needs no side strips here.
bool projectBackdrop(const Camera& camera, bool chain, const PortalSpan& span,
                     PortalBackdrop& back, int& cost) {
    using generated::doorway::vertices;
    const auto& gate = generated::doorway::openings[planes::exitOpening];
    const auto a = projectSection(camera, vertices[planes::terminalTop]);
    const auto b = projectSection(camera, vertices[planes::terminalBottom]);
    if (!a.half || !b.half || b.y <= a.y)
        return false;
    const int cx = (a.x + b.x + 256) >> 9, cy = (a.y + b.y + 256) >> 9;
    const int pa = fixedRatioQ16(64, 2 * (a.half + b.half));
    const int pd = fixedRatioQ16(planes::terminalRows, b.y - a.y);

    // Check both hardware bounds and the source footprint at the four
    // jamb corners. Allow for window rounding or shear at C's aperture.
    const bool levelWall = chain && !camera.projection.forwardY;
    // Allow a quarter pixel for the rounded 8.8 scale at level pitch.
    // A sheared aperture or a BG window needs two full pixels of slack.
    const int padQ8 = levelWall ? 64 : (chain && !camera.x.raw() ? 0 : 512);
    int rx = 0, ry = 0;
    const Section ends[] = {projectSection(camera, {gate.top, gate.z}),
                            projectSection(camera, {gate.bottom, gate.z})};
    for (const auto& edge : ends) {
        if (!edge.half)
            return false;
        // At level pitch both ends of C's wall use the same integer
        // OBJ center. Measure from that rounded center, since the
        // aperture can otherwise extend one pixel past the narrow crop.
        const int center = levelWall ? (edge.x + 128) & ~255 : edge.x;
        const int dx = center - 256 * cx, dy = edge.y - 256 * cy;
        const int u = ((dx < 0 ? -dx : dx) + edge.half / 2 + padQ8 + 255) / 256;
        const int v = ((dy < 0 ? -dy : dy) + 255) / 256 + 2;
        if (u > rx) rx = u;
        if (v > ry) ry = v;
    }
    // A pitched jamb may extend past the display or behind the
    // previous lintel. For a BG aperture, bound the visible part
    // against the rows the rasterizer actually assigned to this wall.
    if (!chain && (rx > 64 || ry > 64 || rx * pa > 8192 || ry * pd > 8192 ||
                   cy < -32 || cy > 192)) {
        const auto& p = camera.projection;
        const int ray = (p.focalDistance * ((p.forwardZ + 32) >> 6) + 2048) >> 12;
        const int row = p.forwardY > 0 ? span.end - 1 : span.first;
        const int rz = ray + (((row - 80) * ((p.forwardY + 32) >> 6)) >> 4);
        const int scale = fixedRatioQ16(rz, gate.z - camera.z.raw());
        const int eye = camera.x.raw();
        const int shift = eye >= 0 ? 120 - cx : cx - 120;
        const int far = gate.right + (eye < 0 ? -eye : eye);
        const int u = int((int64_t(far) * scale) >> 24) + 3 - shift;
        const int v = cy - span.first > span.end - cy ? cy - span.first : span.end - cy;
        if (u < rx) rx = u;
        if (v < ry) ry = v;
    }
    if (rx > 64 || ry > 64 || rx * pa > 32 * 256 || ry * pd > 32 * 256)
        return false;
    const bool twice = rx > 32 || ry > 32;
    if (twice && (cy < -32 || cy > 192))
        return false;
    const int halfY = twice ? 64 : 32;
    const bool narrow = rx <= halfY / 2 && rx * pa <= 16 * 256;
    const int halfX = narrow ? halfY / 2 : halfY;
    constexpr int full = planes::tile + 64 + 2 * 32;
    const int tile = narrow ? full + 64 : full;
    cost += 10 + 4 * halfX;
    back.obj.attr0 = ((cy - halfY) & 255) | 0x100 | (twice ? 0x200 : 0) | (narrow ? 0x8000 : 0);
    back.obj.attr1 = ((cx - halfX) & 511) | 0xc000;
    back.obj.attr2 = tile | (3 << 10) | (lighting::farWallBank << 12);
    back.pa = int16_t(pa);
    back.pd = int16_t(pd);
    return true;
}
} // namespace

void PortalBackdrop::emit(ObjFrame& frame) const {
    const int i = frame.matrixCount++;
    // The fourth halfword of this entry may belong to an earlier matrix.
    frame.oam[i].attr0 = obj.attr0;
    frame.oam[i].attr1 = obj.attr1 | (i << 9);
    frame.oam[i].attr2 = obj.attr2;
    frame.oam[4 * i].affine = pa;
    frame.oam[4 * i + 1].affine = 0;
    frame.oam[4 * i + 2].affine = 0;
    frame.oam[4 * i + 3].affine = pd;
}

bool appendPortalPlanes(ObjFrame& frame, const Camera& camera, const PortalSpan& span,
                        PortalBackdrop& back) {
    const auto id = span.surface;
    using generated::doorway::vertices;
    const int x = camera.x.raw(), y = camera.y.raw();
    const bool chain = id == planes::surface;
    if ((!chain && id != planes::exitSurface) || x < -6 * 256 || x > 6 * 256 ||
        y < -5 * 256 || y > 5 * 256 || camera.z.raw() < 0 ||
        camera.z.raw() > (chain ? 16 : 34) * 256 ||
        (chain && camera.projection.verticalFov.raw() < angle60.raw()) ||
        frame.spriteCycleBound > ObjScanlineCycles ||
        frame.matrixCount + (chain ? (y < -2 * 256 ? 4 : 3) : 1) + WallSlots > MaxObjAffineMatrices)
        return false;

    int cost = frame.spriteCycleBound;
    if (!projectBackdrop(camera, chain, span, back, cost) ||
        (span.seamEnd && cost > frame.spriteCycleBound + JoinedBackdropCycles))
        return false;
    if (chain) {
        const auto nt = projectSection(camera, vertices[planes::nearTop]);
        const auto nb = projectSection(camera, vertices[planes::nearBottom]);
        const auto ft = projectSection(camera, vertices[planes::farTop]);
        const auto fb = projectSection(camera, vertices[planes::farBottom]);
        if (!nt.half || !nb.half || !ft.half || !fb.half)
            return false;
        // Above Y=-2 even the highest ray under B's lintel misses the
        // ceiling. Leave unused slots disabled until the plan succeeds.
        const int i = frame.matrixCount;
        constexpr int floor = planes::tile + 64;
        const int count = y < -2 * 256 ? 3 : 2;
        for (int j = i; j < i + count; ++j)
            frame.oam[j].attr0 = 0x200;
        if (!place(frame, i, ft, fb, planes::tile, true, cost) ||
            !place(frame, i + 1, nb, fb, floor, false, cost) ||
            (count == 3 && !place(frame, i + 2, nt, ft, floor + 32, false, cost)))
            return false;
        frame.matrixCount += count;
    }
    frame.spriteCycleBound = uint16_t(cost);
    ++frame.matrixCount; // Reserve D until the sidewall plan is final.
    return true;
}

// At 30 degrees a visible jamb of B can be cheaper than projecting the
// entire room behind it. The two sides mirror the same 32x64 texture.
// BG2 masks the outside edges, and BG3 masks the ends above and below
// the aperture. Leave the original BG3 wall intact if either side fails.
bool appendDoorJambs(ObjFrame& frame, const Camera& camera, const bsp::Opening& front,
                     const bsp::Opening& gate, int first, int last) {
    constexpr int cost = 10 + 2 * 64;
    if (frame.spriteCycleBound > ObjScanlineCycles - 2 * cost ||
        frame.matrixCount + 2 + 2 * WallSlots > MaxObjAffineMatrices)
        return false;
    const auto a = projectSection(camera, {gate.top, gate.z});
    const auto b = projectSection(camera, {gate.bottom, gate.z});
    const int height = b.y - a.y;
    const int cy = (a.y + b.y + 256) >> 9;
    if (!a.half || !b.half || height < 256 || first < cy - 64 || last >= cy + 64 ||
        cy < -32 || cy > 192)
        return false;
    const int half = (a.half + b.half) / 2;
    const int pa = fixedRatioQ16(32, half);
    const int pd = fixedRatioQ16(48, height);
    const int x = camera.x.raw(), z = camera.z.raw();
    const int nearZ = front.z - z, farZ = gate.z - z;
    int count = 0;
    for (int side = -1; side <= 1; side += 2) {
        const int top = a.half + side * (a.x - 120 * 256);
        const int bottom = b.half + side * (b.x - 120 * 256);
        const int lo = top < bottom ? top : bottom;
        const int hi = top < bottom ? bottom : top;
        if (lo > 122 * 256)
            continue;

        const int nearX = front.right - side * x;
        const int farX = gate.right - side * x;
        if ((nearX + 32) * farZ < (farX - 32) * nearZ)
            continue; // Hidden behind the closer jamb.

        // Place the inner edge six source texels from the OBJ center.
        // Check the outer extent against the screen or A's aperture,
        // leaving two pixels for independent rounding and shear.
        const int cx = ((top + bottom + 256) >> 9) + ((half * 6 + 4096) >> 13);
        if (cx < 88 && (nearX <= 0 || int64_t(hi * (nearX + 32) / 256) * farZ >
                        int64_t(cx + 30) * (farX - 32) * nearZ))
            return false;
        if (hi > (cx + 30) * 256 || lo < (cx - 30) * 256)
            return false;
        const int i = frame.matrixCount + count++;
        auto& obj = frame.oam[i];
        obj.attr0 = 0x8300 | ((cy - 64) & 255);
        obj.attr1 = 0xc000 | (i << 9) | ((120 + side * cx - 32) & 511);
        obj.attr2 = (lighting::jambBank << 12) | (3 << 10) | planes::jambTile;
        const int pb = roundShift(int64_t(pa) * fixedRatioQ16(bottom - top, height), 16);
        frame.oam[i * 4].affine = int16_t(-side * pa);
        frame.oam[i * 4 + 1].affine = int16_t(pb);
        frame.oam[i * 4 + 2].affine = 0;
        frame.oam[i * 4 + 3].affine = int16_t(pd);
    }
    frame.matrixCount += count;
    frame.spriteCycleBound += cost * count;
    return true;
}
