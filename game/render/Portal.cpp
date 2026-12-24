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
    unsigned shift;
    __attribute__((always_inline)) unsigned texel(int uQ12) const {
        const unsigned raw = pixels[uQ12 >> 12];
        return planes::packedFlats ? (raw >> shift) & 15 : raw;
    }
    __attribute__((always_inline)) unsigned word(int uQ12) const {
        unsigned w = 0;
#pragma GCC unroll 4
        for (int j = 0; j < 4; ++j, uQ12 += du)
            w |= unsigned(pixels[uQ12 >> 12]) << (8 * j);
        if constexpr (planes::packedFlats) w = (w >> shift) & 0x0f0f0f0f;
        return w | tint * 0x01010101;
    }
};
constexpr int unit = 4096;
__attribute__((always_inline)) inline Row traceRoom(const Aperture& entry, const Aperture& wall,
                                                    int width, int h0, int h1, const uint8_t* src,
                                                    unsigned wallTint, unsigned flatTint) {
    const int mid = width * unit / 2;
    if (unsigned(wall.v) < 64 * unit)
        return {src + (wall.v >> 12) * width, wall.u + mid, wall.du, wallTint, 0};
    const bool floor = wall.v < 0;
    const int a = int((int64_t(floor ? entry.v : 64 * unit - entry.v) * h0) >> 8);
    const int b = int((int64_t(floor ? -wall.v : wall.v - 64 * unit) * h1) >> 8);
    const int t = a <= 0 ? 0 : fixedRatioQ16(a, a + b);
    const auto lerp = [=](int start, int end) { return start + int((int64_t(end - start) * t) >> 16); };
    const int row = t >= 65536 ? 63 : t >> 10;
    return {src + ((floor || planes::packedFlats ? 64 : 128) + row) * width, lerp(entry.u, wall.u) + mid,
            lerp(entry.du, wall.du), flatTint, floor ? 0u : 4u};
}

template <bool terminal>
IWRAM_CODE GBA_OPTIMIZE("Os") __attribute__((noinline)) Row
    trace(const Aperture& entry, const Aperture& wall) {
    constexpr int width = terminal ? lastWidth : firstWidth;
    constexpr int h0 = terminal ? lintel.y - gate.y : top.y - near.y;
    constexpr int h1 = terminal ? high.y - far.y : lintel.y - gate.y;
    const auto* src = textures::pixels() + (terminal ? planes::lastOffset : planes::middleOffset);
    return traceRoom(entry, wall, width, h0, h1, src, terminal ? planes::lastWall : planes::middleWall,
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
        sides[i] = {textures::elevation(planes::nested ? planes::rooms - 2 : 0, right) +
                        (t >= 65536 ? 63 : t >> 10) * 64,
                    (planes::sideTop - gate.y) * unit - hit, -step};
    }
}

// Build only columns that can leave a room. A row that strikes a flat
// before reaching the side still uses trace's ordinary in-bounds sample.
inline __attribute__((always_inline)) void
sideColumns(Side* columns, const Aperture& entry, const Aperture& wall, int width, int apertureWidth,
            int sector, int topY, bsp::Vertex a, bsp::Vertex b, int h0, int h1, int inv) {
    const int half = width * unit / 2;
    auto normalize = [inv](int64_t v) { return int(((v >> 6) * inv) >> 18); };
    for (int i = 0; i < wall.columns; ++i) {
        const int end = wall.u + i * wall.du;
        // Interpolation rounds U and dU separately, up to one tick per column.
        const int start = entry.u + i * entry.du;
        if (unsigned(end + half - 64) < unsigned(width * unit - 128) ||
            unsigned(start + apertureWidth * unit / 2) >= unsigned(apertureWidth * unit))
            continue;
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
        columns[i] = {textures::elevation(sector, right) + (t >= 65536 ? 63 : t >> 10) * 64,
                      at(entry.v, wall.v, topY - a.y, topY - b.y), at(entry.dv, wall.dv, 0, 0)};
    }
}

void rearSides(Side* columns, const Aperture& entry, const Aperture& wall) {
    sideColumns(columns, entry, wall, lastWidth, apertureWidth, planes::rooms - 1, planes::lastTop,
                gate, far, lintel.y - gate.y, high.y - far.y, (1 << 24) / planes::lastExtent);
}

inline unsigned sampleSide(const Side& s, int y, unsigned tint, unsigned shift = 0) {
    int v = (s.v + y * s.dv) >> 12;
    return tint | ((s.texels[v < 0 ? 0 : v > 63 ? 63 : v] >> shift) & 15);
}

