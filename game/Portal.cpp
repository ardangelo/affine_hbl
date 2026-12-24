#include "World.hpp"
#include "generated/demo_assets.gen.hpp"
#include "generated/doorway_map.gen.hpp"
#include "math/division.hpp"
#include "system/Optimize.hpp"
#ifdef SYS_GBA
#include "system/System.hpp"
#else
#define IWRAM_CODE
#endif

namespace {
using namespace generated::doorway;
namespace planes = generated::assets::portalGeometry;
constexpr auto near = vertices[planes::nearBottom], top = vertices[planes::nearTop];
constexpr auto gate = vertices[planes::farBottom], lintel = vertices[planes::farTop];
constexpr auto far = vertices[planes::terminalBottom], high = vertices[planes::terminalTop];
static_assert(openings[planes::exitOpening].left == -4 * 256 &&
              openings[planes::exitOpening].right == 4 * 256 &&
              (top.y - near.y) * 26 == (lintel.y - gate.y) * 27);
static_assert(sizeof(PortalFrame::words) == 64 * 48);
constexpr unsigned repeat = 0x01010101;

// Four independent palette indices per word. Each byte of a joint mask
// is 0 or 2, so subtracting it never borrows from another pixel.
struct Pattern {
    uint32_t brick[2][16], inside[16], opening[16], rear[2][16];
};

// Centered U, bottom-up V and their texel increments, all Q12.
struct Projection {
    int columns, u, du, v, dv;
};

Projection project(const Camera& eye, int columns, bsp::Vertex origin, bsp::Vertex upper,
                   bsp::Vertex wall, int ratio) {
    const int x = eye.x.raw(), y = eye.y.raw(), z = eye.z.raw();
    // A ray at the center of every aperture texel. U and V at a given
    // wall depth are independent. Pitch and FOV are already in BG3.
    const int t = fixedRatioQ16(wall.z - z, origin.z - z) >> 4;
    const int height = upper.y - origin.y;
    const int v = (y - wall.y) * 4096 + (origin.y - y) * t;
    const int dv = height * t / 64;
    return {columns, (x * 4096 + ((1 - columns) * 32 - x) * t) >> 6, t,
            (((v + dv / 2) >> 6) * ratio) >> 10, (dv * ratio) >> 16};
}

inline uint32_t joint(int u) {
    const unsigned phase = (u >> 11) & 31;
    return phase < 2 || phase >= 30 ? 2u : phase >= 14 && phase < 18 ? 4u : 0u;
}

IWRAM_CODE GBA_OPTIMIZE("Os") void columns(Pattern& p, const Projection& front,
                                           const Projection& back) {
    int u = front.u, w = back.u;
    for (int i = 0; i < front.columns / 4; ++i) {
        uint32_t brick = 0, rear = 0, inside = 0, opening = 0;
        for (int j = 0; j < 4; ++j, u += front.du, w += back.du) {
            brick = (brick >> 8) | (joint(u) << 24);
            inside = (inside >> 8) | (unsigned(u + 32 * 4096) < 64 * 4096 ? 0xff000000 : 0);
            opening = (opening >> 8) | (unsigned(u + 16 * 4096) < 32 * 4096 ? 0xff000000 : 0);
            rear = (rear >> 8) | (joint(w) << 24);
        }
        p.inside[i] = inside;
        p.opening[i] = opening;
        p.brick[0][i] = brick & (2 * repeat);
        p.brick[1][i] = (brick >> 1) & (2 * repeat);
        p.rear[0][i] = rear & (2 * repeat);
        p.rear[1][i] = (rear >> 1) & (2 * repeat);
    }
}

inline unsigned shade(int v) {
    static constexpr uint8_t tones[] = {11, 9, 8, 8, 8, 8, 7, 7};
    return tones[(v >> 12) & 7];
}

// D has no further opening and no visible side strip inside C's gate.
// Project the staggered joints once across the full 32-texel aperture.
// Each scanline then selects one of the two courses or a solid lava row.
IWRAM_CODE GBA_OPTIMIZE("O2")
    __attribute__((noinline)) void terminal(uint32_t* dst, Projection wall) {
    uint32_t pattern[3][8];
    int u = wall.u;
    for (int i = 0; i < 8; ++i) {
        uint32_t mask = 0;
        for (int j = 0; j < 4; ++j, u += wall.du)
            mask = (mask >> 8) | (joint(u) << 24);
        pattern[0][i] = mask & (2 * repeat);
        pattern[1][i] = (mask >> 1) & (2 * repeat);
        pattern[2][i] = 0;
    }
    int v = wall.v;
    for (unsigned y = 0; y < 48; ++y, v += wall.dv) {
        auto* row = dst + (y >> 3) * 64 + (y & 7) * 2;
        const bool stone = unsigned(v) < 64 * 4096;
        const auto* joint = pattern[stone ? (v >> 15) & 1 : 2];
        const auto tone = (stone ? 0x40 + shade(v) : 0x42) * repeat;
#pragma GCC unroll 4
        for (int i = 0; i < 4; ++i) {
            row[i * 16] = tone - joint[i * 2];
            row[i * 16 + 1] = tone - joint[i * 2 + 1];
        }
    }
}

// Project C's two floor edges as lines in the B aperture. The width of
// each side strip grows from zero at B to its wall width at C. In Q12,
// dv/du = 27/26 from the heights of the two adjoining walls.
struct Edges {
    int left, right;
};

Edges floorEdges(const Projection& a) {
    const int depth = a.dv / 2 - a.v;
    if (depth <= 0)
        return {};
    const int first = a.u - a.du / 2, end = first + a.columns * a.du;
    const int slope = fixedRatioQ16(27 * 256, 26 * depth);
    return {int((int64_t(-32 * 4096 - first) * slope) >> 16),
            int((int64_t(end - 32 * 4096) * slope) >> 16)};
}

// The visible middle of C is a cut into D. Compose four indices at
// a time from the two wall courses, their joints, and the aperture.
// At distance the lava uses its dominant color, palette entry 2.
IWRAM_CODE GBA_OPTIMIZE("Os") void paint(uint32_t* dst, Projection a, Projection b, Edges edges) {
    Pattern p;
    columns(p, a, b);
    const int rows = a.columns == 32 ? 24 : 48;
    for (int row = 0; row < rows; ++row, a.v += a.dv, b.v += b.dv) {
        auto* out = dst + (row >> 3) * (a.columns * 2) + (row & 7) * 2;
        const auto* src = p.brick[(a.v >> 15) & 1];
        const auto* rear = p.rear[(b.v >> 15) & 1];
        const uint32_t c = (0x30 + shade(a.v)) * repeat;
        const uint32_t d =
            unsigned(b.v) >= 64 * 4096 ? 0x42 * repeat : (0x40 + shade(b.v)) * repeat;
        const uint32_t side = (0x35 + shade(a.v) / 3) * repeat;
        if (unsigned(a.v) >= 64 * 4096) {
            const int y = row * 2 + 1;
            const int left = (edges.left * y + 256) >> 9;
            const int right = a.columns - ((edges.right * y + 256) >> 9);
            const uint32_t color = 0x32 * repeat;
            for (int i = 0; i < a.columns; i += 4) {
                const int l = left - i, r = i + 4 - right;
                const unsigned mask =
                    l >= 4 || r >= 4 ? 0
                                     : (~0u << (l > 0 ? l * 8 : 0)) & (~0u >> (r > 0 ? r * 8 : 0));
                out[(i >> 3) * 16 + ((i >> 2) & 1)] = side ^ ((color ^ side) & mask);
            }
        } else {
            const uint32_t gateMask = a.v < 48 * 4096 ? ~0u : 0;
            const uint32_t jointMask = d == 0x42 * repeat ? 0 : ~0u;
            for (int i = 0; i < a.columns / 4; i += 2, out += 16) {
                for (int j = i; j < i + 2; j++) {
                    const uint32_t color = side ^ (((c - src[j]) ^ side) & p.inside[j]);
                    const uint32_t behind = d - (rear[j] & jointMask);
                    out[j - i] = color ^ ((color ^ behind) & (p.opening[j] & gateMask));
                }
            }
        }
    }
}
IWRAM_CODE GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void shrinkRows(RenderFrame& frame, const PortalSpan& span) {
    // Keep the center ray fixed to half a subtexel when PA is odd.
    // Full view (256,128) and reduced view (128,128) share a V base.
    for (int y = span.first; y < span.end; ++y) {
        auto& r = frame.affine[y];
        r.bg3X = (r.bg3X + (r.bg3Pa & 1) * 120) >> 1;
        r.bg3Pa >>= 1;
        r.bg3Y = (r.bg3Y >> 1) + (64 << 8);
    }
}

// Only the close C view magnifies individual floor texels. Trace on
// the slope once per row, then step the source U across that row.
constexpr auto lava() {
    struct Tile {
        uint8_t pixels[64];
    };
    Tile texture{};
    using namespace generated::assets;
    constexpr int id = tilemap[8 * affineMapSize + 16];
    for (int i = 0; i < 64; ++i)
        texture.pixels[i] = 0x30 | tiles[id * 64 + i];
    return texture;
}
constexpr auto floorTexture = lava();

IWRAM_CODE GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void floorSpan(uint32_t* dst, int left, int right, int u, int step,
                                             const uint8_t* texture) {
    auto* pixels = reinterpret_cast<uint8_t*>(dst);
    u += left * step;
    for (int x = left; x < right; ++x, u += step)
        pixels[(x >> 3) * 64 + (x & 7)] = texture[(u >> 12) & 7];
}

void floorRows(uint32_t* dst, const Projection& a, int x, Edges edges) {
    for (int row = 0, v = a.v; row < 48 && v < 0; ++row, v += a.dv) {
        const int y = row * 2 + 1;
        const int left = (edges.left * y + 256) >> 9;
        const int right = 64 - ((edges.right * y + 256) >> 9);
        // Distances above the near floor and below the far floor in Q12.
        const int above = (top.y - near.y) * y * 32;
        const int below = (-v * (lintel.y - gate.y)) >> 6;
        const int fraction = fixedRatioQ16(above, above + below);
        const int step = 4096 + (((a.du - 4096) * fraction) >> 16);
        const int u = (x * 4096 + (-32 * 64 + 32 - x) * step) >> 6;
        floorSpan(dst + (row >> 3) * 128 + (row & 7) * 2, left < 0 ? 0 : left,
                  right > 64 ? 64 : right, u, step,
                  floorTexture.pixels + ((fraction >> 10) & 7) * 8);
    }
}

void shrink(Projection& p) {
    p.columns /= 2;
    p.u += p.du / 2;
    p.v += p.dv / 2;
    p.du *= 2;
    p.dv *= 2;
}
} // namespace
void drawPortal(PortalFrame& page, const Camera& camera, const PortalSpan& span,
                RenderFrame& frame) {
    page.firstTile = sizeof(generated::assets::tiles) / 64;
    if (span.surface == planes::exitSurface) {
        page.tileCount = 24;
        terminal(page.words, project(camera, 32, gate, lintel, far, (64 << 16) / (high.y - far.y)));
        return;
    }
    auto d = project(camera, 64, near, top, far, (64 << 16) / (high.y - far.y));
    auto c = project(camera, 64, near, top, gate, (64 << 16) / (lintel.y - gate.y));
    page.tileCount = 48;
    if (camera.projection.verticalFov.raw() >= angle60.raw()) {
        shrink(c);
        shrink(d);
        page.tileCount = 12;
        shrinkRows(frame, span);
    }
    const auto edges = c.v < 0 ? floorEdges(c) : Edges{};
    paint(page.words, c, d, edges);
    if (c.columns == 64 && c.v < 0)
        floorRows(page.words, c, camera.x.raw(), edges);
}
