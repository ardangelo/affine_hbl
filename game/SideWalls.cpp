#include "gfx/panel.hpp"
#include "World.hpp"
#include "Lighting.hpp"
#include "system/Optimize.hpp"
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
// A level supplies just two 128-byte material profiles. Expand them
// once, before the first wall request. Each entry covers 16 screen rows.
namespace masonry {
constexpr unsigned phases = 64;
constexpr int stepSize = 2;
constexpr int ySlopes = 80 / stepSize, zSlopes = 40 / stepSize;
EWRAM_BSS uint32_t course[phases * (ySlopes + 1)];
EWRAM_BSS uint32_t joint[phases * (zSlopes + 1)];
bool ready;

__attribute__((noinline)) void expand(uint32_t* dst, const uint8_t* src, int slopes) {
    for (int s = 0; s <= slopes; ++s) {
        // Grain repeats on a 1/4-unit grid. As a sample approaches
        // that spacing (16 steps of 1/64), drop its two modulation bits
        // in stages. Keep the brick and mortar codes at every distance.
        const unsigned mask = s < 12 ? ~0u : s < 16 ? 0x77777777u : 0x33333333u;
        int offset[8];
        for (int j = 0; j < 8; ++j)
            offset[j] = ((2 * j - 7) * s * stepSize + 4) >> 3;
        for (unsigned phase = 0; phase < phases; ++phase) {
            unsigned word = 0;
#pragma GCC unroll 8
            for (int j = 0; j < 8; ++j) {
                const unsigned at = (phase * (128 / phases) + offset[j]) & 127;
                word |= unsigned(src[at]) << (4*j);
            }
            *dst++ = word & mask;
        }
    }
}
}
// Pick the four stone shades nearest the mean brightness
// of the BG brick. Store the bias already broadcast to eight nibbles.
// Indices stay in 1..15, so adding the grain cannot carry or punch holes.
struct StoneBias {
    uint32_t words[32]{};
    constexpr StoneBias() {
        for (int light = 0; light <= 31; ++light) {
            int best = 10000;
            for (int index = 1; index <= 9; ++index) {
                int sum = 0;
                for (int i = 0; i < 4; ++i)
                    sum += generated::assets::objPalette[index + 2 * i] & 31;
                int error = 31 * sum - 4 * 14 * light;
                if (error < 0) error = -error;
                if (error < best) {
                    best = error;
                    words[light] = unsigned(index) * 0x11111111u;
                }
            }
        }
    }
};
constexpr StoneBias stoneBias;
inline uint32_t stoneWord(uint32_t n, unsigned bias) {
    return bias + (((n ^ (n >> 2)) & 0x33333333u) << 1);
}
// Eye position in Q12 (Y increases down the texture), ray at the
// center of the first 16 screen rows in Q8 and unit basis in Q12.
struct View {
    int y, z, by, bz, cos, sin, focal, light;
    int panel = 0; // -1 on the right, +1 on the left, zero for procedural masonry
};
// On a vertical side plane f * D / |u| is constant down each column,
// even with pitch. Scale is Q12, focal length is Q8.
inline unsigned lightBias(const View& v, unsigned scale) {
    const unsigned depthQ8 = (scale * unsigned(v.focal) + 2048) >> 12;
    const unsigned level = lighting::level(v.light, depthQ8);
    return stoneBias.words[level];
}
namespace panelRuns {
// A two-pixel step covers at most 1120/4096 of a texel in the
// tabulated range. Seven half steps to either side of a word center
// stay within the adjacent rows. Index runs by the three source shades
// so that every four-shade elevation can share the same lookup.
constexpr int slopes = 10;
constexpr int phases = 16;
// Many slope/phase combinations visit the same sequence of rows.
// Group them at compile time. Only the shade combinations expand at boot.
struct Patterns {
    uint8_t index[slopes + 1][phases]{};
    unsigned key[(slopes + 1) * phases]{};
    unsigned count = 0;
    constexpr Patterns() {
        for (int s = 0; s <= slopes; ++s) {
            for (int phase = 0; phase < phases; ++phase) {
                unsigned pattern = 0;
                for (int i = 0; i < 8; ++i) {
                    const int y = phase * 256 + (2 * i - 7) * s * 56;
                    pattern |= (y < 0 ? 0u : y < 4096 ? 1u : 2u) << (2 * i);
                }
                unsigned n = 0;
                while (n < count && key[n] != pattern) ++n;
                if (n == count) key[count++] = pattern;
                index[s][phase] = n;
            }
        }
    }
};
constexpr Patterns patterns;
constexpr auto& selectors = patterns.index;
EWRAM_BSS unsigned runs[patterns.count][64];
EWRAM_BSS unsigned masks[13][64];
struct Elevation {
    uint8_t triples[17 * 16]{};
    constexpr Elevation() {
        for (int z = 0; z <= 16; ++z)
            for (int y = 0; y < 16; ++y)
                for (int n = 0; n < 3; ++n)
                    triples[16 * z + y] |=
                        (bulkhead::panel[(y + n + 15) & 15][z & 15] - '0') << (2 * n);
    }
};
constexpr Elevation art;

void expand() {
    for (unsigned n = 0; n < patterns.count; ++n) {
        unsigned weight[3]{};
        for (unsigned i = 0; i < 8; ++i)
            weight[(patterns.key[n] >> (2 * i)) & 3] |= 2u << (4 * i);
        for (unsigned code = 0; code < 64; ++code)
            runs[n][code] = weight[0] * (code & 3) +
                            weight[1] * ((code >> 2) & 3) + weight[2] * (code >> 4);
    }
    for (int s = -6; s <= 6; ++s) {
        for (int z = 0; z < 64; ++z) {
            unsigned mask = 0;
            for (int i = 0; i < 8; ++i)
                if (z * 64 + (2 * i - 7) * s * 56 >= 2048)
                    mask |= 15u << (4 * i);
            masks[s + 6][z] = mask;
        }
    }
}
}
IWRAM_CODE GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void panelColumn(uint32_t* dst, const View& v, int scale, int stride) {
    const unsigned bias = lightBias(v, scale);
    const int dy = (scale * v.cos + 1024) >> 11;
    int dz = (scale * v.sin + 1024) >> 11;
    int y = v.y + 32768 - ((scale * v.by + 128) >> 8);
    int z = v.z + ((scale * v.bz + 128) >> 8);
    if (v.panel < 0) {
        z = 65535 - z;
        dz = -dz;
    }
    // Round to a step of 112 in Q12. Re-anchor each 16-pixel
    // word at full precision to bound the effect of quantization.
    const int sy = (dy * 73 + 4096) >> 13;
    const auto* table = panelRuns::selectors[sy > 10 ? 10 : sy];
    // Word destinations for the five small squares or three larger
    // squares with zero through three spare tile rows between them.
    static constexpr uint16_t offsets[5][10] = {
        {0, 8, 32, 40, 64, 72, 96, 104, 128, 136},
        {0, 8, 16, 24, 32, 40, 48, 56, 64, 72},
        {0, 8, 16, 56, 64, 72, 80, 120, 128, 136},
        {0, 8, 16, 88, 96, 104, 112, 184, 192, 200},
        {0, 8, 16, 120, 128, 136, 144, 248, 256, 264},
    };
    const auto* off = offsets[stride < 0 ? 0 : 1 + (stride >> 5)];
    unsigned a = unsigned(y + 128) << 16;
    const auto* tex = panelRuns::art.triples;
    // A shallow pitch often leaves the entire ray column within a
    // single material column. Round the two endpoints outward.
    const int startZ = z - dz * 4, endZ = z + dz * 76;
    if ((startZ >> 12) == (endZ >> 12)) {
        tex += ((z >> 12) & 15) * 16;
        for (int k = 0; k < 10; ++k) {
            dst[off[k]] = bias + panelRuns::runs[table[(a >> 24) & 15]][tex[a >> 28]];
            a += unsigned(dy) << 19;
        }
        return;
    }
    const int sz = (dz * 73 + 4096) >> 13;
    const auto* masks = panelRuns::masks[sz > 6 ? 12 : sz < -6 ? 0 : sz + 6];
    // Straddle the nearest column boundary. The mask selects the
    // second triple for samples beyond it. Quantize Z to 1/64 texel.
    unsigned b = unsigned(z - 2048 + 32) << 16;
    for (int k = 0; k < 10; ++k) {
        const unsigned pos = ((b >> 24) & 240) | (a >> 28);
        const unsigned mask = masks[(b >> 22) & 63];
        const auto* samples = panelRuns::runs[table[(a >> 24) & 15]];
        unsigned word;
        if (!mask)
            word = samples[tex[pos]];
        else if (mask == ~0u)
            word = samples[tex[pos + 16]];
        else
            word = (samples[tex[pos]] & ~mask) | (samples[tex[pos + 16]] & mask);
        dst[off[k]] = bias + word;
        a += unsigned(dy) << 19;
        b += unsigned(dz) << 19;
    }
}
IWRAM_CODE __attribute__((noinline)) void column(uint32_t* dst, const View& v, int scale,
                                                 int stride) {
    // Accumulate full Q12 slopes. Only the slope within a single
    // eight-texel run is quantized for the two material lookups.
    const auto bias = lightBias(v, scale);
    const int dy = (scale * v.cos + 1024) >> 11;
    int dz = (scale * v.sin + 1024) >> 11;
    int sy = (dy + 32) >> 6;
    int b = v.z + ((scale * v.bz + 128) >> 8);
    // Reflect negative steps around the center of the mortar joint.
    if (dz < 0) {
        b = 2 * 3 * 128 - b;
        dz = -dz;
    }
    b += 128;
    int sz = (dz + 32) >> 6;
    if (sy > masonry::ySlopes)
        sy = masonry::ySlopes;
    if (sz > masonry::zSlopes)
        sz = masonry::zSlopes;
    const auto* y = masonry::course + sy * masonry::phases;
    const auto* z = masonry::joint + sz * masonry::phases;
    const int a = v.y - ((scale * v.by + 128) >> 8) + 128;
    // Keep the low 14 Q12 bits at the top of the word. Unsigned
    // addition wraps at four units, and bits 31..26 select the phase.
    // One word covers eight samples, so its increment has three more bits.
    unsigned py = unsigned(a) << 18, pz = unsigned(b) << 18;
    const unsigned stepY = unsigned(dy) << 21, stepZ = unsigned(dz) << 21;
    if (stride < 0) {
#pragma GCC unroll 1
        for (int j = 0; j < 10; ++j) {
            dst[j * 8 - (j >> 1) * stride] = stoneWord(y[py >> 26] & z[pz >> 26], bias);
            py += stepY;
            pz += stepZ;
        }
        return;
    }
#pragma GCC unroll 1
    for (int block = 0; block < 10; ++block) {
        if (block == 3 || block == 7) dst += stride;
        dst[block * 8] = stoneWord(y[py >> 26] & z[pz >> 26], bias);
        py += stepY;
        pz += stepZ;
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
        const auto bias = lightBias(v, scale);
        int sy = (scale + 16) >> 5;
        if (sy > masonry::ySlopes)
            sy = masonry::ySlopes;
        const auto* y = masonry::course + sy * masonry::phases;
        const int a = v.y - ((145 * scale + 1) >> 1) + 128;
        const int b = v.z + int((unsigned(scale) * unsigned(v.bz) + 128) >> 8) + 128;
        const auto mask = masonry::joint[(b >> 8) & 63];
        unsigned py = unsigned(a) << 18;
        // At level pitch dy = 2 * scale.
        const unsigned stepY = unsigned(scale) << 22;
#pragma GCC unroll 1
        for (int k = 0; k < 10; ++k) {
            if (k == 3 || k == 7) out += stride;
            out[k * 8] = stoneWord(y[py >> 26] & mask, bias);
            py += stepY;
        }
    }
}
IWRAM_CODE GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void draw(uint32_t* dst, const View& v, int d, int offset, int stride,
                                        int end, int first) {
    for (int u = offset; u < end; u += 2) {
        const int i = (u - offset) / 2 + first;
        const int scale = int((d * reciprocals.factors[u] + 32768u) >> 16);
        auto* out = stride < 0 ? dst + (i / 8) * 16 + i % 8 : dst + 8 + (i / 8) * 32 + i % 8;
        if (v.panel) {
            panelColumn(out, v, scale > 4096 ? 4096 : scale, stride);
        } else
            column(out, v, scale > 4096 ? 4096 : scale, stride);
    }
}

