#include "Renderer.hpp"
#include "game/assets/SurfaceTextures.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "game/generated/doorway_map.gen.hpp"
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
// Centered U, bottom-up V and their texel increments, all Q12.
struct Aperture {
    int columns, u, du, v, dv;
};

Aperture project(const Camera& eye, int columns, bsp::Vertex origin, bsp::Vertex upper,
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

// Interpolate a ray between a room's two ends. In wall coordinates
// a floor/ceiling intersection is the zero of a linear height difference.
// The resulting fraction and U step are shared by the entire scanline.
struct Row {
    const uint8_t* pixels;
    int u, du;
    unsigned tint;
};
constexpr int unit = 4096;
template<bool terminal>
IWRAM_CODE GBA_OPTIMIZE("Os") __attribute__((noinline)) Row trace(const Aperture& entry, const Aperture& wall) {
    constexpr int width = terminal ? 128 : 64;
    constexpr int h0 = terminal ? lintel.y - gate.y : top.y - near.y;
    constexpr int h1 = terminal ? high.y - far.y : lintel.y - gate.y;
    const auto* src = textures::pixels() + (terminal ? textures::throne : textures::spillway);
    const int mid = width * unit / 2;
    if (unsigned(wall.v) < 64 * unit)
        return {src + (wall.v >> 12) * width, wall.u + mid, wall.du, terminal ? 0x40u : 0x30u};
    const bool floor = wall.v < 0;
    const int a = int((int64_t(floor ? entry.v : 64 * unit - entry.v) * h0) >> 8);
    const int b = int((int64_t(floor ? -wall.v : wall.v - 64 * unit) * h1) >> 8);
    const int t = a <= 0 ? 0 : fixedRatioQ16(a, a + b);
    const auto lerp = [=](int start, int end) {
        return start + int((int64_t(end - start) * t) >> 16);
    };
    const int row = t >= 65536 ? 63 : t >> 10;
    return {src + ((floor ? 64 : 128) + row) * width,
            lerp(entry.u, wall.u) + mid, lerp(entry.du, wall.du), terminal ? 0xe0u : 0xd0u};
}

struct Side {
    const uint8_t* texels;
    int v, dv;
};

// Rays that leave C laterally before its exit may still strike the
// sloping floor first. Compute the side intersection once per column.
void sides(Side* sides, const Aperture& entry, const Aperture& c) {
    for (int i = 0; i < c.columns; ++i) {
        const int end = c.u + i * c.du;
        // Interpolating the row start and step separately can take
        // the last sample one Q12 tick per column beyond the edge.
        if (unsigned(end + 32 * unit - 64) < 64 * unit - 128) continue;
        const int start = entry.u + i * entry.du;
        const unsigned right = end > 0;
        const int edge = right ? 32 * unit : -32 * unit;
        const int t = unsigned(end + 32 * unit) < 64 * unit
                          ? 65536 : fixedRatioQ16(edge - start, end - start);
        // The two gate heights and C's full elevation are 54, 52
        // and 62 quarter-units. Keep the hit in Q12 times 256.
        const int y = (near.y - gate.y) * unit + entry.v * 54;
        const int dy = entry.dv * 54;
        const int hit = y + int((int64_t(c.v * 52 - y) * t) >> 16);
        const int step = dy + int((int64_t(c.dv * 52 - dy) * t) >> 16);
        sides[i] = {textures::pixels() + (4 + right) * 4096 + (t >= 65536 ? 63 : t >> 10) * 64,
                    64 * unit * 62 - hit - (gate.y - near.y) * unit, -step};
    }
}

// Most rays through C remain between D's side planes for the full
// depth. Check the endpoints once, then sample eight pixels per tile.
IWRAM_CODE GBA_OPTIMIZE("O2") __attribute__((noinline))
void terminal(uint32_t* dst, Aperture d) {
    Aperture entry{32, -16 * unit + unit / 2, unit, unit / 2, unit};
    for (int y = 0; y < 48; ++y, entry.v += unit, d.v += d.dv) {
        const Row row = trace<true>(entry, d);
        int u = row.u;
        auto* out = dst + (y >> 3) * 64 + (y & 7) * 2;
        if (u < 0 || u + 31 * row.du >= 128 * unit) {
            for (int x = 0; x < 32; ++x, u += row.du) {
                const int j = u < 0 ? 0 : u >= 128 * unit ? 127 : u >> 12;
                reinterpret_cast<uint8_t*>(out)[(x >> 3) * 64 + (x & 7)] = row.tint | row.pixels[j];
            }
            continue;
        }
        for (int i = 0; i < 4; ++i, out += 16) {
#pragma GCC unroll 2
            for (int k = 0; k < 2; ++k) {
                unsigned word = row.tint * 0x01010101;
#pragma GCC unroll 4
                for (int j = 0; j < 4; ++j, u += row.du)
                    word |= unsigned(row.pixels[u >> 12]) << (j * 8);
                out[k] = word;
            }
        }
    }
}

IWRAM_CODE GBA_OPTIMIZE("Os") __attribute__((noinline))
void paint(uint32_t* dst, Aperture entry, Aperture c, Aperture d, int rows, Side* side) {
    const int width = d.columns;
    for (int y = 0; y < rows; ++y, entry.v += entry.dv, c.v += c.dv, d.v += d.dv) {
        auto* out = reinterpret_cast<uint8_t*>(dst) + (y >> 3) * width * 8 + (y & 7) * 8;
        const auto rear = trace<true>(c, d);
        const Row front = trace<false>(entry, c);
        int u = front.u, w = rear.u;
        for (int x = 0; x < width; ++x, u += front.du, w += rear.du) {
            unsigned color = 0;
            if (unsigned(u) < 64 * unit) {
                const unsigned index = front.pixels[u >> 12];
                if (index) color = front.tint | index;
            } else {
                const auto& s = side[x];
                const int v = (s.v + y * s.dv) >> 12;
                // Exact floor(v / 62) for every value in this interval.
                const int j = v < 0 ? 0 : v >= 62 * 64 ? 63 : (v * 67651) >> 22;
                color = 0x30 | (s.texels[j] & 15);
            }
            if (!color) {
                const int j = w < 0 ? 0 : w >= 128 * unit ? 127 : w >> 12;
                color = rear.tint | rear.pixels[j];
            }
            out[(x >> 3) * 64 + (x & 7)] = color;
        }
    }
}
IWRAM_CODE GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void shrinkRows(RenderFrame& frame, const PortalSpan& span) {
    // Keep the center ray fixed to half a subtexel when PA is odd.
    // Full view (256,192) and reduced view (128,192) share a V base.
    for (int y = span.first; y < span.end; ++y) {
        auto& r = frame.affine[y];
        r.bg3X = (r.bg3X + (r.bg3Pa & 1) * 120) >> 1;
        r.bg3Pa >>= 1;
        r.bg3Y = (r.bg3Y >> 1) + (planes::reduced.top << 7);
    }
}

void shrink(Aperture& p) {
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
        page.view = PortalFrame::Terminal;
        const auto d = project(camera, planes::terminal.width(), gate, lintel, far, (64 << 16) / (high.y - far.y));
        terminal(page.words, d);
        return;
    }
    Aperture entry{64, -32 * unit + unit / 2, unit, unit / 2, unit};
    auto d = project(camera, planes::full.width(), near, top, far, (64 << 16) / (high.y - far.y));
    auto c = project(camera, planes::full.width(), near, top, gate, (64 << 16) / (lintel.y - gate.y));
    page.view = PortalFrame::Full;
    if (camera.projection.verticalFov.raw() >= angle60.raw()) {
        shrink(entry);
        shrink(c);
        shrink(d);
        page.view = PortalFrame::Reduced;
        shrinkRows(frame, span);
    }
    Side side[64];
    sides(side, entry, c);
    // Tile count and pixel height coincide only on the eight-tile-wide page.
    paint(page.words, entry, c, d, page.view == PortalFrame::Reduced ? planes::reduced.height() : planes::full.height(), side);
}
