#pragma once

// Private raster kernels. Include once in the translation unit that owns
// the endpoint images. The uncached comparison uses the same sampler.
#include "Turn.hpp"
#include "game/level/Level.hpp"
#include "system/TurnBackground.hpp"
#include "system/ActorTiles.hpp"
#include "math/division.hpp"

namespace turns {
namespace {
static_assert(bank < 16, "reserve one opaque OBJ palette before the actor banks");
// Retain the wall suffix and its interleaved affine coefficients for page reuse.
// Twelve double-size sprites cover 256 x 192, clipped to the 240 x 160 display.
[[maybe_unused]] GBA_COLD_CODE bool publish(ObjFrame& page) {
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

inline int clamp(int value, int limit) {
    return value < 0 ? 0 : value >= limit ? limit-1 : value;
}

#if !defined(SHOP_ELBOW) || !defined(SHOP_GAME)
// 120 visible samples. A power-of-two stride keeps the vertical fetch cheap.
// base contains static layers. view adds the live actor pass.
constexpr int width = 128, height = imageRows;
static_assert(complete == 1 + height + storedPadding);
// Cached turns clamp out-of-range source rows in the projection kernel.
// Keep the overscan in the ray calculation to preserve the same zoom.
constexpr int pitch = cached ? 64 : width;
// A group of eight samples occupies one word. Columns 0..3 occupy the
// low nibbles, columns 4..7 the high ones. A column uses a constant shift.
constexpr unsigned columnByte(unsigned x) { return (x>>3)*4 + (x&3); }
struct alignas(4) Surface { uint8_t pixels[(height + 2*storedPadding)*pitch]; };
struct Band { int first, end; };
#ifdef SHOP_GAME
EWRAM_BSS Surface view[level::cameraPath::imageCount];
#else
EWRAM_BSS Surface view[2];
struct Pose {
    int x, y, z, pitch, fov;
    bool matches(const Pose& other) const {
        return x == other.x && y == other.y && z == other.z &&
               pitch == other.pitch && fov == other.fov;
    }
};
EWRAM_BSS Pose poses[2];
EWRAM_BSS Band dirty[2];
#endif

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
// With caching enabled only one job owns the raster workspace at a time.
EWRAM_BSS Source source[cached ? 1 : 2]{};
EWRAM_BSS MapDepthFrame scratchDepth;
#ifndef SHOP_GAME
EWRAM_BSS bool built[2];
#endif

TURN_CODE __attribute__((noinline)) void span(uint8_t* row, const AffineLayerLine& line,
                                  unsigned block, const PortalFrame& portal) {
    constexpr int size = generated::assets::affineMapSize;
    const int v = line.Y >> 8;
    if (unsigned(v) >= mapRows()*8) return;
    const auto* tiles = cellData() + (v>>3)*size;
    const auto* pixels = blockPixels(block);
    const unsigned bytes = layout.start[block+1]-layout.start[block];
    const unsigned origin = (v&7)<<3;
    int x = line.left>>1;
    const int stop = line.right>>1;
    const int step = 2*line.PA;
    int u = line.X + (2*x+1)*line.PA;
#if defined(TURN_CROWD) && defined(TURN_STAGED)
    // Repeated samples of a magnified texel need just one tile and
    // pixel fetch. A transparent sample leaves each destination intact.
    int last = -1, lastPixel = -1;
    unsigned cachedIndex = 0;
    unsigned base = 0;
#endif
    for (; x < stop; ++x, u += step) {
        if (unsigned(u) >= size*2048) continue;
#if defined(TURN_CROWD) && defined(TURN_STAGED)
        if ((u>>8) == lastPixel) {
            if (cachedIndex) row[x] = cachedIndex;
            continue;
        }
        lastPixel = u>>8;
        cachedIndex = 0;
        if ((u>>11) != last) {
            last = u>>11;
            base = origin + tiles[last]*64;
        }
        unsigned address = base + ((u>>8)&7);
#else
        unsigned address = origin + tiles[u>>11]*64 + ((u>>8)&7);
#endif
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
#if defined(TURN_CROWD) && defined(TURN_STAGED)
        if (index) row[x] = cachedIndex = (index&15) ? index&15 : 1;
#else
        if (index) row[x] = (index&15) ? index&15 : 1;
#endif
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

#if !defined(SHOP_GAME) || !defined(SHOP_FOLDED)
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
#if defined(TURN_CROWD) && defined(TURN_STAGED)
        // Level billboards have independent U and V. Trim the doubled
        // affine box once. Both resident and masked patches use the same
        // 1D tile order. The turn pass has no wall suffix in the stream.
        const unsigned tile = o.attr2 & 1023;
        const bool stored = tile < FirstStreamTile;
        if (!pb && !pc && (stored || (!page.wallWordCount &&
            (tile - FirstStreamTile)*8 + w*h/8 <= page.fragmentWords))) {
            int lo = x0, hi = x1;
            int startU = w*128 + pa*dx;
            while (lo < hi && unsigned(startU) >= unsigned(w*256)) {
                startU += 2*pa;
                ++lo;
            }
            while (lo < hi && unsigned(startU+2*pa*(hi-lo-1)) >= unsigned(w*256)) --hi;
            const auto* tiles = stored ? residentActorTiles() + tile*16 :
                reinterpret_cast<const uint16_t*>(fragments + (tile - FirstStreamTile)*8);
            int v = h*128 + pd*(y0*2+1-top-h*scale/2);
            for (int y = y0; y < y1; ++y, v += 2*pd) {
                if (unsigned(v) >= unsigned(h*256)) continue;
                const auto* row = tiles + (v>>11)*(w*2) + ((v>>7)&14);
                int u = startU;
                for (int x = lo; x < hi; ++x, u += 2*pa) {
                    const unsigned bits = row[(u>>11)*16 + ((u>>10)&1)];
                    const unsigned index = (bits >> ((u>>6)&12)) & 15;
                    if (!index) continue;
                    auto& cell = dst[y*pitch+columnByte(x)];
                    const unsigned shift = x&4;
                    cell = (cell & ~(15u << shift)) | (palette[index] << shift);
                }
            }
            continue;
        }
#endif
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
                if (!(bits&15)) continue;
                const unsigned pixel = palette[bits&15];
                if constexpr (cached) {
                    auto& cell = dst[y*pitch + columnByte(x)];
                    const unsigned shift = x&4;
                    cell = (cell & ~(15u << shift)) | (pixel << shift);
                } else {
                    dst[y*width+x] = pixel;
                }
            }
        }
    }
}

#endif

// Q12 sin(pi/2 * smoothstep(i/16)). All angles share the same pair of views.
constexpr int16_t sine[] = {0,72,276,592,995,1459,1953,2443,2896,3288,3600,3827,3973,4053,4087,4095,4096};
static_assert(sizeof(sine)/sizeof(sine[0]) == steps+1);
#ifndef TURN_CACHE_PADDING
// Each cache row is word aligned, including its 8 spare columns.
__attribute__((noinline)) TURN_CODE void copyRow(uint8_t* dst, const uint8_t* src) {
    auto* out = reinterpret_cast<uint32_t*>(dst);
    const auto* in = reinterpret_cast<const uint32_t*>(src);
    #pragma GCC unroll 8
    for (unsigned i = 0; i < width/4; ++i) out[i] = in[i];
}

#endif

// A common depth for both images. Interpolate the eye's signed advance
// between the two local axes. This keeps vertical magnification continuous
// at the diagonal. Every pixel in a column uses the same transform.
struct Warp { int zoom, shift; };
#ifdef TURN_SWING
// Boom travel in Q8. The quartic envelope and its derivative vanish at
// both anchors. Resolve in the rail's moving frame before mirroring.
static_assert(TURN_SWING > 0 && TURN_SWING <= 384);
constexpr int swing(int step) {
    const int arc = step * (steps-step);
    return (TURN_SWING * arc * arc + 2048) >> 12;
}
static_assert(!swing(0) && !swing(steps) && swing(8) == TURN_SWING);
#endif
inline void makeWarps(Warp* warps, Turn turn, int f) {
    const int step = turn.step;
    constexpr int depth = 16*256; // Q8 world units
    // Q12 inverse zoom <= 1 + reach/depth. With the diagonal ray
    // factor of sqrt(2), the vertical step fits the overscan interval.
    static_assert(reach*6 <= depth);
    auto eye = turnEye(step);
#ifdef TURN_SWING
    const int boom = swing(step);
    eye.right -= (boom*sine[steps-step]+2048)>>12;
    eye.forward += (boom*sine[step]+2048)>>12;
#endif
    int s = sine[step];
#ifdef SHOP_GAME
    if (turn.curve) {
        eye = {turn.curve->right, turn.curve->forward};
        s = turn.curve->sine;
    }
#endif
    const int advance = eye.forward + reach;
    const int weight = (s*s) >> 12;
    const int dz = advance + (((eye.right-reach-advance)*weight + 2048)>>12);
    const int zoom = 4096 - dz*4096/depth;
    warps[0] = {zoom, f*(eye.right*4096/depth)};
    warps[1] = {zoom, f*(-eye.forward*4096/depth)};
}

// Wide lenses can see beyond 45 degrees. Slide the cut to the edge
// at either anchor so adjoining bends sample only their shared image.
constexpr int planeCut(int c, int s, int f) {
    return (c-s)*(f < 120 ? 120-f : 0);
}

[[maybe_unused]] __attribute__((noinline))
TURN_CODE void project(Turn turn, int f, int horizon, uint32_t* out,
                       int sourceF, int origin, int dx) {
    const int step = turn.step;
    int c = sine[steps-step], s = sine[step];
#ifdef TURN_SWING
    // The operator trails the pan, catches up and settles. Rotate both
    // axes by a small signed Q12 angle, keeping the optical center fixed.
    const int pan = swing(step)*(step-8)/3;
    const int scale = 4096 - ((pan*pan+4096)>>13);
    const int prior = c;
    c = (c*scale - s*pan + 2048)>>12;
    s = (s*scale + prior*pan + 2048)>>12;
#endif
    Warp warps[2];
#ifdef SHOP_GAME
    if (turn.curve) {
        c = turn.curve->cosine;
        s = turn.curve->sine;
    }
#endif
    makeWarps(warps, turn, sourceF);
    // Reflect the ray into canonical turn space and the source coordinate
    // back out. Mirroring just the output would reverse text and actors.
    const int hand = turn.left ? -1 : 1;
    // Translate the live eye into each source plane after reflection.
    // dx is Q8 and depth is 16 units, so dx/depth in Q12 is dx.
    warps[0].shift = hand*warps[0].shift + sourceF*dx;
    warps[1].shift = hand*warps[1].shift + sourceF*dx;
#ifdef TURN_CACHE_PADDING
    // First/last samples sit (1-horizon)/2 and (159-horizon)/2
    // slopes from the shifted Q12 origin. Bound before the hot loop.
    const int top = fixedRatioQ16(origin, (horizon-1)<<15);
    const int bottom = fixedRatioQ16(((height+2*padding)<<12)-1-origin, (159-horizon)<<15);
    const int limit = top < bottom ? top : bottom;
#endif
#ifdef SHOP_GAME
    const int cut = planeCut(c,s,f);
#else
    constexpr int cut = 0;
#endif
    for (int x = 0; x < 120; ++x) {
        int q = hand*(2*x+1-120);
        int X = c*q + s*f, Z = c*f - s*q;
        bool side = X-Z > cut;
        int d = side ? X : Z;
        int ray = fixedRatioQ16(sourceF<<8, d);
        int lateral = (hand*(side ? -Z : X)) >> 8;
        const auto& warp = warps[side];
        const int slope = (ray*warp.zoom)>>12;
        const int col = 60 + ((lateral*slope + warp.shift*16) >> 17);
#ifdef TURN_CACHE_PADDING
        const int scale = slope < limit ? slope : limit;
#else
        const int scale = slope;
#endif
        const unsigned column = clamp(col,120);
#ifdef SHOP_GAME
        const Surface* plane = view + (side ? turn.curve->exitImage : turn.curve->image);
#else
        const Surface* plane = view + side;
#endif
        auto* src = plane->pixels + (cached ? columnByte(column) : column);
        const auto pixel = [=](int row) -> uint32_t {
            if constexpr (cached) return (src[row*pitch] >> (column&4)) & 15;
            return src[row*pitch];
        };
        int v = origin + ((1-horizon)*scale>>1);
#ifdef TURN_CACHE_PADDING
        v -= padding<<12;
        // With a positive step, a single unsigned comparison covers
        // both ends of the eight-pixel word. Clamp only boundary words.
        const unsigned interior = (height<<12) - 7*scale;
#endif
        // Transpose in OAM. Eight vertically adjacent samples make a tile word.
        int offset = (x>>5)*128 + ((x>>3)&3)*32 + (x&7);
        for (int b = 0; b < 10; ++b) {
            uint32_t bits = 0;
#ifdef TURN_CACHE_PADDING
            if (unsigned(v) >= interior) {
                #pragma GCC unroll 8
                for (int k = 0; k < 8; ++k, v += scale)
                    bits |= pixel(clamp(v>>12,height)) << (4*k);
            } else
#endif
            {
                #pragma GCC unroll 8
                for (int k = 0; k < 8; ++k, v += scale)
                    bits |= pixel(v>>12) << (4*k);
            }
            out[offset + (b>>2)*512 + (b&3)*8] = bits;
        }
    }
}
#endif
}

} // namespace turns
