#if __has_include("turn_profile.hpp")
#include "TurnRaster.hpp"

namespace turns {
namespace {
constexpr int stride = 120;
struct alignas(4) Image { uint8_t pixels[height * stride]; };
EWRAM_BSS Image base[2];
// Two adjacent elbows share one byte per static pixel. Each gets a
// separate nibble. The padded projection surfaces remain byte-wide.
EWRAM_BSS Pose saved[2][2];
EWRAM_BSS unsigned shift;
EWRAM_BSS unsigned cachedRows[2];
struct Pending {
    Pose pose;
    unsigned side, slot, rows;
    bool valid;
};
EWRAM_BSS Pending pending;
}

EWRAM_BSS unsigned progress[2];
EWRAM_BSS unsigned activeBuilds;
GBA_COLD_CODE void request(const Camera& camera, MapCoord front, MapCoord back, unsigned slot) {
    slot &= 1;
    const bool switched = shift != 4*slot;
    shift = 4*slot;
    bool changed = false;
    for (unsigned i = 0; i < 2; ++i) {
        Pose pose{camera.x.raw(), camera.y.raw(), (i ? back : front).raw(),
                  camera.projection.pitch.raw(), camera.projection.verticalFov.raw()};
        if (!switched && poses[i].matches(pose)) continue;
        changed = true;
        const bool resume = pending.valid && pending.slot == slot && pending.side == i &&
                            pending.pose.matches(pose);
        cachedRows[i] = resume ? pending.rows : saved[slot][i].matches(pose) ? height : 0;
        if (cachedRows[i] < height) saved[slot][i] = {};
        poses[i] = pose;
        progress[i] = 0;
        built[i] = resume;
    }
    if (changed) pending.valid = false;
}

GBA_COLD_CODE bool raster(const Camera& current, int z) {
    auto camera = current;
    camera.z = MapCoord::fromRaw(z);
    const auto& map = level::runtime;
    const auto sector = locateSector(map, camera.y, camera.z);
    if (sector == bsp::InvalidId) return false;
    auto& s = source[0];
    renderCode::geometry();
    return !rasterizeView(map, camera, sector, s.frame, s.light, scratchDepth, &s.page);
}

GBA_COLD_CODE bool buildGeometry(const Camera& current, unsigned side) {
    ++activeBuilds;
    if (!raster(current,poses[side].z)) return false;
    built[!side] = false;
    built[side] = true;
    // Live rows can survive stepping away from a partially sampled endpoint.
    if (!progress[side]) progress[side] = 1;
    return true;
}

GBA_COLD_CODE bool needsGeometry(unsigned side) {
    if (cachedRows[side]==height) return false;
    return !built[side] && progress[side] < complete;
}

GBA_COLD_CODE Layers layers(unsigned) {
    auto& s = source[0];
    return {s.frame, s.light, s.page};
}

TURN_CODE __attribute__((noinline)) void pack(uint8_t* row, const uint8_t* target, unsigned n) {
    auto* packed = reinterpret_cast<uint32_t*>(row);
    const auto* pixels = reinterpret_cast<const uint32_t*>(target);
    const unsigned keep = ~(0x0f0f0f0fu << n);
    for (unsigned i=0; i<stride/4; ++i)
        packed[i] = (packed[i] & keep) | (pixels[i] << n);
}

// While both active views are complete the raster workspace is idle.
// Write only the other slot's static nibbles. Never touch the live
// projection surfaces, and publish a saved key only after the last row.
GBA_COLD_CODE bool predict(const Camera& c, const Elbow& next) {
    if (!ready() || pending.valid) return false;
    const unsigned slot = !shift;
    for (unsigned i=0; i<2; ++i) {
        Pose pose{c.x.raw(),c.y.raw(),i ? next.outZ : next.inZ,
                  c.projection.pitch.raw(),c.projection.verticalFov.raw()};
        if (saved[slot][i].matches(pose)) continue;
        saved[slot][i] = {};
        if (!raster(c,pose.z)) return false;
        pending = {pose,i,slot,0,true};
        break;
    }
    return true;
}

TURN_CODE void predictRow() {
    alignas(4) uint8_t row[width];
    const auto& s = source[0];
    unsigned y = pending.rows++;
    staticRow(row,2*y+1,{s.frame,s.light,s.page});
    pack(base[pending.side].pixels+y*stride,row,4*pending.slot);
    if (pending.rows==height) {
        saved[pending.slot][pending.side] = pending.pose;
        pending.valid = false;
    }
}

GBA_COLD_CODE void cancelPrediction() { pending.valid = false; }
GBA_COLD_CODE bool predicting() { return pending.valid; }

TURN_CODE __attribute__((noinline)) void unpack(uint8_t* dst, const uint8_t* packed) {
    auto* out = reinterpret_cast<uint32_t*>(dst);
    const auto* in = reinterpret_cast<const uint32_t*>(packed);
    const unsigned n = shift;
    #pragma GCC unroll 8
    for (unsigned i=0; i<stride/4; ++i) out[i] = (in[i] >> n) & 0x0f0f0f0f;
}

GBA_COLD_CODE void beginSampling() { loadTurn(); }

GBA_OPTIMIZE("Os") TURN_CODE void sample(unsigned side, const Layers& src) {
    auto& cursor = progress[side];
    if (!cursor) cursor = 1;
    int y = cursor - 1;
    auto* dst = view[side].pixels + padding*width;
    if (y < height) {
        auto* row = base[side].pixels + y*stride;
        auto* target = dst + y*width;
        if (unsigned(y)<cachedRows[side]) {
            // Restoring is much cheaper than sampling. Amortize the timer
            // and interworking calls across eight rows of predictable work.
            const unsigned rows = cachedRows[side]-y;
            const unsigned n = rows < 8 ? rows : 8;
            for (unsigned j=0; j<n; ++j)
                unpack(target+j*width,row+j*stride);
            cursor += n-1;
        } else {
            staticRow(target, 2*y+1, src);
            pack(row,target,shift);
        }
    } else {
        int pad = y - height;
        constexpr int batch = 4;
        for (int i=0; i<batch; ++i, ++pad) {
            copyRow(dst - (pad+1)*width, dst);
            copyRow(dst + (height+pad)*width, dst + (height-1)*width);
        }
        cursor += batch-1;
    }
    if (++cursor == complete) {
        dirty[side] = {height,0};
        saved[shift/4][side] = poses[side];
    }
}

GBA_COLD_CODE void refresh(bool side, const ObjFrame& page, const uint32_t* fragments) {
    auto* dst = view[side].pixels + padding*width;
    auto& band = dirty[side];
    const auto prev = band;
    loadTurn();
    for (int y=band.first; y<band.end; ++y)
        unpack(dst + y*width, base[side].pixels + y*stride);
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
    // Reject unsupported projections before sampling outside the prepared images.
    if (focal > 120 || focal < 79 || p.horizon < 66 || p.horizon > 94) return false;
    const auto& src = baseCamera.projection;
    const Pose pose{baseCamera.x.raw(), baseCamera.y.raw(), camera.z.raw(),
                    src.pitch.raw(), src.verticalFov.raw()};
    if (!poses[side].matches(pose)) return false;
    // Camera Y points up and source rows point down. On the same
    // 16-unit plane as X, Q8 displacement gives a Q12 offset in
    // full pixels. Keep fractional half-rows until the final lookup.
    const int sourceF = (src.focalDistance+128)>>8;
    if (sourceF < 79 || sourceF > 120) return false;
    const int dy = camera.y.raw() - pose.y;
    const int origin = (2*padding+src.horizon)*2048 - (sourceF*dy >> 1);
    if (unsigned(origin) >= ((height+2*padding)<<12)) return false;
    refresh(side, page, fragments);
    if (!publish(page)) return false;
    project(turn, focal, p.horizon, fragments, sourceF, origin, camera.x.raw() - pose.x);
    return true;
}
}
#endif
