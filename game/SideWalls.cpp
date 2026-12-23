#include "World.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "game/generated/doorway_map.gen.hpp"
#include "game/generated/wall_runs.gen.hpp"
#include "math/division.hpp"
#ifdef SYS_GBA
#include "system/System.hpp"
#else
#define IWRAM_CODE
#endif

namespace {
// The camera rays share their Y and Z components across a scanline.
// At horizontal offset u the side-plane intersection is
// (eyeY,eyeZ) + distance * (rayY,rayZ) / abs(u). Sample a 2x2 pixel
// footprint at its center. Both sides use the same absolute offsets.
constexpr int startTile = sizeof(generated::assets::objTiles) / 32;
static_assert(startTile + sizeof(ObjFrame::wallWords) / 32 <= 1024);
// Doorway is symmetric about X=0. Verify the compiled edge used for
// the pitched depth bound and the mirror optimization on map changes.
constexpr bool supportsWallProjection() {
    const auto& map = generated::doorway::map;
    for (unsigned i = 0; i < map.sectors.count; ++i) {
        const auto& sector = map.sectors[i];
        const auto& layer = map.layers[map.layerStacks[sector.stackOffset]];
        if (2 * layer.xOffset + layer.xWidth != 0)
            return false;
        if (sector.opening != bsp::InvalidId) {
            const auto& opening = map.openings[sector.opening];
            if (opening.left != -opening.right)
                return false;
        }
        const auto& chain = map.visibilityChains[sector.polygonOffset];
        const auto& line = map.linedefs[map.visibilityChains[sector.polygonOffset + 1].linedef];
        const auto& a = map.vertices[line.v0];
        const auto& b = map.vertices[line.v1];
        if (a.z != chain.farZ || b.z != chain.farZ)
            return false;
        // |tan(pitch)| < 1. Neither end of the depth interval can
        // exceed the far edge even where the floor is stepped.
        for (unsigned j = 0; j < sector.polygonCount; ++j) {
            const auto& pt = map.vertices[map.sectorPolygonVertices[sector.polygonOffset + j]];
            int dz = chain.farZ - pt.z;
            if (pt.y > (a.y > b.y ? a.y : b.y) + dz || pt.y < (a.y < b.y ? a.y : b.y) - dz)
                return false;
        }
    }
    return true;
}
static_assert(supportsWallProjection());

struct Reciprocals {
    unsigned factors[121]{};
    constexpr Reciprocals() {
        for (unsigned i = 0; i < 121; ++i)
            factors[i] = ((1u << 21) + i) / (2 * i + 1);
    }
};
constexpr Reciprocals reciprocals;
// A packed sample has two tone bits and two grain bits per nibble.
// Setting the high bits selects the four stone shades in each bank.
inline uint32_t stone(uint32_t n) { return 0xccccccccu | (n ^ (n >> 2)); }
// Eye position in Q12 (Y increases down the texture), ray at the
// center of the first 16 screen rows in Q8 and unit basis in Q12.
struct View {
    int y, z, by, bz, cos, sin;
};
IWRAM_CODE __attribute__((noinline)) void column(uint32_t* dst, const View& v, int scale,
                                                 int stride) {
    // Accumulate full Q12 slopes. Only the slope within a single
    // eight-texel run is quantized for the two material lookups.
    const int dy = (scale * v.cos + 1024) >> 11;
    int dz = (scale * v.sin + 1024) >> 11;
    int sy = (dy + 16) >> 5;
    int b = v.z + ((scale * v.bz + 128) >> 8);
    // Reflect negative steps around the center of the mortar joint.
    if (dz < 0) {
        b = 2 * 3 * 128 - b;
        dz = -dz;
    }
    b += 64;
    int sz = (dz + 16) >> 5;
    if (sy > 80)
        sy = 80;
    if (sz > 40)
        sz = 40;
    const auto* y = masonry::course + sy * 128;
    const auto* z = masonry::joint + sz * 128;
    int a = v.y - ((scale * v.by + 128) >> 8) + 64;
    if (stride < 0) {
#pragma GCC unroll 1
        for (int j = 0; j < 10; ++j) {
            dst[j * 8 - (j >> 1) * stride] = stone(y[(a >> 7) & 127] & z[(b >> 7) & 127]);
            a += dy * 8;
            b += dz * 8;
        }
        return;
    }
#pragma GCC unroll 10
    for (int block = 0; block < 10; ++block) {
        dst[block * 8 + (block >= 3 ? stride : 0) + (block >= 7 ? stride : 0)] =
            stone(y[(a >> 7) & 127] & z[(b >> 7) & 127]);
        a += dy * 8;
        b += dz * 8;
    }
}
// At zero pitch Z is constant throughout the column. The single
// joint lookup applies to all ten runs. 145/2 is 80 - 7.5 pixels.
IWRAM_CODE __attribute__((noinline)) void level(uint32_t* dst, const View& v, int d, int offset,
                                                int stride, int end) {
    for (int u = offset; u < end; u += 2) {
        const int i = (u - offset) / 2;
        const int scale = int((d * reciprocals.factors[u] + 32768u) >> 16);
        auto* out = dst + 8 + (i / 8) * 32 + i % 8;
        int sy = (scale + 8) >> 4;
        if (sy > 80)
            sy = 80;
        const auto* y = masonry::course + sy * 128;
        int a = v.y - ((145 * scale + 1) >> 1) + 64;
        const int b = v.z + int((unsigned(scale) * unsigned(v.bz) + 128) >> 8) + 64;
        const auto mask = masonry::joint[(b >> 7) & 127];
#pragma GCC unroll 10
        for (int k = 0; k < 10; ++k) {
            out[k * 8 + (k >= 3 ? stride : 0) + (k >= 7 ? stride : 0)] =
                stone(y[(a >> 7) & 127] & mask);
            a += scale * 16;
        }
    }
}
IWRAM_CODE __attribute__((noinline)) void draw(uint32_t* dst, const View& v, int d, int offset,
                                               int stride, int end) {
    for (int u = offset; u < end; u += 2) {
        const int i = (u - offset) / 2;
        const int scale = int((d * reciprocals.factors[u] + 32768u) >> 16);
        auto* out = stride < 0 ? dst + (i / 8) * 16 + i % 8 : dst + 8 + (i / 8) * 32 + i % 8;
        column(out, v, scale > 4096 ? 4096 : scale, stride);
    }
}

struct Strip {
    int distance, light, left, end;
    int side, tile, stride;
    bool small;
    int clipEnd, gateDepth, divider;
};

// A tilted doorway can expose different rooms in the same column.
// The midpoint between its jamb and the nearer wall is hidden by opaque
// masonry. Clip there, leaving a margin for the BG's integer window.
void trim(uint32_t* dst, const Strip& strip, const View& v) {
    const int end = strip.clipEnd < strip.end ? strip.clipEnd : strip.end;
    const int step = strip.divider * v.sin;
    for (int u = strip.left; u < end; u += 2) {
        const int i = (u - strip.left) / 2;
        auto* out = strip.small ? dst + (i / 8) * 16 + i % 8 : dst + 8 + (i / 8) * 32 + i % 8;
        int64_t test =
            int64_t(strip.divider) * (v.bz * 8) - int64_t((2 * u + 1) * 1024) * strip.gateDepth;
        for (int k = 0; k < 10; ++k) {
            const int gap = strip.stride - 32;
            const int off = strip.small ? k * 8 + (k / 2) * 16
                                        : k * 8 + (k >= 3 ? gap : 0) + (k >= 7 ? gap : 0);
            const int64_t top = test - (step * 7 >> 1), bottom = test + (step * 7 >> 1);
            if (top > 0 && bottom > 0)
                out[off] = 0;
            else if (top > 0 || bottom > 0) {
                unsigned keep = 0;
                for (int j = 0; j < 8; ++j)
                    if (top + j * step <= 0)
                        keep |= 15u << (j * 4);
                out[off] &= keep;
            }
            test += 8 * step;
        }
    }
}
struct Plan {
    // Three visible rooms, two sides, up to two strips on each side.
    Strip strips[12];
    int count = 0;
    bool centered;
    void add(int side, int distance, int light, int lo, int end) {
        if (lo >= end || lo > 120)
            return;
        // Overlap by one sample to account for the half-open edge of a
        // flipped sprite. Every column stays on the same screen grid.
        int u = lo > 1 ? (lo & ~1) - 2 : 0;
        end = (end + 1) & ~1;
        while (u < end) {
            const int limit = end < u + 64 ? end : u + 64;
            int stride = ((limit - u + 15) >> 4) * 32;
            auto& strip = strips[count++];
            strip = {distance, light, u, limit, side, 0, stride, false, 0, 0, 0};
            if (limit == end)
                break;
            u += 62;
        }
    }
    // Actors reserved one full strip on each side. A narrow 16x16
    // stack trades two matrices for 64 cycles on a busy scanline.
    bool fit(const ObjFrame& frame) {
        const int budget = frame.spriteCycleBound < ObjScanlineCycles
                               ? WallCycles + ObjScanlineCycles - frame.spriteCycleBound
                               : WallCycles;
        int cost = count * 138;
        int slots = frame.matrixCount + count * 3;
        if (slots > MaxObjAffineMatrices)
            return false;
        for (int i = 0; i < count; ++i)
            strips[i].small = false;
        // Match sizes on both sides of centered views so they can share
        // the identical tile data even when using narrow strips.
        for (int i = count - 1; i >= 0 && cost > budget; --i) {
            auto& strip = strips[i];
            const int n = centered ? 2 : 1;
            if (strip.stride > 64 || slots + 2 * n > MaxObjAffineMatrices)
                continue;
            cost -= 64 * n;
            slots += 2 * n;
            strip.small = true;
            if (centered)
                strips[--i].small = true;
        }
        if (cost > budget)
            return false;

        unsigned words = 0;
        for (int i = 0; i < count; ++i) {
            auto& strip = strips[i];
            if (centered && strip.side) {
                strip.tile = strips[i - 1].tile;
                continue;
            }
            strip.tile = startTile + words / 8;
            words += strip.small ? 160 : 3 * strip.stride;
        }
        // Wide, off-axis views need two independent uploads. Keep the
        // existing bake when both the tile pass and OAM pass would be
        // expensive. These limits come from the lateral replay.
        if (!centered && frame.matrixCount > frame.primitiveCount) {
            const int scenery = slots - frame.primitiveCount;
            if (scenery > 17 || (words > 832 && scenery > 12))
                return false;
        }
        return words <= WallWordCapacity;
    }
    void emit(ObjFrame& frame, const View& v) const {
        for (int j = 0; j < count; ++j) {
            const auto& strip = strips[j];
            // Transpose the source so eight vertical samples form one
            // tile word. Only upload tile rows that face the screen.
            // Adjacent sprites share the unused rows outside the clip.
            const int width = strip.small ? 32 : 64;
            const int x = strip.side ? 120 + strip.left : 120 - width - strip.left;
            const int length = strip.small ? 5 : 3;
            const int stride = strip.small ? 32 : strip.stride;
            for (int i = 0; i < length; ++i) {
                const int index = frame.matrixCount++;
                auto& obj = frame.oam[index];
                obj.attr0 = 0x300 | ((i * width - (strip.small ? 0 : 16)) & 255);
                obj.attr1 = (strip.small ? 0x4000 : 0x8000) | (index << 9) | (x & 511);
                obj.attr2 = (strip.light << 12) | 0xc00 | (strip.tile + i * (stride / 8));
                auto* matrix = &frame.oam[4 * index];
                matrix[0].affine = 0;
                matrix[1].affine = 128;
                matrix[2].affine = strip.side ? 128 : -128;
                matrix[3].affine = 0;
            }
            if (centered && strip.side)
                continue;
            auto* dst = frame.wallWords + frame.wallWordCount;
            frame.wallWordCount += length * stride;
            if (!v.sin && !strip.small)
                level(dst, v, strip.distance, strip.left, stride - 32, strip.end);
            else
                draw(dst, v, strip.distance, strip.left, strip.small ? -16 : stride - 32,
                     strip.end);
            if (strip.clipEnd)
                trim(dst, strip, v);
        }
    }
};

int project(int distance, int ratio) { return int((int64_t(distance) * ratio) >> 24); }
} // namespace
bool appendWalls(ObjFrame& frame, const Camera& camera, bsp::SectorId id, bsp::SidedefId surface) {
    const auto& map = generated::doorway::map;
    const auto& p = camera.projection;
    const int x = camera.x.raw(), y = camera.y.raw(), z = camera.z.raw();
    const int sine = (p.forwardY + 32) >> 6, cosine = (p.forwardZ + 32) >> 6;
    const int ray = (p.focalDistance * cosine + 2048) >> 12;
    View v{-y * 16, z * 16, (p.focalDistance * sine + 2048) >> 12, ray, cosine, sine};
    const int tilt = (80 * (sine < 0 ? -sine : sine) + 15) >> 4;
    v.by += (145 * cosine + 16) >> 5;
    v.bz -= (145 * sine + 16) >> 5;
    frame.wallWordCount = 0;
    if (frame.matrixCount > MaxObjAffineMatrices || id >= map.sectors.count)
        return false;
    const auto actorCost = frame.spriteCycleBound;
    bool live = surface != bsp::InvalidId && appendPortalPlanes(frame, camera, surface);
    Plan plan;
    plan.centered = x == 0;
    // The leftmost pixel is 120 pixels from center. Its two-pixel
    // sample extends to the exclusive offset 122.
    int end[2] = {122, 122};
    int visibleCount = 0;
    for (int k = 0; k < (live ? 3 : 2); ++k) {
        const auto& room = map.sectors[id];
        const auto& l = map.layers[map.layerStacks[room.stackOffset]];
        const auto& area = map.visibilityChains[room.polygonOffset];
        const int depth = area.farZ - z;
        if (depth <= 0)
            break;
        int ratio = fixedRatioQ16(ray - tilt, depth);
        if (sine) {
            // Extreme camera depth on the far wall. Only vertices at the
            // far Z can win for the slopes and pitch range of Doorway.
            const auto& edge = map.linedefs[map.visibilityChains[room.polygonOffset + 1].linedef];
            const int a = map.vertices[edge.v0].y, b = map.vertices[edge.v1].y;
            const int farY = ((a > b) == (sine > 0)) ? a : b;
            const int maxD = (depth * cosine + (farY - y) * sine + 4095) >> 12;
            if (maxD <= 0)
                break;
            int reach = fixedRatioQ16(p.focalDistance, maxD);
            if (reach > ratio)
                ratio = reach;
        }
        const int begin = plan.count;
        for (int side = 0; side < 2; ++side) {
            int d = side ? l.xOffset + l.xWidth - x : x - l.xOffset;
            if (d < 0 || end[side] <= 0)
                continue;
            int lo = project(d, ratio);
            plan.add(side, d, (room.lightLevel * 3 + 4) >> 3, lo, end[side]);
        }
        // Pair matching strips before allocating the shared tiles.
        if (plan.centered && plan.count - begin == 4) {
            const auto temp = plan.strips[begin + 1];
            plan.strips[begin + 1] = plan.strips[begin + 2];
            plan.strips[begin + 2] = temp;
        }
        if (k < 2)
            visibleCount = plan.count;
        if (room.opening == bsp::InvalidId || k + 1 >= (live ? 3 : 2))
            break;
        const auto& gate = map.openings[room.opening];
        const int gateZ = gate.z - z;
        if (gateZ <= 0)
            break;
        int gateScale = fixedRatioQ16(ray + tilt, gateZ);
        if (sine) {
            int nearY = sine < 0 ? gate.top : gate.bottom;
            int distance = (gateZ * cosine + (nearY - y) * sine) >> 12;
            if (distance > 0) {
                int r = fixedRatioQ16(p.focalDistance, distance);
                if (r < gateScale)
                    gateScale = r;
            }
        }
        id = gate.next;
        for (int side = 0; side < 2; ++side) {
            int w = side ? gate.right - x : x - gate.left;
            int limit = w > 0 ? project(w, gateScale) + 2 : 0;
            if (limit < end[side])
                end[side] = limit;
            if (sine && end[side] > 0) {
                for (int j = begin; j < plan.count; ++j) {
                    auto& wall = plan.strips[j];
                    if (wall.side != side || end[side] <= wall.left)
                        continue;
                    wall.clipEnd = end[side];
                    wall.gateDepth = gateZ;
                    wall.divider = (w + wall.distance) / 2;
                }
            }
        }
        if (end[0] <= 0 && end[1] <= 0)
            break;
    }
    // Extra room geometry comes after the primary and adjoining walls.
    // Keep the baked portal when a third room needs a fifth strip.
    if (live && (plan.count > 4 || !plan.fit(frame))) {
        plan.count = visibleCount;
        frame.spriteCycleBound = actorCost;
        frame.matrixCount = frame.primitiveCount;
        live = false;
    }
    if (!live) {
        while (!plan.fit(frame))
            plan.count -= plan.centered ? 2 : 1;
    }
    plan.emit(frame, v);
    return live;
}
