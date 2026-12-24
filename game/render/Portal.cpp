#include "Renderer.hpp"
#include "Workspace.hpp"
#include "game/assets/SurfaceTextures.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "game/level/Level.hpp"
#include "math/division.hpp"
#include "system/Optimize.hpp"
#ifdef SYS_GBA
#include "system/System.hpp"
#else
#define IWRAM_CODE
#endif

namespace {
using namespace level;
namespace planes = generated::profile;
constexpr auto near = vertices[planes::nearBottom], top = vertices[planes::nearTop];
constexpr auto gate = vertices[planes::farBottom], lintel = vertices[planes::farTop];
constexpr auto far = vertices[planes::terminalBottom], high = vertices[planes::terminalTop];
constexpr int firstWidth = planes::middleWidth;
constexpr int lastWidth = planes::lastWidth;
constexpr int entryHeight = (top.y - near.y) / 64;
constexpr int exitHeight = (lintel.y - gate.y) / 64;
constexpr int extent = planes::sideHeight;
constexpr int apertureWidth = planes::terminal.width();
constexpr int apertureHeight = planes::terminal.height();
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
    constexpr int halfTexel = 1 << (planes::texelShift - 1);
    return {columns, (x * 4096 + ((1 - columns) * halfTexel - x) * t) >> planes::texelShift, t,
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
__attribute__((always_inline)) inline Row traceRoom(
    const Aperture& entry, const Aperture& wall, int width, int h0, int h1,
    const uint8_t* src, unsigned wallTint, unsigned flatTint) {
    const int mid = width * unit / 2;
    if (unsigned(wall.v) < 64 * unit)
        return {src + (wall.v >> 12) * width, wall.u + mid, wall.du,
                wallTint};
    const bool floor = wall.v < 0;
    const int a = int((int64_t(floor ? entry.v : 64 * unit - entry.v) * h0) >> 8);
    const int b = int((int64_t(floor ? -wall.v : wall.v - 64 * unit) * h1) >> 8);
    const int t = a <= 0 ? 0 : fixedRatioQ16(a, a + b);
    const auto lerp = [=](int start, int end) { return start + int((int64_t(end - start) * t) >> 16); };
    const int row = t >= 65536 ? 63 : t >> 10;
    return {src + ((floor ? 64 : 128) + row) * width, lerp(entry.u, wall.u) + mid,
            lerp(entry.du, wall.du), flatTint};
}

template <bool terminal>
IWRAM_CODE GBA_OPTIMIZE("Os") __attribute__((noinline)) Row
    trace(const Aperture& entry, const Aperture& wall) {
    constexpr int width = terminal ? lastWidth : firstWidth;
    constexpr int h0 = terminal ? lintel.y - gate.y : top.y - near.y;
    constexpr int h1 = terminal ? high.y - far.y : lintel.y - gate.y;
    const auto* src = textures::pixels() + (terminal ? planes::lastOffset : planes::middleOffset);
    return traceRoom(entry, wall, width, h0, h1, src,
                     terminal ? planes::lastWall : planes::middleWall,
                     terminal ? planes::lastFlat : planes::middleFlat);
}

using Side = workspace::SideColumn;

// Rays that leave the inner room laterally before its exit may still strike the
// sloping floor first. Compute the side intersection once per column.
void middleSides(Side* sides, const Aperture& entry, const Aperture& c) {
    constexpr int half = firstWidth * unit / 2;
    for (int i = 0; i < c.columns; ++i) {
        const int end = c.u + i * c.du;
        // Interpolating the row start and step separately can take
        // the last sample one Q12 tick per column beyond the edge.
        if (unsigned(end + half - 64) < firstWidth * unit - 128) continue;
        const int start = entry.u + i * entry.du;
        const unsigned right = end > 0;
        const int edge = right ? half : -half;
        const int t =
            unsigned(end + half) < firstWidth * unit ? 65536 : fixedRatioQ16(edge - start, end - start);
        // Scale wall coordinates by the compiled heights in quarter-units.
        const int y = (near.y - gate.y) * unit + entry.v * entryHeight;
        const int dy = entry.dv * entryHeight;
        const int hit = y + int((int64_t(c.v * exitHeight - y) * t) >> 16);
        const int step = dy + int((int64_t(c.dv * exitHeight - dy) * t) >> 16);
        sides[i] = {textures::pixels() + planes::sideOffset + right * 4096 +
                        (t >= 65536 ? 63 : t >> 10) * 64,
                    (planes::sideTop - gate.y) * unit - hit, -step};
    }
}

// Build only columns that can leave a room. A row that strikes a flat
// before reaching the side still uses trace's ordinary in-bounds sample.
inline __attribute__((always_inline)) void sideColumns(
    Side* columns, const Aperture& entry, const Aperture& wall, int width, int apertureWidth,
    int offset, int topY, bsp::Vertex a, bsp::Vertex b, int h0, int h1, int inv) {
    const int half = width * unit / 2;
    auto normalize = [inv](int64_t v) { return int(((v >> 6) * inv) >> 18); };
    for (int i = 0; i < wall.columns; ++i) {
        const int end = wall.u + i * wall.du;
        // Interpolation rounds U and dU separately, up to one tick per column.
        const int start = entry.u + i * entry.du;
        if (unsigned(end + half - 64) < unsigned(width * unit - 128) ||
            unsigned(start + apertureWidth * unit / 2) >= unsigned(apertureWidth * unit)) continue;
        const unsigned right = end >= half - 64;
        const int edge = right ? half : -half;
        int t = 65536;
        if (unsigned(end + half) >= unsigned(width * unit) && end != start)
            t = fixedRatioQ16(edge - start, end - start);
        if (unsigned(t) > 65536) t = 0; // Occluded by the preceding jamb.
        auto at = [=](int v0, int v1, int y0, int y1) {
            const int64_t p = int64_t(y0) * (64 * unit) - int64_t(v0) * h0;
            const int64_t q = int64_t(y1) * (64 * unit) - int64_t(v1) * h1;
            return normalize(p + (((q - p) * t) >> 16));
        };
        columns[i] = {textures::pixels() + offset + right * 4096 + (t >= 65536 ? 63 : t >> 10) * 64,
                      at(entry.v, wall.v, topY - a.y, topY - b.y),
                      at(entry.dv, wall.dv, 0, 0)};
    }
}

void rearSides(Side* columns, const Aperture& entry, const Aperture& wall) {
    sideColumns(columns, entry, wall, lastWidth, apertureWidth, planes::lastSideOffset,
                planes::lastTop, gate, far, lintel.y - gate.y, high.y - far.y,
                (1 << 24) / planes::lastExtent);
}

inline unsigned sampleSide(const Side& s, int y, unsigned tint) {
    int v = (s.v + y * s.dv) >> 12;
    return tint | (s.texels[v < 0 ? 0 : v > 63 ? 63 : v] & 15);
}

// Most rays through the last opening stay within the side planes for the full
// depth. Check the endpoints once, then sample eight pixels per tile.
IWRAM_CODE GBA_OPTIMIZE("O2") __attribute__((noinline)) void terminal(uint32_t* dst, Aperture d, const Side* side) {
    Aperture entry{apertureWidth, -apertureWidth / 2 * unit + unit / 2, unit, unit / 2, unit};
    for (int y = 0; y < apertureHeight; ++y, entry.v += unit, d.v += d.dv) {
        const Row row = trace<true>(entry, d);
        int u = row.u;
        auto* out = dst + (y >> 3) * (apertureWidth * 2) + (y & 7) * 2;
        if (u < 0 || u + (apertureWidth - 1) * row.du >= lastWidth * unit) {
            for (int x = 0; x < apertureWidth; ++x, u += row.du) {
                reinterpret_cast<uint8_t*>(out)[(x >> 3) * 64 + (x & 7)] =
                    unsigned(u) < lastWidth * unit ? row.tint | row.pixels[u >> 12]
                                                   : sampleSide(side[x], y, planes::lastWall);
            }
            continue;
        }
        for (int i = 0; i < apertureWidth / 8; ++i, out += 16) {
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

IWRAM_CODE GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void paint(uint32_t* dst, Aperture entry, Aperture c, Aperture d,
                                         int rows, const workspace::PortalColumns& side) {
    const int width = d.columns;
    for (int y = 0; y < rows; ++y, entry.v += entry.dv, c.v += c.dv, d.v += d.dv) {
        auto* out = reinterpret_cast<uint8_t*>(dst) + (y >> 3) * width * 8 + (y & 7) * 8;
        const auto rear = trace<true>(c, d);
        const Row front = trace<false>(entry, c);
        int u = front.u, w = rear.u;
        for (int x = 0; x < width; ++x, u += front.du, w += rear.du) {
            unsigned color = 0;
            if (unsigned(u) < firstWidth * unit) {
                const unsigned index = front.pixels[u >> 12];
                if (index) color = front.tint | index;
            } else {
                const auto& s = side.front[x];
                const int v = (s.v + y * s.dv) >> 12;
                // The reciprocal is exact over the clamped 64-row range.
                constexpr int reciprocal = ((1 << 22) + extent - 1) / extent;
                const int j = v < 0 ? 0 : v >= extent * 64 ? 63 : (v * reciprocal) >> 22;
                color = planes::middleWall | (s.texels[j] & 15);
            }
            if (!color)
                color = unsigned(w) < lastWidth * unit ? rear.tint | rear.pixels[w >> 12]
                                                       : sampleSide(side.rear[x], y, planes::lastWall);
            out[(x >> 3) * 64 + (x & 7)] = color;
        }
    }
}
IWRAM_CODE GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void shrinkRows(RenderFrame& frame, const PortalSpan& span) {
    // Keep the center ray fixed to half a subtexel when PA is odd.
    // The reduced view halves U about atlas zero and retains the original V base.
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
void drawPortal(PortalFrame& page, const Camera& camera, const PortalSpan& span, RenderFrame& frame) {
    if constexpr (!planes::hasTerminal) return;
    auto& side = *::new (&workspace::storage.portal) workspace::PortalColumns;
    page.firstTile = sizeof(generated::assets::tiles) / 64;
    if (span.surface == planes::exitSurface) {
        page.view = PortalFrame::Terminal;
        const auto d =
            project(camera, planes::terminal.width(), gate, lintel, far, (64 << 16) / (high.y - far.y));
        if (d.u < -lastWidth * unit / 2 + 64 ||
            d.u + (apertureWidth - 1) * d.du >= lastWidth * unit / 2 - 64)
            rearSides(side.rear, {apertureWidth, (1 - apertureWidth) * unit / 2, unit, unit / 2, unit}, d);
        terminal(page.words, d, side.rear);
        return;
    }
    if constexpr (!planes::nested) return;
    Aperture entry{planes::full.width(), -planes::full.width() / 2 * unit + unit / 2, unit, unit / 2,
                   unit};
    auto d = project(camera, planes::full.width(), near, top, far, (64 << 16) / (high.y - far.y));
    auto c = project(camera, planes::full.width(), near, top, gate, (64 << 16) / (lintel.y - gate.y));
    page.view = PortalFrame::Full;
    if (planes::reduced.tiles() && camera.projection.verticalFov.raw() >= angle60.raw()) {
        shrink(entry);
        shrink(c);
        shrink(d);
        page.view = PortalFrame::Reduced;
        shrinkRows(frame, span);
    }
    middleSides(side.front, entry, c);
    // Bound rays through the exit jambs before walking nested columns.
    // One texel of slack covers Q12 projection and reduced-step rounding.
    constexpr int jamb = apertureWidth << (planes::texelShift - 1);
    constexpr int clearance = ((lastWidth - apertureWidth) / 2 - 1) * (1 << planes::texelShift);
    if (int64_t(__builtin_abs(camera.x.raw()) + jamb) * (far.z - gate.z) >=
        int64_t(clearance) * (gate.z - camera.z.raw()))
        rearSides(side.rear, c, d);
    paint(page.words, entry, c, d,
          page.view == PortalFrame::Reduced ? planes::reduced.height() : planes::full.height(), side);
}

namespace {
// The same row and column intersections as the compact path. Graph
// profiles supply the two participating chambers through gate indices.
struct Remote {
    const planes::Chamber* room;
    Aperture entry, wall;
    int h0, h1;
    Side* columns;

    void prepare(const Camera& eye, unsigned edge, const bsp::Vertex& origin,
                 const bsp::Vertex& upper, Aperture start, Side* side) {
        const auto& opening = level::openings[edge];
        const auto& line = level::linedefs[opening.linedef];
        room = &planes::chambers[opening.next];
        const auto a = level::vertices[room->rearBottom];
        const auto b = level::vertices[room->bottom];
        h0 = level::vertices[room->rearTop].y - a.y;
        h1 = level::vertices[room->top].y - b.y;
        // A merge has one full rear cross-section and two smaller
        // entrances. Express the incoming rays in the full cross-section.
        entry = (room->rearBottom == line.v0 && room->rearTop == line.v1)
                    ? start : project(eye, start.columns, origin, upper, a, room->rearRatio);
        wall = project(eye, start.columns, origin, upper, b, room->ratio);
        columns = side;
        sideColumns(side, entry, wall, room->width, planes::apertures[edge].width(),
                    planes::elevations[opening.next], room->high, a, b, h0, h1, room->invHeight);
    }

    Row next() {
        auto row = traceRoom(entry, wall, room->width, h0, h1,
                             textures::pixels() + room->cache, room->wall, room->flat);
        entry.v += entry.dv;
        wall.v += wall.dv;
        return row;
    }

    unsigned sample(const Row& row, int x, int y) const {
        int u = row.u + x * row.du;
        if (unsigned(u) >= unsigned(room->width * unit))
            return sampleSide(columns[x], y, room->wall);
        const unsigned value = row.pixels[u >> 12];
        return value ? row.tint | value : 0;
    }
};
} // namespace

void drawGraphPortals(ObjFrame& obj, const Camera& eye) {
    if constexpr (planes::linear) return;
    auto& scratch = *::new (&workspace::storage.portal) workspace::PortalColumns;
    obj.portal.firstTile = sizeof(generated::assets::tiles) / 64;
    obj.portal.view = PortalFrame::Graph;
    for (int i = 0; i < planes::routeCount; ++i) {
        const auto& path = planes::routes[i];
        if (path.root != obj.root || path.depth != 2) continue;
        const auto edge = path.path[1];
        const auto& entry = obj.entrances[edge];
        if (!entry.end || !obj.entrances[path.path[0]].end) continue;
        const auto& page = planes::pages[edge];
        const auto& line = level::linedefs[level::openings[edge].linedef];
        const auto a = level::vertices[line.v0], b = level::vertices[line.v1];
        const int width = page.area.width();
        Remote front, rear{};
        front.prepare(eye, edge, a, b, {width, (1 - width) * unit / 2, unit, unit / 2, unit},
                      scratch.front);
        bool nested = false;
        // The compiler emits paths in preorder. A software room has
        // at most one forward exit, so its continuation is adjacent.
        if (i + 1 < planes::routeCount && planes::routes[i + 1].depth == 3) {
            const auto next = planes::routes[i + 1].path[2];
            obj.entrances[next] = entry;
            rear.prepare(eye, next, a, b, front.wall, scratch.rear);
            nested = true;
        }
        auto* dst = reinterpret_cast<uint8_t*>(obj.portal.words) + page.base * 64;
        for (int y = 0; y < page.area.height(); ++y) {
            const Row row = front.next();
            const Row back = nested ? rear.next() : Row{};
            auto* out = dst + (y >> 3) * width * 8 + (y & 7) * 8;
            for (int x = 0; x < width; ++x) {
                unsigned color = front.sample(row, x, y);
                if (!color && nested) color = rear.sample(back, x, y);
                out[(x >> 3) * 64 + (x & 7)] = color;
            }
        }
    }
}
