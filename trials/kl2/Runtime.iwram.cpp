#include "Turn.hpp"
#if KL2_SINGLE
#include "game/level/Level.hpp"
#else
#include "Depth.hpp"
#endif
#include "system/RenderCode.hpp"
#include "system/Background.hpp"
#include "system/ActorTiles.hpp"
#include "system/Optimize.hpp"
#include "math/division.hpp"

namespace shop {
namespace {
// Retain the wall suffix and its interleaved affine coefficients for page reuse.
// Twelve double-size sprites cover 256 x 192, clipped to the 240 x 160 display.
GBA_COLD_CODE bool publish(ObjFrame& page) {
    constexpr unsigned count = 12;
    constexpr unsigned words = 12 * 128;
    static_assert(words <= FragmentWords);
    // The opaque overlay replaces all actors, including any clipped fragments.
    const unsigned walls = page.entryCount - page.actorCount;
    if (walls + count > MaxObjEntries || page.wallCycles + 4 * objCycles(64) > ObjScanlineCycles) return false;
    const unsigned matrix = internMatrix(page, {0, 128, 128, 0});
    if (matrix == MaxObjAffineMatrices) return false;
    const unsigned base = FirstStreamTile + page.wallWordCount / 8;
    page.fragmentWords = words;
    for (unsigned k = 0; k < walls; ++k) {
        const unsigned i = count > page.actorCount ? walls - 1 - k : k;
        auto& dst = page.oam[i + count];
        const auto& src = page.oam[i + page.actorCount];
        dst.attr0 = src.attr0;
        dst.attr1 = src.attr1;
        dst.attr2 = src.attr2;
    }
    for (unsigned i = 0; i < count; ++i) {
        auto& o = page.oam[i];
        o.attr0 = (i / 4) * 64 | 0x300;
        o.attr1 = (i % 4) * 64 | (matrix << 9) | 0x8000;
        o.attr2 = (bank << 12) | (base + i * 16);
    }
    page.entryCount = walls + count;
    page.actorCount = count;
    return true;
}

// 120 visible samples. A power-of-two stride keeps the vertical fetch cheap.
// base contains static layers. view adds a live actor pass and edge padding.
constexpr int width = 128, height = 80;
static_assert(complete == 1 + height + 32);
constexpr int stride = KL2_CHAIN ? 120 : width;
struct alignas(4) Image { uint8_t pixels[height * stride]; };
EWRAM_BSS Image base[2];
struct alignas(4) Surface { uint8_t pixels[(height + 64)*width]; };
EWRAM_BSS Surface view[2];
struct Pose {
    int x, y, z, pitch, fov;
    bool matches(const Pose& other) const {
        return x == other.x && y == other.y && z == other.z &&
               pitch == other.pitch && fov == other.fov;
    }
};
EWRAM_BSS Pose poses[2];
#if KL2_CHAIN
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
#endif
struct Band { int first, end; };
EWRAM_BSS Band dirty[2];

// Palette zero would punch a hole in the overlay. Reserve it for the source.
struct Remap {
    uint8_t color[256]{};
    constexpr Remap() {
        using generated::assets::objPalette;
        for (int i = 0; i < 256; ++i) {
            int best = 4096;
            for (int j = 1; j < 16; ++j) {
                int error = 0;
                for (int shift = 0; shift <= 10; shift += 5) {
                    int diff = ((objPalette[i] >> shift) & 31) -
                               ((objPalette[bank*16+j] >> shift) & 31);
                    error += diff*diff;
                }
                if (error < best) { best = error; color[i] = j; }
            }
        }
    }
};
constexpr Remap remap{};

// A private geometry pass supplies the same windows, side strips and portal
// tiles as the live renderer. Do not run the actor pass here. On hardware
// its fragment buffer belongs to the frame about to be published.
struct Source {
    RenderFrame frame;
    LightingFrame light;
    ObjFrame page;
};
// The four-room profile needs the software portal cache. Serialize the two
// builds there, retaining only completed pixels when switching endpoints.
EWRAM_BSS Source source[KL2_CHAIN ? 1 : 2];
EWRAM_BSS MapDepthFrame scratchDepth;
EWRAM_BSS bool built[2];

// The chain borrows the same execution address as geometry and actors.
// Load from resident code only. All calls inside this phase stay in the
// same overlay or use resident helpers, including during interrupts.
#if KL2_CHAIN && defined(SYS_GBA)
extern "C" const unsigned __load_start_iwram2[], __load_stop_iwram2[];
#define TURN_CODE __attribute__((section(".iwram2")))
inline void loadTurn() { renderCode::load(__load_start_iwram2, __load_stop_iwram2); }
#else
#define TURN_CODE
inline void loadTurn() {}
#endif

TURN_CODE __attribute__((noinline)) void span(uint8_t* row, const AffineLayerLine& line,
                                  unsigned block, const PortalFrame& portal) {
    constexpr int size = generated::assets::affineMapSize;
    const int v = line.Y >> 8;
    if (unsigned(v) >= mapRows()*8) return;
    const auto* tiles = cells + (v>>3)*size;
    const auto* pixels = blockPixels(block);
    const unsigned bytes = layout.start[block+1]-layout.start[block];
    const unsigned origin = (v&7)<<3;
    int x = line.left>>1;
    const int stop = line.right>>1;
    const int step = 2*line.PA;
    int u = line.X + (2*x+1)*line.PA;
    for (; x < stop; ++x, u += step) {
        if (unsigned(u) >= size*2048) continue;
        unsigned address = origin + tiles[u>>11]*64 + ((u>>8)&7);
        unsigned index;
        if (address < bytes) {
            index = pixels[address];
        } else {
            address += block*16384;
            if (address < sizeof(generated::assets::tiles)) continue;
            address -= portal.firstTile*64;
            if (address >= portal.tileCount()*64) continue;
            index = reinterpret_cast<const uint8_t*>(portal.words)[address];
        }
        if (index) row[x] = (index&15) ? index&15 : 1;
    }
}

__attribute__((always_inline)) inline
void strip(uint8_t* row, int x, int last, int v, int step, unsigned limit, int size,
           int baseWord, const ObjFrame& page, int shift, const uint8_t* color) {
    for (; x < last; ++x, v += step) {
        if (unsigned(v) >= limit) continue;
        const int word = baseWord + (v>>11)*size + ((v>>8)&7);
        if (unsigned(word) >= page.wallWordCount) continue;
        const int pixel = (page.words[word] >> shift) & 15;
        if (pixel) row[x] = color[pixel];
    }
}

GBA_OPTIMIZE("Os", "no-tree-loop-distribute-patterns") __attribute__((noinline))
TURN_CODE void staticRow(uint8_t* row, int y, const Layers& src) {
    const auto& page = src.page;
    // Fill in words. The freestanding byte fill is costly per scanline.
    for (int i = 0; i < width; i += 4) {
        const uint32_t dark = 0x01010101;
        __builtin_memcpy(row + i, &dark, sizeof(dark));
    }
    // Wall strips are transposed 2x samples. Within this screen row each
    // column selects one source word, with a common nibble shift.
    for (int i = page.entryCount - 1; i >= page.actorCount; --i) {
        const auto& o = page.oam[i];
        const bool slim = o.attr0 & 0x8000;
        const int size = slim || !(o.attr1 & 0x8000) ? 16 : 32;
        int top = o.attr0 & 255;
        if (top >= 160) top -= 256;
        if (unsigned(y-top) >= unsigned(2*size)) continue;
        int left = o.attr1 & 511;
        if (left >= 256) left -= 512;
        const int half = slim ? 8 : size;
        const int u = (y-top)>>1;
        const int pc = page.oam[((o.attr1>>9)&31)*4+2].affine;
        const int tile = (o.attr2 & 1023) - FirstStreamTile + (u>>3);
        const auto* color = remap.color + (o.attr2>>12)*16;
        int x = left < 0 ? 0 : left/2;
        const int last = left + 2*half > 240 ? 120 : (left>>1) + half;
        int v = (slim ? 32 : size)*128 + pc*(2*x+1-left-half);
        strip(row, x, last, v, pc*2, (slim ? 32 : size)*256, size, tile*8,
              page, 4*(u&7), color);
    }

    const auto& light = src.light.rows[y];
    if (src.frame.flags[y] & 2)
        span(row, renderLayer(src.frame, y, 1), light.back.bank, page.portal);
    if (src.frame.flags[y] & 1)
        span(row, renderLayer(src.frame, y, 0), light.front.bank, page.portal);
}

GBA_OPTIMIZE("Os") __attribute__((noinline))
TURN_CODE void objects(uint8_t* dst, const ObjFrame& page, const uint32_t* fragments,
             int start, int end, Band* band = nullptr) {
    // Reverse OAM order. Each visible object only visits its own bounding box.
    // Omit semi-transparent shadows and unsupported 8-bit objects.
    constexpr uint8_t dimensions[3][4] = {{8,16,32,64},{16,32,32,64},{8,8,16,32}};
    for (int i = end-1; i >= start; --i) {
        const auto& o = page.oam[i];
        const bool affine = o.attr0 & 256;
        if (o.attr0 & 0x2c00 || (!affine && (o.attr0&512))) continue;
        const int shape = o.attr0 >> 14, size = o.attr1 >> 14;
        if (shape == 3) continue;
        const int w = dimensions[shape][size], h = dimensions[shape ? 3-shape : 0][size];
        const int scale = (o.attr0 & 512) ? 2 : 1;
        int left = o.attr1 & 511, top = o.attr0 & 255;
        if (left >= 256) left -= 512;
        if (top >= (h*scale == 128 ? 129 : 160)) top -= 256;
        const auto* m = page.oam + ((o.attr1 >> 9)&31)*4;
        const int pa = affine ? m[0].affine : 256, pb = affine ? m[1].affine : 0;
        const int pc = affine ? m[2].affine : 0, pd = affine ? m[3].affine : 256;
        const int x0 = left < 0 ? 0 : left/2, y0 = top < 0 ? 0 : top/2;
        const int x1 = left+w*scale > 240 ? 120 : (left+w*scale)>>1;
        const int y1 = top+h*scale > 160 ? height : (top+h*scale)>>1;
        if (y0 >= y1 || x0 >= x1) continue;
        if (band) {
            if (y0 < band->first) band->first = y0;
            if (y1 > band->end) band->end = y1;
        }
        const int dx = x0*2+1-left-w*scale/2;
        const auto* palette = remap.color + (o.attr2 >> 12)*16;
        for (int y = y0; y < y1; ++y) {
            int dy = y*2+1-top-h*scale/2;
            int u = w*128 + pa*dx + pb*dy, v = h*128 + pc*dx + pd*dy;
            for (int x = x0; x < x1; ++x, u += 2*pa, v += 2*pc) {
                if (unsigned(u) >= unsigned(w*256) || unsigned(v) >= unsigned(h*256)) continue;
                unsigned tile = (o.attr2 & 1023) + (v>>11)*(w>>3) + (u>>11);
                unsigned word = tile*8 + ((v>>8)&7);
                unsigned bits;
                if (tile < FirstStreamTile) {
                    bits = residentActorTiles()[word*2 + ((u>>10)&1)];
                    bits >>= (u>>6)&12;
                } else {
                    word -= FirstStreamTile*8;
                    if (word >= unsigned(page.wallWordCount + page.fragmentWords)) continue;
                    bits = word < page.wallWordCount ? page.words[word] : fragments[word-page.wallWordCount];
                    bits >>= (u>>6)&28;
                }
                if (bits&15) dst[y*width+x] = palette[bits&15];
            }
        }
    }
}

// Q12 sin(pi/2 * smoothstep(i/16)). All angles share the same pair of views.
constexpr int16_t sine[] = {0,72,276,592,995,1459,1953,2443,2896,3288,3600,3827,3973,4053,4087,4095,4096};
static_assert(sizeof(sine)/sizeof(sine[0]) == steps+1);
inline int clamp(int value, int limit) {
    return value < 0 ? 0 : value >= limit ? limit-1 : value;
}
#if KL2_SINGLE
// A common depth for both images. Interpolate the eye's signed advance
// between the two local axes. This keeps vertical magnification continuous
// at the diagonal. Every pixel in a column uses the same transform.
struct Warp { int zoom, shift; };
inline void makeWarps(Warp* warps, int step, int f) {
    constexpr int depth = 16*256; // Q8 world units
    // Q12 inverse zoom <= 1 + reach/depth. With the diagonal ray
    // factor of sqrt(2), the vertical step fits the 32 padded rows.
    static_assert(reach*6 <= depth);
    const auto eye = turnEye(step);
    const int advance = eye.forward + reach;
    const int weight = (sine[step]*sine[step]) >> 12;
    const int dz = advance + (((eye.right-reach-advance)*weight + 2048)>>12);
    const int zoom = 4096 - dz*4096/depth;
    warps[0] = {zoom, f*(eye.right*4096/depth)};
    warps[1] = {zoom, f*(-eye.forward*4096/depth)};
}
#else
struct Plane {
    int zoom, shift, vertical;
};
struct Warp {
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
GBA_COLD_CODE void makeWarps(Warp* warps, int step, int f) {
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

#endif

__attribute__((noinline))
TURN_CODE void project(Turn turn, int f, int horizon, uint32_t* out,
                       int sourceF, int origin, int dx) {
    const int step = turn.step;
    const int c = sine[steps-step], s = sine[step];
    Warp warps[2];
    makeWarps(warps, step, sourceF);
#if KL2_SINGLE
    // Reflect the ray into canonical turn space and the source coordinate
    // back out. Mirroring just the output would reverse text and actors.
    const int hand = turn.left ? -1 : 1;
    // Translate the live eye into each source plane after reflection.
    // dx is Q8 and depth is 16 units, so dx/depth in Q12 is dx.
    warps[0].shift = hand*warps[0].shift + sourceF*dx;
    warps[1].shift = hand*warps[1].shift + sourceF*dx;
#if KL2_CHAIN
    // First/last samples sit (1-horizon)/2 and (159-horizon)/2
    // slopes from the shifted Q12 origin. Bound before the hot loop.
    const int top = fixedRatioQ16(origin, (horizon-1)<<15);
    const int bottom = fixedRatioQ16(((height+64)<<12)-1-origin, (159-horizon)<<15);
    const int limit = top < bottom ? top : bottom;
#endif
#else
    constexpr int hand = 1;
#endif
    for (int x = 0; x < 120; ++x) {
        int q = hand*(2*x+1-120);
        int X = c*q + s*f, Z = c*f - s*q;
        bool side = X > Z;
        int d = side ? X : Z;
        int ray = fixedRatioQ16(sourceF<<8, d);
        int lateral = (hand*(side ? -Z : X)) >> 8;
        const auto& warp = warps[side];
#if KL2_SINGLE
        const int slope = (ray*warp.zoom)>>12;
        const int col = 60 + ((lateral*slope + warp.shift*16) >> 17);
#if KL2_CHAIN
        const int scale = slope < limit ? slope : limit;
#else
        const int scale = slope;
#endif
        auto* src = view[side].pixels + clamp(col,120);
#else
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
#endif
        int v = origin + ((1-horizon)*scale>>1);
        // Transpose in OAM. Eight vertically adjacent samples make a tile word.
        int offset = (x>>5)*128 + ((x>>3)&3)*32 + (x&7);
        for (int b = 0; b < 10; ++b) {
#if !KL2_SINGLE
            if (!near && (16*b+15-horizon)*slope >= warp.railTop) {
                near = true;
                scale = nearScale;
                src = column(warp.rail);
                v = (32<<12) + horizon*2048 + ((16*b+1-horizon)*scale>>1);
            }
#endif
            uint32_t bits = 0;
            #pragma GCC unroll 8
            for (int k = 0; k < 8; ++k, v += scale)
                bits |= uint32_t(src[(v>>12)*width]) << (4*k);
            out[offset + (b>>2)*512 + (b&3)*8] = bits;
        }
    }
}
}

EWRAM_BSS unsigned progress[2];
#if KL2_CHAIN
EWRAM_BSS unsigned activeBuilds;
#endif
GBA_COLD_CODE void request(const Camera& camera, MapCoord front, MapCoord back, unsigned slot) {
#if KL2_CHAIN
    const bool switched = shift != 4*slot;
    shift = 4*slot;
    bool changed = false;
#endif
    for (unsigned i = 0; i < 2; ++i) {
        Pose pose{camera.x.raw(), camera.y.raw(), (i ? back : front).raw(),
                  camera.projection.pitch.raw(), camera.projection.verticalFov.raw()};
#if KL2_CHAIN
        if (!switched && poses[i].matches(pose)) continue;
        changed = true;
        const bool resume = pending.valid && pending.slot == slot && pending.side == i &&
                            pending.pose.matches(pose);
        cachedRows[i] = resume ? pending.rows : saved[slot][i].matches(pose) ? height : 0;
        if (cachedRows[i] < height) saved[slot][i] = {};
#else
        if (poses[i].matches(pose)) continue;
#endif
        poses[i] = pose;
        progress[i] = 0;
#if KL2_CHAIN
        built[i] = resume;
#else
        built[i] = false;
#endif
    }
#if KL2_CHAIN
    if (changed) pending.valid = false;
#endif
}

GBA_COLD_CODE bool raster(const Camera& current, unsigned side, int z) {
    auto camera = current;
    camera.z = MapCoord::fromRaw(z);
    const auto& map = level::runtime;
    const auto sector = locateSector(map, camera.y, camera.z);
    if (sector == bsp::InvalidId) return false;
    auto& s = source[KL2_CHAIN ? 0 : side];
    renderCode::geometry();
    return !rasterizeView(map, camera, sector, s.frame, s.light, scratchDepth, &s.page);
}

GBA_COLD_CODE bool buildGeometry(const Camera& current, unsigned side) {
#if KL2_CHAIN
    ++activeBuilds;
#endif
    if (!raster(current,side,poses[side].z)) return false;
    if constexpr (KL2_CHAIN) built[!side] = false;
    built[side] = true;
    // Live rows can survive stepping away from a partially sampled endpoint.
    if (!progress[side]) progress[side] = 1;
    return true;
}

// Each cache row is word aligned, including its 8 spare columns.
__attribute__((noinline)) TURN_CODE void copyRow(uint8_t* dst, const uint8_t* src) {
    auto* out = reinterpret_cast<uint32_t*>(dst);
    const auto* in = reinterpret_cast<const uint32_t*>(src);
    #if !KL2_CHAIN
    #pragma GCC unroll 8
    #endif
    for (unsigned i = 0; i < width/4; ++i) out[i] = in[i];
}

GBA_COLD_CODE bool needsGeometry(unsigned side) {
#if KL2_CHAIN
    if (cachedRows[side]==height) return false;
#endif
    return !built[side] && progress[side] < complete;
}

GBA_COLD_CODE Layers layers(unsigned side) {
    auto& s = source[KL2_CHAIN ? 0 : side];
    return {s.frame, s.light, s.page};
}

#if KL2_CHAIN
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
GBA_COLD_CODE bool predict(const Camera& c, int index) {
    const auto& next = elbows[index];
    const unsigned slot = index&1;
    for (unsigned i=0; i<2; ++i) {
        Pose pose{c.x.raw(),c.y.raw(),i ? next.outZ : next.inZ,
                  c.projection.pitch.raw(),c.projection.verticalFov.raw()};
        if (saved[slot][i].matches(pose)) continue;
        saved[slot][i] = {};
        if (!raster(c,i,pose.z)) return false;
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
#endif

GBA_COLD_CODE void beginSampling() { loadTurn(); }

GBA_OPTIMIZE("Os") TURN_CODE void sample(unsigned side, const Layers& src) {
    auto& cursor = progress[side];
    if (!cursor) cursor = 1;
    int y = cursor - 1;
    auto* dst = view[side].pixels + 32*width;
    if (y < height) {
        auto* row = base[side].pixels + y*stride;
#if KL2_CHAIN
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
#else
        staticRow(row, 2*y+1, src);
        copyRow(dst + y*width, row);
#endif
    } else {
        int pad = y - height;
        constexpr int batch = KL2_CHAIN ? 4 : 1;
        for (int i=0; i<batch; ++i, ++pad) {
            copyRow(dst - (pad+1)*width, dst);
            copyRow(dst + (height+pad)*width, dst + (height-1)*width);
        }
        cursor += batch-1;
    }
    if (++cursor == complete) {
        dirty[side] = {height,0};
#if KL2_CHAIN
        saved[shift/4][side] = poses[side];
#endif
    }
}

GBA_COLD_CODE void refresh(bool side, const ObjFrame& page, const uint32_t* fragments) {
    auto* dst = view[side].pixels + 32*width;
    auto& band = dirty[side];
    const auto prev = band;
    loadTurn();
#if KL2_CHAIN
    for (int y=band.first; y<band.end; ++y)
        unpack(dst + y*width, base[side].pixels + y*stride);
#else
    if (band.first < band.end)
        __builtin_memcpy(dst + band.first*width, base[side].pixels + band.first*width,
                         (band.end - band.first)*width);
#endif
    band = {height, 0};
    objects(dst, page, fragments, 0, page.actorCount, &band);
    if (!band.first || !prev.first)
        for (int y = 1; y <= 32; ++y) copyRow(dst - y*width, dst);
    if (band.end == height || prev.end == height)
        for (int y = height; y < height+32; ++y)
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
    if (KL2_CHAIN || !turn.entering) refresh(side, page, fragments);
    if (poses[!side].fov != pose.fov || poses[!side].pitch != pose.pitch || !publish(page))
        return false;
    if (!KL2_CHAIN && turn.entering) loadTurn();
#if KL2_CHAIN
    // Camera Y points up and source rows point down. On the same
    // 16-unit plane as X, Q8 displacement gives a Q12 offset in
    // full pixels. Keep fractional half-rows until the final lookup.
    const int sourceF = (src.focalDistance+128)>>8;
    const int dy = camera.y.raw() - pose.y;
    const int origin = (64+src.horizon)*2048 - (sourceF*dy >> 1);
    if (unsigned(origin) >= ((height+64)<<12)) return false;
    project(turn, focal, p.horizon, fragments, sourceF, origin, camera.x.raw() - pose.x);
#else
    project(turn, focal, p.horizon, fragments, focal, (64+p.horizon)*2048, 0);
#endif
    return true;
}
}