// Most rays through the last opening stay within the side planes for the full
// depth. Check the endpoints once, then sample eight pixels per tile.
IWRAM_CODE GBA_OPTIMIZE("O2")
    __attribute__((noinline)) void terminal(uint32_t* dst, Aperture d, const Side* side) {
    Aperture entry{apertureWidth, -apertureWidth / 2 * unit + unit / 2, unit, unit / 2, unit};
    for (int y = 0; y < apertureHeight; ++y, entry.v += unit, d.v += d.dv) {
        const Row row = trace<true>(entry, d);
        int u = row.u;
        auto* out = dst + (y >> 3) * (apertureWidth * 2) + (y & 7) * 2;
        if (u < 0 || u + (apertureWidth - 1) * row.du >= lastWidth * unit) {
            for (int x = 0; x < apertureWidth; ++x, u += row.du) {
                reinterpret_cast<uint8_t*>(out)[(x >> 3) * 64 + (x & 7)] =
                    unsigned(u) < lastWidth * unit ? row.tint | row.texel(u)
                                                   : sampleSide(side[x], y, planes::lastWall);
            }
            continue;
        }
        for (int i = 0; i < apertureWidth / 8; ++i, out += 16) {
#pragma GCC unroll 2
            for (int k = 0; k < 2; ++k) {
                out[k] = row.word(u);
                u += 4 * row.du;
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
                const unsigned index = front.texel(u);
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
                color = unsigned(w) < lastWidth * unit ? rear.tint | rear.texel(w)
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
            rearSides(side.rear, {apertureWidth, (1 - apertureWidth) * unit / 2, unit, unit / 2, unit},
                      d);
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
    int h0, h1, openingHeight, sector;
    Side* columns;

    void prepare(const Camera& eye, unsigned edge, const bsp::Vertex& origin, const bsp::Vertex& upper,
                 Aperture start, Side* side) {
        const auto& opening = level::openings[edge];
        const auto& line = level::linedefs[opening.linedef];
        sector = opening.next;
        room = &planes::chambers[sector];
        const auto a = level::vertices[room->rearBottom];
        const auto b = level::vertices[room->bottom];
        h0 = level::vertices[room->rearTop].y - a.y;
        h1 = level::vertices[room->top].y - b.y;
        // A merge has one full rear cross-section and two smaller
        // entrances. Express the incoming rays in the full cross-section.
        entry = (room->rearBottom == line.v0 && room->rearTop == line.v1)
                    ? start
                    : project(eye, start.columns, origin, upper, a, room->rearRatio);
        wall = project(eye, start.columns, origin, upper, b, room->ratio);
        columns = side;
        openingHeight = planes::apertures[edge].height() * unit;
        const int half = room->width * unit / 2;
        if (wall.u >= -half + 64 && wall.u + (wall.columns - 1) * wall.du < half - 64) return;
        sideColumns(side, entry, wall, room->width, planes::apertures[edge].width(),
                    sector, room->high, a, b, h0, h1, room->invHeight);
    }

    __attribute__((always_inline)) Row at(int y) const {
        auto a = entry, b = wall;
        a.v += y * a.dv;
        b.v += y * b.dv;
        const auto row = traceRoom(a, b, room->width, h0, h1, textures::pixels() + room->cache,
                                   room->wall, room->flat);
        if constexpr (planes::streamSlots) textures::ensureRow(sector, row.pixels);
        return row;
    }

    __attribute__((always_inline)) unsigned sample(const Row& row, int x, int y) const {
        int u = row.u + x * row.du;
        if (unsigned(u) >= unsigned(room->width * unit))
            return sampleSide(columns[x], y, room->wall, textures::shift(sector, u >= 0));
        const unsigned value = row.texel(u);
        return value ? row.tint | value : 0;
    }
};

// A pitched BG can magnify or skip source rows. Walk the actual BG3
// samples and shade a referenced row once, at its full authored width.
IWRAM_CODE GBA_OPTIMIZE("Os")
    __attribute__((noinline, unused)) void paintGraph(uint8_t* dst, const Remote& front, const Remote* rear,
                                              const planes::Layout& area, const RenderFrame& frame,
                                              ObjFrame::Entrance entry, GraphPage::Mask& done) {
    const int width = area.width();
    int previous = -1;
    for (unsigned j = entry.first; j < entry.end; ++j) {
        const int y = (frame.affine[j].bg3Y >> 8) - area.top;
        if (y == previous || unsigned(y) >= unsigned(area.height())) continue;
        previous = y;
        auto& bits = done.bits[y >> 5];
        const unsigned bit = 1u << (y & 31);
        if (bits & bit) continue;
        bits |= bit;
        const Row row = front.at(y);
        // A floor, ceiling or opaque lintel cannot reveal the next
        // chamber. Only project it when the sampled gate V can be open.
        const bool through = planes::graphNested && rear &&
                             unsigned(front.wall.v + y * front.wall.dv) < unsigned(rear->openingHeight);
        const Row back = through ? rear->at(y) : Row{};
        auto* out = dst + (y >> 3) * width * 8 + (y & 7) * 8;
        if (!through && row.u >= 0 && row.u + (width - 1) * row.du < front.room->width * unit) {
            int u = row.u;
            for (int x = 0; x < width; x += 4) {
                *reinterpret_cast<uint32_t*>(out + (x >> 3) * 64 + (x & 7)) = row.word(u);
                u += 4 * row.du;
            }
            continue;
        }
        for (int x = 0; x < width; ++x) {
            unsigned color = front.sample(row, x, y);
            if (!color && through) color = rear->sample(back, x, y);
            out[(x >> 3) * 64 + (x & 7)] = color;
        }
    }
}

template <class Page>
void drawPages(ObjFrame& obj, Page& cache, const Camera& eye, const RenderFrame& frame) {
    if (!cache.valid || cache.root != obj.root || cache.x != eye.x.raw() ||
        cache.y != eye.y.raw() || cache.z != eye.z.raw()) {
        for (auto& mask : cache.rows) mask = {};
        cache.x = eye.x.raw();
        cache.y = eye.y.raw();
        cache.z = eye.z.raw();
        cache.root = obj.root;
        cache.valid = true;
    }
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
        if (planes::graphNested && i + 1 < planes::routeCount && planes::routes[i + 1].depth == 3) {
            const auto next = planes::routes[i + 1].path[2];
            rear.prepare(eye, next, a, b, front.wall, scratch.rear);
            nested = true;
        }
        auto* dst = reinterpret_cast<uint8_t*>(obj.portal.words) + page.base * 64;
        paintGraph(dst, front, nested ? &rear : nullptr, page.area, frame, entry, cache.rows[edge]);
    }
}

} // namespace

void drawGraphPortals(ObjFrame& obj, const Camera& eye, const RenderFrame& frame) {
    if constexpr (!planes::compact) drawPages(obj, obj.portal, eye, frame);
}