struct Strip {
    int distance, light, left, end;
    int side, tile, stride;
    bool small;
    int clipEnd, gateDepth, divider, firstRow;

    bool slim() const { return small && stride == 32; }
};

// A tilted doorway can expose different rooms in the same column.
// The midpoint between its jamb and the nearer wall is hidden by opaque
// masonry. Clip there, leaving a margin for the BG's integer window.
__attribute__((noinline)) void trim(uint32_t* dst, const Strip& strip, const View& v) {
    const int end = strip.clipEnd < strip.end ? strip.clipEnd : strip.end;
    const int step = strip.divider * v.sin;
    for (int u = strip.left; u < end; u += 2) {
        const int i = (u - strip.left) / 2 + (strip.slim() ? 4 : 0);
        auto* out = strip.small ? dst + (i / 8) * 16 + i % 8 : dst + 8 + (i / 8) * 32 + i % 8;
        int64_t test =
            int64_t(strip.divider) * (v.bz * 8) - int64_t((2 * u + 1) * 1024) * strip.gateDepth;
        // All subsequent columns have a smaller test. Stop as soon
        // as both ends are covered, rounding the endpoints outward.
        if (test + (step > 0 ? 76 : -4) * step <= 0) break;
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
// One continuous OAM strip spans the body of C, the jamb at the B/C
// boundary and the visible side of B. The two side planes use their
// own depth and light. Project the jamb once per 16-row tile word.
struct Seam {
    int first, last, wallStart, width, light;
    int ratio, step, scale;
};
GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void overlay(uint32_t* dst, const View& v, const Strip& strip,
                                           const Seam& s) {
    const int d = strip.distance, inner = d - s.width;
    const int first = s.first >> 4, last = (s.last - 1) >> 4;
    const int skip = strip.slim() ? 4 : 0;
    int r = s.ratio + s.step * first;
    const auto clamp = [&](int n) {
        return n < strip.left ? strip.left : n > strip.end ? strip.end : n;
    };
    const int scale = s.scale;
    // Doorway B has eight courses across 13.5 units of height.
    // Scale the two-unit stone profile by 16/13.5 (1214 in Q10).
    const int sy = scale > 1050 ? 40 : (scale * 1214 + 16384) >> 15;
    const auto* y = masonry::course + sy * 64;
    for (int k = first; k <= last; ++k, r += s.step) {
        const int jamb = int((int64_t(inner) * r) >> 24);
        const int start = clamp((jamb + 1) & ~1);
        const int stop = clamp((int((int64_t(d) * r) >> 24) + 1) & ~1);
        if (start >= stop) continue;
        const int gap = strip.stride - 32;
        const int off = strip.small ? k * 8 + (k / 2) * 16
                                    : 8 + k * 8 + (k >= 3 ? gap : 0) + (k >= 7 ? gap : 0);
        const int a =
            (((v.y - 26624 - ((scale * (v.by - k * v.cos) + 128) >> 8)) * 1214) >> 10) + 1152;
        const unsigned course = y[(a >> 8) & 63];
        const unsigned mask = course & 0x33333333u;
        const unsigned fg = 0x55555555u + mask;
        const unsigned bg = 0x55555555u + (mask & 0x22222222u);
        const unsigned joint = 0x55555555u + (mask & 0x11111111u);
        unsigned phase = (unsigned((start - jamb) * scale) << 18) + (1u << 28);
        int i = (start - strip.left) / 2 + skip;
        const int n = i + (stop - start) / 2;
        for (; i < n; ++i) {
            const int idx = strip.small ? (i / 8) * 16 + i % 8 : (i / 8) * 32 + i % 8;
            dst[off + idx] = phase < (1u << 29) ? bg : phase >= 7u << 29 ? joint : fg;
            phase += unsigned(scale) << 19;
        }
    }
}
__attribute__((noinline)) void joined(uint32_t* dst, const View& v, const Strip& strip,
                                      const Seam& s) {
    const int d = strip.distance, inner = d - s.width;
    const auto clamp = [&](int n) {
        return n < strip.left ? strip.left : n > strip.end ? strip.end : n;
    };
    const int first = s.first >> 4, last = (s.last - 1) >> 4;
    int r = s.ratio + s.step * first;
    int end = s.ratio + s.step * last;
    const int near = clamp((int((int64_t(inner) * (r > end ? r : end)) >> 24) + 1) & ~1);
    // B's sidewall can also show beside the lintel. Cover its
    // entire span plus one block of rounding slack.
    const int outer = v.sin > 0 ? (s.wallStart >> 4) - 1 : last + 1;
    const int far = clamp((int((int64_t(d) * (s.ratio + s.step * outer)) >> 24) - 2) & ~1);
    const int stride = strip.small ? -16 : strip.stride - 32;
    const int skip = strip.slim() ? 4 : 0;
    if (strip.left < near) {
        View c = v;
        c.light = s.light;
        draw(dst, c, inner, strip.left, stride, near, skip);
    }
    if (far < strip.end) draw(dst, v, d, far, stride, strip.end, skip + (far - strip.left) / 2);
    if ((int64_t(d) * (r > end ? r : end) >> 24) < strip.left ||
        (int64_t(inner) * (r < end ? r : end) >> 24) >= strip.end)
        return;
    overlay(dst, v, strip, s);
}

IWRAM_CODE GBA_OPTIMIZE("Os") __attribute__((noinline))
void shearBody(const Strip& strip, const View& v, uint32_t* dst, const int* shear) {
    const int middle = strip.left + 32;
    for (int u = strip.left; u < strip.end; u += 2) {
        const int i = (u - strip.left) >> 1;
        auto* col = dst + (i >> 3) * 32 + (i & 7);
        int scale = int((strip.distance * reciprocals.factors[u] + 32768u) >> 16);
        if (scale > 4096) scale = 4096;
        const unsigned bias = lightBias(v, scale);
        // Q12 increments per source pixel (four output rows).
        const int dy = (scale * v.cos + 512) >> 10;
        int dz = (scale * v.sin + 512) >> 10;
        const int y = v.y + 32768 - ((scale * v.by + 128) >> 8);
        int z = v.z + ((scale * v.bz + 128) >> 8);
        if (strip.side) {
            dz = -dz;
            z = 65535 - z;
        }
        const auto* index = panelRuns::selectors[dy > 1120 ? 10 : (dy * 73 + 4096) >> 13];
        const auto* maskTable = panelRuns::masks[dz > 672 ? 12 : dz < -672 ? 0 : 6 + ((dz * 73 + 4096) >> 13)];
        const auto* tex = panelRuns::art.triples;
        for (int k = 0; k < 3; ++k) {
            const int dx2 = 2 * (u - middle) + 1;
            const int shift = shear[k] * dx2;
            // Source X = 16 + (row - center)/4 + shift/512.
            // Quantize the min and max addressed texels outward.
            const int pad = shear[k] < 0 ? -shear[k] : shear[k];
            const int lo = ((k ? 4096 : 6144) + shift - pad) >> 12;
            const int hi = ((k == 2 ? 10112 : 12160) + shift + pad) >> 12;
            const int first = lo, last = hi;
            // Shift in 1/128 screen pixels measured from row 7.5.
            const int origin = (128 * k * 64 + 1088) - shift;
            for (int word = first; word <= last; ++word) {
                const int at = origin + (word * 32 - 48) * 128;
                const int a = y + ((dy * at + 256) >> 9);
                const int b = z + ((dz * at + 256) >> 9);
                const auto* row = panelRuns::runs[index[((a + 128) >> 8) & 15]];
                const unsigned iy = ((a + 128) >> 12) & 15;
                unsigned packed;
                if (!dz) {
                    packed = row[tex[iy | ((b >> 8) & 240)]];
                } else {
                    const unsigned pos = iy | (((b - 2016) >> 8) & 240);
                    const unsigned mask = maskTable[((b - 2016) >> 6) & 63];
                    packed = (row[tex[pos]] & ~mask) | (row[tex[pos + 16]] & mask);
                }
                col[word * 8] = packed + bias;
            }
            col += strip.stride;
        }
    }
}

// Vertical samples live in the OBJ's source X axis. For each band,
// shear that axis along the projected wall courses. Evaluate Y and Z
// at the inverse-transformed sample centers, not the old screen grid.
GBA_OPTIMIZE("Os") __attribute__((noinline))
void shearPanel(ObjFrame& frame, const Strip& strip, const View& v, uint32_t* dst) {
    const int middle = strip.left + 32;
    int shear[3];
    for (int k = 0; k < 3; ++k) {
        int ry = v.by - (((17 + k * 128) * v.cos + 16) >> 5);
        int pa = fixedRatioQ16(ry, middle * v.cos) >> 6;
        shear[k] = pa < -64 ? -64 : pa > 64 ? 64 : pa;
        auto* m = frame.oam + 4 * (frame.matrixCount - 3 + k);
        m[0].affine = strip.side ? shear[k] : -shear[k];
        m[1].affine = 64;
    }
    shearBody(strip, v, dst, shear);
}

struct Plan {
    Seam seam{};
    // Three visible rooms, two sides, up to two strips on each side.
    Strip strips[12];
    int count = 0;
    bool centered, wideView, panelRoom;
    int frontCount = 0, frontDepth = 0;
    const View* view;

    // The lower slope and upper actors often occupy disjoint rows.
    // Split once at the top of the slope. A descending view can also
    // hide the first two 32-row squares of the front strips.
    __attribute__((noinline)) bool fitBands(const ObjFrame& frame, int excess) {
        int upper = excess, lower = excess;
        int split = 64;
        if (frontCount && view->sin < 0) {
            // bz is sampled at row 7.5. Test the closest approach to the
            // screen edge in the first two 32-row squares, at row 64.
            const int rz = view->bz + ((113 * view->sin) >> 5);
            for (int i = 0; i < frontCount; ++i) {
                auto& strip = strips[i];
                if (strip.small && strip.distance * rz > frontDepth * 121 * 256) {
                    strip.firstRow = 2;
                    upper -= strip.stride == 32 ? 42 : 74;
                }
            }
        }
        if (upper == excess) {
            if (seam.last || frame.matrixCount - frame.primitiveCount < 3) return false;
            const auto& floor = frame.oam[frame.primitiveCount + 1];
            split = floor.attr0 & 255;
            // Only a 64x32 slope earns this credit. A pair of door
            // jambs plus D also uses three slots.
            if ((floor.attr0 >> 14) != 1 || !(floor.attr0 & 0x100) || !split || split >= 160)
                return false;
            upper -= 10 + (floor.attr0 & 0x200 ? 256 : 128);
        }
        for (int i = 0; i < frame.primitiveCount; ++i) {
            const auto& obj = frame.oam[i];
            if (obj.attr0 >> 14) continue; // Only take credit for square actors.
            const int size = 8 << ((obj.attr1 >> 14) + ((obj.attr0 >> 9) & 1));
            int top = obj.attr0 & 255;
            if (top >= 160) top -= 256;
            if (top >= split) upper -= 10 + 2 * size;
            if (top + size <= split) lower -= 10 + 2 * size;
        }
        return upper <= 0 && lower <= 0;
    }
    __attribute__((noinline)) GBA_OPTIMIZE("Os") void add(int side, int distance, int light, int lo,
                                                          int end) {
        // Overlap by one sample to account for the half-open edge of a
        // flipped sprite. Every column stays on the same screen grid.
        int u = lo > 1 ? (lo & ~1) - 2 : 0;
        end = (end + 1) & ~1;
        while (u < end) {
            const int limit = end < u + 64 ? end : u + 64;
            int stride = ((limit - u + 15) >> 4) * 32;
            auto& strip = strips[count++];
            strip = {distance, light, u, limit, side, 0, stride, false, 0, 0, 0, 0};
            if (limit == end)
                break;
            u += 62;
        }
    }
    // Actors reserved one full strip on each side. A narrower stack
    // trades two matrices for 64 or 96 cycles on a busy scanline.
    IWRAM_CODE __attribute__((noinline)) GBA_OPTIMIZE("Os")
    bool fit(const ObjFrame& frame) {
        const int available = int(WallCycles) + ObjScanlineCycles - int(frame.spriteCycleBound);
        const bool live = frame.matrixCount > frame.primitiveCount;
        // Actors that needed interval admission still guaranteed two
        // strips. Live planes must fit the actual remaining allowance.
        const int budget = !live && available < int(WallCycles) ? int(WallCycles) : available;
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
            cost -= (strip.stride == 32 ? 96 : 64) * n;
            slots += 2 * n;
            strip.small = true;
            if (centered)
                strips[--i].small = true;
        }
        if (cost > budget && (!live || !fitBands(frame, cost - budget)))
            return false;

        unsigned words = 0;
        for (int i = 0; i < count; ++i) {
            auto& strip = strips[i];
            if (centered && strip.side && !(panelRoom && i < frontCount)) {
                strip.tile = strips[i - 1].tile;
                continue;
            }
            strip.tile = startTile + words / 8;
            if (strip.slim()) words += 16;
            words += strip.small ? 160 : 3 * strip.stride;
        }
        // The full chain can draw two independent sets of side columns.
        // Bound that work in wide views using the lateral replay.
        if (!centered && wideView && live) {
            int width = 0;
            for (int i = 0; i < count; ++i)
                width += strips[i].end - strips[i].left;
            if (width > 198 || (frame.primitiveCount >= 3 && (width > 172 || slots > 22)))
                return false;
        }
        return words <= WallWordCapacity;
    }
    IWRAM_CODE __attribute__((noinline)) GBA_OPTIMIZE("Os")
    void emit(ObjFrame& frame, View& v) const {
        for (int j = 0; j < count; ++j) {
            const auto& strip = strips[j];
            // Transpose the source so eight vertical samples form one
            // tile word. Only upload tile rows that face the screen.
            // Adjacent sprites share the unused rows outside the clip.
            const bool slim = strip.slim();
            const int height = strip.small ? 32 : 64;
            const int width = slim ? 16 : height;
            const int x = strip.side ? 120 + strip.left : 120 - width - strip.left;
            const int length = strip.small ? 5 : 3;
            const int stride = strip.small ? 32 : strip.stride;
            for (int i = strip.firstRow; i < length; ++i) {
                const int index = frame.matrixCount++;
                auto& obj = frame.oam[index];
                obj.attr0 = (slim ? 0x8100 : 0x300) | ((i * height - (strip.small ? 0 : 16)) & 255);
                obj.attr1 = (strip.small && !slim ? 0x4000 : 0x8000) | (index << 9) | (x & 511);
                obj.attr2 = 0xc00 | (strip.tile + i * (stride / 8));
                auto* matrix = &frame.oam[4 * index];
                matrix[0].affine = 0;
                matrix[1].affine = 128;
                // On a flipped 16-wide OBJ, -128 would sample row
                // 20 at the outside edge, one beyond the eight rows.
                matrix[2].affine = strip.side ? 128 : (slim ? -127 : -128);
                matrix[3].affine = 0;
            }
            if (centered && strip.side && !(panelRoom && j < frontCount)) continue;
            // A single-size 16x32 sprite samples source rows 12..19.
            // Skip one 16-word tile row and start four samples into
            // the next. The doubled 16x16 format starts at row zero.
            if (slim) frame.wallWordCount += 16;
            auto* dst = frame.wallWords + frame.wallWordCount;
            frame.wallWordCount += length * stride;
            v.light = strip.light;
            // A's lettering needs distinct data even when centered.
            v.panel = panelRoom && j < frontCount ? (strip.side ? -1 : 1) : 0;
            if (v.panel && !strip.small && !strip.clipEnd)
                shearPanel(frame, strip, v, dst);
            else if (seam.last && j >= frontCount)
                joined(dst, v, strip, seam);
            else if (!v.sin && !strip.small && !v.panel)
                level(dst, v, strip.distance, strip.left, stride - 32, strip.end);
            else
                draw(dst, v, strip.distance, strip.left, strip.small ? -16 : stride - 32,
                     strip.end, slim ? 4 : 0);
            if (strip.clipEnd)
                trim(dst, strip, v);
        }
    }
};

int project(int distance, int ratio) { return int((int64_t(distance) * ratio) >> 24); }
__attribute__((noinline)) void initializeSideWalls() {
    masonry::expand(masonry::course, stone::course, masonry::ySlopes);
    masonry::expand(masonry::joint, stone::joint, masonry::zSlopes);
    panelRuns::expand();
    masonry::ready = true;
}
} // namespace
bool appendWalls(ObjFrame& frame, const Camera& camera, bsp::SectorId id, const PortalSpan& span) {
    const auto& map = generated::doorway::map;
    if (!masonry::ready) initializeSideWalls();
    const auto& p = camera.projection;
    const int x = camera.x.raw(), y = camera.y.raw(), z = camera.z.raw();
    const int sine = (p.forwardY + 32) >> 6, cosine = (p.forwardZ + 32) >> 6;
    const int ray = (p.focalDistance * cosine + 2048) >> 12;
    View v{-y * 16, z * 16, (p.focalDistance * sine + 2048) >> 12, ray,
           cosine, sine, p.focalDistance, 0};
    const int tilt = (80 * (sine < 0 ? -sine : sine) + 15) >> 4;
    v.by += (145 * cosine + 16) >> 5;
    v.bz -= (145 * sine + 16) >> 5;
    frame.wallWordCount = 0;
    if (frame.matrixCount > MaxObjAffineMatrices || id >= map.sectors.count)
        return false;
    // A BG3 reassignment may already have committed one or two jambs.
    const auto savedCost = frame.spriteCycleBound;
    const auto savedCount = frame.matrixCount;
    PortalBackdrop back;
    bool live = span.surface != bsp::InvalidId && appendPortalPlanes(frame, camera, span, back);
    const bool chain = live && span.surface == generated::assets::roomPlanes::surface;
    const int layers = (span.thirdRoomOnBg || chain) && !span.seamEnd ? 3 : 2;
    Plan plan;
    plan.view = &v;
    plan.centered = x == 0;
    plan.panelRoom = id == 0;
    plan.wideView = chain && p.verticalFov.raw() > angle60.raw();
    // The leftmost pixel is 120 pixels from center. Its two-pixel
    // sample extends to the exclusive offset 122.
    int end[2] = {122, 122};
    int entryZ = 0, entryWidth[2]{};
    int visibleCount = 0;
    for (int k = 0; k < layers; ++k) {
        const auto& room = map.sectors[id];
        const auto& l = map.layers[map.layerStacks[room.stackOffset]];
        const auto& area = map.visibilityChains[room.polygonOffset];
        const int depth = area.farZ - z;
        if (depth <= 0)
            break;
        int ratio;
        if (k != 1 || !span.seamEnd) {
            ratio = fixedRatioQ16(ray - tilt, depth);
            if (sine) {
                // Extreme camera depth on the far wall. Only vertices at the
                // far Z can win for the slopes and pitch range of Doorway.
                const auto& edge =
                    map.linedefs[map.visibilityChains[room.polygonOffset + 1].linedef];
                const int a = map.vertices[edge.v0].y, b = map.vertices[edge.v1].y;
                const int farY = ((a > b) == (sine > 0)) ? a : b;
                const int maxD = (depth * cosine + (farY - y) * sine + 4095) >> 12;
                if (maxD <= 0) break;
                int reach = fixedRatioQ16(p.focalDistance, maxD);
                if (reach > ratio) ratio = reach;
            }
        } else {
            const auto& gate = map.openings[room.opening];
            const auto& next = map.sectors[gate.next];
            const auto& exit = map.openings[next.opening];
            const int edge = sine < 0 ? span.seamEnd - 1 : span.seamStart;
            ratio = fixedRatioQ16(ray + (((edge - 80) * sine) >> 4), exit.z - z);
            const int inv = fixedRatioQ16(4096, depth);
            const int mid = v.bz + (((span.seamStart + span.seamEnd - 16) * sine) >> 5);
            plan.seam = {span.seamStart,     span.seamEnd,
                         span.wallStart,     gate.right,
                         next.lightLevel,    int((int64_t(v.bz) * inv) >> 12),
                         (sine * inv) >> 12, fixedRatioQ16(depth, mid) >> 4};
        }
        const int begin = plan.count;
        for (int side = 0; side < 2; ++side) {
            int d = side ? l.xOffset + l.xWidth - x : x - l.xOffset;
            if (d < 0 || end[side] <= 0)
                continue;
            // Allow another 2-pixel sample of overlap where
            // the third strip meets the independently rounded OBJ wall.
            const int lo =
                project(plan.seam.last ? d - plan.seam.width : d, ratio) - (k == 2 ? 2 : 0);
            if (lo >= end[side] || lo > 120)
                continue;
            // With pitch the widest doorway and the innermost wall column
            // can occur on different rows. A ray reaching this wall must
            // still pass the preceding jamb in XZ. Allow a texel of slack
            // for the affine doorway edge, and keep testing deeper rooms.
            if (entryZ && !plan.seam.last && d * entryZ > (entryWidth[side] + 64) * depth) continue;
            plan.add(side, d, room.lightLevel, lo, end[side]);
        }
        // Pair matching strips before allocating the shared tiles.
        if (plan.centered && plan.count - begin == 4) {
            const auto temp = plan.strips[begin + 1];
            plan.strips[begin + 1] = plan.strips[begin + 2];
            plan.strips[begin + 2] = temp;
        }
        if (k == 0) {
            plan.frontCount = plan.count;
            plan.frontDepth = depth;
        }
        if (k < 2 || span.thirdRoomOnBg)
            visibleCount = plan.count;
        if (room.opening == bsp::InvalidId || k + 1 >= layers)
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
        entryZ = gateZ;
        for (int side = 0; side < 2; ++side) {
            int w = side ? gate.right - x : x - gate.left;
            entryWidth[side] = w;
            int limit = w > 0 ? project(w, gateScale) + (span.seamEnd  ? 5
                                                         : x || !chain ? 3
                                                                       : 2)
                              : 0;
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
    if (span.seamEnd) {
        // Reserve one 64-pixel OBJ for D before releasing BG3.
        const int reserve = JoinedBackdropCycles;
        if (savedCost > ObjScanlineCycles - reserve || savedCount >= MaxObjAffineMatrices)
            return false;
        frame.spriteCycleBound += reserve;
        ++frame.matrixCount;
        const bool ok = plan.fit(frame);
        frame.spriteCycleBound = savedCost;
        frame.matrixCount = savedCount;
        if (!ok) return false;
        plan.emit(frame, v);
        return true;
    }
    // Only the optional planes may be rolled back after rasterization.
    if (live && !plan.fit(frame)) {
        plan.count = visibleCount;
        for (int i = 0; i < plan.count; ++i)
            plan.strips[i].firstRow = 0;
        frame.spriteCycleBound = savedCost;
        frame.matrixCount = savedCount;
        live = false;
    }
    if (!live) {
        while (!plan.fit(frame))
            plan.count -= plan.centered ? 2 : 1;
    } else {
        --frame.matrixCount; // Release the reserved slot for ordered emission.
    }
    plan.emit(frame, v);
    if (live)
        back.emit(frame);
    return live;
}
