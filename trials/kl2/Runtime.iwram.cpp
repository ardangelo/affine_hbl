// Original single-bend comparisons only. The four-room routes link the
// cached renderer directly from game/core.sources.
#include "Turn.hpp"
#include "Depth.hpp"
#include "game/render/TurnRaster.hpp"

namespace turns {
namespace {
constexpr int stride = width;
struct alignas(4) Image { uint8_t pixels[height * stride]; };
EWRAM_BSS Image base[2];

#if !KL2_SINGLE
using namespace shop;
struct Plane {
    int zoom, shift, vertical;
};
struct DualWarp {
    Plane room, rail;
    int railTop;
};

// Extract the two profiles at compile time. Only coefficients reach the ROM.
constexpr auto front = depths(level::runtime, level::spawns[0].sector, entryZ, level::spawns[0].y);
constexpr auto back = depths(level::runtime, level::openings[0].next, exitZ, level::spawns[0].y);
static_assert(front.room && back.room && front.rail > reach, "turn crosses a wall");

// The unfolded views need not agree on depth at the diagonal. Give each
// pair of corresponding faces a shared vertical projection, weighted by
// the squared components of the viewing direction. At either endpoint
// this is exactly the depth in its live view. Compute U separately.
GBA_COLD_CODE void makeDualWarps(DualWarp* warps, int step, int f) {
    const auto eye = turnEye(step);
    const int advance = eye.forward + reach, exitOffset = eye.right - reach;
    const int weight = (sine[step]*sine[step]) >> 12;
    auto join = [weight](int left, int right) {
        return left + (((right-left)*weight+2048)>>12);
    };
    const int roomJoin = join(front.room-advance,back.room-exitOffset);
    int left = front.rail-advance, right = back.rail-exitOffset;
    int leftJoin = left, rightJoin = right;
    if constexpr (front.drop && back.drop) {
        // Match the projected height (drop/depth) even for unequal lips.
        leftJoin = join(left,right*front.drop/back.drop);
        rightJoin = join(left*back.drop/front.drop,right);
    }
    // The gallery is seen from behind its anchor. At the diagonal the
    // uncorrected U can fall off its left edge. Fit that half of the
    // frustum into the available aperture instead of repeating column 0.
    // Leave two half-resolution samples clear of the cropped outer edge.
    const int aperture = fixedRatioQ16(115,f) >> 4;
    auto plane = [f,aperture](int dx, int dz, int depth, int shared) {
        const int shift = dx*4096/depth;
        int zoom = 4096 - dz*4096/depth;
        if (dz < 0 && zoom > aperture+shift) zoom = aperture+shift;
        return Plane{zoom, f*shift, shared*4096/depth};
    };
    warps[0] = {plane(eye.right,advance,front.room,roomJoin),
                plane(eye.right,advance,front.rail,leftJoin), f*(front.drop*4096/front.rail)};
    warps[1] = {plane(-eye.forward,exitOffset,back.room,roomJoin),
                plane(-eye.forward,exitOffset,back.rail,rightJoin), f*(back.drop*4096/back.rail)};
    if constexpr (!front.drop) warps[0].rail = warps[0].room;
    if constexpr (!back.drop) warps[1].rail = warps[1].room;
}


__attribute__((noinline))
TURN_CODE void projectDual(Turn turn, int f, int horizon, uint32_t* out,
                       int sourceF, int origin) {
    const int step = turn.step;
    const int c = sine[steps-step], s = sine[step];
    DualWarp warps[2];
    makeDualWarps(warps, step, sourceF);
    constexpr int hand = 1;
    for (int x = 0; x < 120; ++x) {
        int q = hand*(2*x+1-120);
        int X = c*q + s*f, Z = c*f - s*q;
        bool side = X > Z;
        int d = side ? X : Z;
        int ray = fixedRatioQ16(sourceF<<8, d);
        int lateral = (hand*(side ? -Z : X)) >> 8;
        const auto& warp = warps[side];
        const auto column = [&](Plane p) {
            const int scale = (ray*p.zoom)>>12;
            int col = 60 + ((lateral*scale + p.shift*16) >> 17);
            return view[side].pixels + clamp(col,120);
        };
        const auto slopeFor = [&](Plane p) {
            int slope = (ray*p.vertical)>>12;
            return slope > 6800 ? 6800 : slope;
        };
        int scale = slopeFor(warp.room);
        auto* src = column(warp.room);
        // Change depth at the first tile that can contain the counter.
        // Use the larger slope so the room sample cannot duplicate its lip.
        const int nearScale = slopeFor(warp.rail);
        const int slope = nearScale > scale ? nearScale : scale;
        bool near = false;
        int v = origin + ((1-horizon)*scale>>1);
        // Transpose in OAM. Eight vertically adjacent samples make a tile word.
        int offset = (x>>5)*128 + ((x>>3)&3)*32 + (x&7);
        for (int b = 0; b < 10; ++b) {
            if (!near && (16*b+15-horizon)*slope >= warp.railTop) {
                near = true;
                scale = nearScale;
                src = column(warp.rail);
                v = (padding<<12) + horizon*2048 + ((16*b+1-horizon)*scale>>1);
            }
            uint32_t bits = 0;
            #pragma GCC unroll 8
            for (int k = 0; k < 8; ++k, v += scale)
                bits |= uint32_t(src[(v>>12)*width]) << (4*k);
            out[offset + (b>>2)*512 + (b&3)*8] = bits;
        }
    }
}
#endif
}

EWRAM_BSS unsigned progress[2];
GBA_COLD_CODE void request(const Camera& camera, MapCoord front, MapCoord back, unsigned) {
    for (unsigned i = 0; i < 2; ++i) {
        Pose pose{camera.x.raw(), camera.y.raw(), (i ? back : front).raw(),
                  camera.projection.pitch.raw(), camera.projection.verticalFov.raw()};
        if (poses[i].matches(pose)) continue;
        poses[i] = pose;
        progress[i] = 0;
        built[i] = false;
    }
}

GBA_COLD_CODE bool raster(const Camera& current, unsigned side, int z) {
    auto camera = current;
    camera.z = MapCoord::fromRaw(z);
    const auto& map = level::runtime;
    const auto sector = locateSector(map, camera.y, camera.z);
    if (sector == bsp::InvalidId) return false;
    auto& s = source[side];
    renderCode::geometry();
    return !rasterizeView(map, camera, sector, s.frame, s.light, scratchDepth, &s.page);
}

GBA_COLD_CODE bool buildGeometry(const Camera& current, unsigned side) {
    if (!raster(current,side,poses[side].z)) return false;
    built[side] = true;
    // Live rows can survive stepping away from a partially sampled endpoint.
    if (!progress[side]) progress[side] = 1;
    return true;
}

GBA_COLD_CODE bool needsGeometry(unsigned side) {
    return !built[side] && progress[side] < complete;
}

GBA_COLD_CODE Layers layers(unsigned side) {
    auto& s = source[side];
    return {s.frame, s.light, s.page};
}


GBA_COLD_CODE void beginSampling() { loadTurn(); }

GBA_OPTIMIZE("Os") TURN_CODE void sample(unsigned side, const Layers& src) {
    auto& cursor = progress[side];
    if (!cursor) cursor = 1;
    int y = cursor - 1;
    auto* dst = view[side].pixels + padding*width;
    if (y < height) {
        auto* row = base[side].pixels + y*stride;
        staticRow(row, 2*y+1, src);
        copyRow(dst + y*width, row);
    } else {
        int pad = y - height;
        constexpr int batch = 1;
        for (int i=0; i<batch; ++i, ++pad) {
            copyRow(dst - (pad+1)*width, dst);
            copyRow(dst + (height+pad)*width, dst + (height-1)*width);
        }
        cursor += batch-1;
    }
    if (++cursor == complete) {
        dirty[side] = {height,0};
    }
}

GBA_COLD_CODE void refresh(bool side, const ObjFrame& page, const uint32_t* fragments) {
    auto* dst = view[side].pixels + padding*width;
    auto& band = dirty[side];
    const auto prev = band;
    loadTurn();
    if (band.first < band.end)
        __builtin_memcpy(dst + band.first*width, base[side].pixels + band.first*width,
                         (band.end - band.first)*width);
    band = {height, 0};
    objects(dst, page, fragments, 0, page.actorCount, &band);
    if (!band.first || !prev.first)
        for (int y = 1; y <= padding; ++y) copyRow(dst - y*width, dst);
    if (band.end == height || prev.end == height)
        for (int y = height; y < height+padding; ++y)
            copyRow(dst + y*width, dst + (height-1)*width);
}

GBA_COLD_CODE bool compose(Turn turn, const Camera& camera, const Camera& baseCamera, ObjFrame& page, uint32_t* fragments) {
    if (!ready() || unsigned(turn.step) > steps) return false;
    const unsigned side = turn.outgoing;
    const auto& p = camera.projection;
    const int focal = (p.focalDistance + 128) >> 8;
    // The user controls keep the output lens and horizon in this range.
    if (focal > 120 || focal < 79 || p.horizon < 66 || p.horizon > 94) return false;
    const auto& src = baseCamera.projection;
    const Pose pose{baseCamera.x.raw(), baseCamera.y.raw(), camera.z.raw(),
                    src.pitch.raw(), src.verticalFov.raw()};
    if (!poses[side].matches(pose)) return false;
    if (!turn.entering) refresh(side, page, fragments);
    if (poses[!side].fov != pose.fov || poses[!side].pitch != pose.pitch || !publish(page))
        return false;
    if (turn.entering) loadTurn();
#if KL2_SINGLE
    project(turn, focal, p.horizon, fragments, focal, (2*padding+p.horizon)*2048, 0);
#else
    projectDual(turn, focal, p.horizon, fragments, focal, (2*padding+p.horizon)*2048);
#endif
    return true;
}
}
