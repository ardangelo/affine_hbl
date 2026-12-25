#include "game/assets/SurfaceTextures.hpp"
#include "Renderer.hpp"
#include "Workspace.hpp"
#include "Lighting.hpp"
#include "system/Optimize.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "game/level/Reverse.hpp"
#include "math/division.hpp"
#ifdef SYS_GBA
#include "system/System.hpp"
#else
#define IWRAM_CODE
#endif

// The folded shop only emits these strips in the inspection geometry
// pass. Other profiles can sample them while building a cached turn.
#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_ELBOW)
#define WALL_STRIP_CODE __attribute__((section(".iwram0"), long_call))
#else
#define WALL_STRIP_CODE IWRAM_CODE
#endif

namespace {
// The camera rays share their Y and Z components across a scanline.
// At horizontal offset u the side-plane intersection is
// (eyeY,eyeZ) + distance * (rayY,rayZ) / abs(u). Sample a 2x2 pixel
// footprint at its center. Both sides use the same absolute offsets.

// The compiler proves the end wall bounds every pitched side ray.
constexpr auto& jambTop = level::vertices[profile::nearTop];
constexpr auto& jambBottom = level::vertices[profile::nearBottom];
constexpr unsigned jambScale = (1u << 28) / (jambTop.y - jambBottom.y);

struct Reciprocals {
    unsigned factors[121]{};
    constexpr Reciprocals() {
        for (unsigned i = 0; i < 121; ++i)
            factors[i] = ((1u << 21) + i) / (2 * i + 1);
    }
};
constexpr Reciprocals reciprocals;
// Eye Y (down) and Z in Q12. Ray through the first eight-sample
// block center in Q8, and vertical basis in Q12.
struct View {
    int y, z, by, bz, cos, sin, focal, room, side;
    int first = 0, end = 10;
    unsigned shift = 0;
};
struct alignas(4) Offsets {
    uint16_t word[10];
};
struct ColumnSource {
    Offsets offsets;
    const uint8_t* pixels;
    const int32_t* bounds;
    unsigned shift;
};

// Keep the fractional parts in the low 26 bits of each coordinate.
// Every elevation spans its own room bounds once. At level pitch all
// eight samples in a word come from one column of the source.
template<bool tilted>
WALL_STRIP_CODE GBA_OPTIMIZE("O2") __attribute__((noinline))
void column(uint32_t* dst, const View& v, int scale, const ColumnSource& source) {
    const int dy = (scale * v.cos + 1024) >> 11;
    const int dz = (scale * v.sin + 1024) >> 11;
    const int y = v.y - ((scale * v.by + 128) >> 8) - ((dy * 7) >> 1);
    const int z = v.z + ((scale * v.bz + 128) >> 8) - ((dz * 7) >> 1);
    const auto* bounds = source.bounds;
    unsigned u = unsigned(z - bounds[0]) * bounds[2];
    unsigned t = unsigned(y + bounds[1]) * bounds[3];
    const unsigned du = unsigned(dz) * bounds[2], dt = unsigned(dy) * bounds[3];
    const auto* src = source.pixels;
    const auto& offsets = source.offsets;
    const unsigned shift = source.shift;
    if constexpr (!tilted) src += (u >> 26) * 64;
    const int first = v.first;
    t += dt * (first * 8);
    u += du * (first * 8);
    // Reject whole 16-row words above the highest ceiling or below
    // the lowest tread. Allow one sample of coverage at both edges.
    int bottom = y + bounds[1] + (first + 1) * 8 * dy;
    const unsigned reach = bounds[4] + 9 * dy;
    for (int k = first; k < v.end; ++k, bottom += 8 * dy) {
        if (tilted && unsigned(bottom) > reach) {
            dst[offsets.word[k]] = 0;
            t += dt * 8;
            u += du * 8;
            continue;
        }
        unsigned even = 0, odd = 0;
#pragma GCC unroll 8
        for (unsigned j = 0; j < 8; ++j) {
            // Place the two six-bit coordinates at the top so ARM
            // can fold the final shift into the load.
            const unsigned pos = tilted ? ((u & 0xfc000000) | (t >> 6)) >> 20 : t >> 26;
            (j & 1 ? odd : even) |= unsigned(src[pos]) << (8 * (j / 2));
            t += dt;
            u += du;
        }
        // Shift and mask the two groups once per word instead of
        // selecting a palette nibble at each texture fetch.
        constexpr unsigned mask = 0x0f0f0f0f;
        dst[offsets.word[k]] = ((even >> shift) & mask) | (((odd >> shift) & mask) << 4);
    }
}
IWRAM_CODE GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void draw(uint32_t* dst, const View& v, int d, int offset, int stride,
                                        int end, int first) {
    // Word destinations for the five small squares or three larger
    // squares with zero through three spare tile rows between them.
    static constexpr Offsets layouts[5] = {
        {0, 8, 32, 40, 64, 72, 96, 104, 128, 136},
        {0, 8, 16, 24, 32, 40, 48, 56, 64, 72},
        {0, 8, 16, 56, 64, 72, 80, 120, 128, 136},
        {0, 8, 16, 88, 96, 104, 112, 184, 192, 200},
        {0, 8, 16, 120, 128, 136, 144, 248, 256, 264},
    };
    // Cache one layout on the stack for the whole strip.
    const ColumnSource source{layouts[stride < 0 ? 0 : 1 + (stride >> 5)],
                              textures::elevation(v.room, v.side),
                              generated::assets::wallBounds + v.room * 5,
                              v.shift | textures::shift(v.room, v.side)};
    for (int u = offset; u < end; u += 2) {
        const unsigned i = (u - offset) / 2 + first;
        const int scale = int((d * reciprocals.factors[u] + 32768u) >> 16);
        auto* out = stride < 0 ? dst + (i / 8) * 16 + i % 8 : dst + 8 + (i / 8) * 32 + i % 8;
        if (v.sin)
            column<true>(out, v, scale > 4096 ? 4096 : scale, source);
        else
            column<false>(out, v, scale > 4096 ? 4096 : scale, source);
    }
#ifdef SHOP_FOLDED
    // A pitched gate can expose the unused columns of the last 16px
    // tile group. Clear only those columns, respecting shared tile rows.
    if (end < 120) {
        const unsigned samples = (end-offset)/2;
        for (unsigned u=samples; u%8; ++u) {
            const unsigned i = u+first;
            auto* out = stride<0 ? dst+(i/8)*16+i%8 : dst+8+(i/8)*32+i%8;
            for (auto word : source.offsets.word) out[word] = 0;
        }
    }
#endif
}

struct Strip {
    int distance, room, left, end;
    int side, tile, stride;
    bool small;
    int clipEnd, gateDepth, divider;

    bool slim() const { return small && stride == 32; }
};

// A tilted doorway can expose different rooms in the same column.
// The midpoint between its jamb and the nearer wall is hidden by opaque
// masonry. Clip there, leaving a margin for the BG's integer window.
__attribute__((noinline)) void trim(uint32_t* dst, const Strip& strip, const View& v) {
    const int end = strip.clipEnd < strip.end ? strip.clipEnd : strip.end;
    const int step = strip.divider * v.sin;
    for (int u = strip.left; u < end; u += 2) {
        const unsigned i = (u - strip.left) / 2 + (strip.slim() ? 4 : 0);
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
// One continuous OAM strip spans the inner wall, the connecting jamb
// and the visible outer wall. The two side planes use their
// own depth and share an OBJ palette. Project the jamb once per 16-row tile word.
struct Seam {
    int first, last, wallStart, width, room;
    int ratio, step, scale;
};
IWRAM_CODE GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void overlay(uint32_t* dst, const View& v, const Strip& strip,
                                           const Seam& s) {
    if constexpr (!profile::joined) return;
    const int d = strip.distance, inner = d - s.width;
    const int first = s.first >> 4, last = (s.last - 1) >> 4;
    const int skip = strip.slim() ? 4 : 0;
    int r = s.ratio + s.step * first;
    const auto clamp = [&](int n) {
        return n < strip.left ? strip.left : n > strip.end ? strip.end : n;
    };
    const int scale = s.scale;
    const auto* texture = textures::pixels() + profile::jambOffset;
    const int dy = (scale * v.cos + 1024) >> 11;
    const unsigned step = dy * jambScale;
    for (int k = first; k <= last; ++k, r += s.step) {
        const int jamb = int((int64_t(inner) * r) >> 24);
        const int start = clamp((jamb + 1) & ~1);
        const int stop = clamp((int((int64_t(d) * r) >> 24) + 1) & ~1);
        if (start >= stop) continue;
        const int gap = strip.stride - 32;
        const int off = strip.small ? k * 8 + (k / 2) * 16
                                    : 8 + k * 8 + (k >= 3 ? gap : 0) + (k >= 7 ? gap : 0);
        // Jamb V spans the authored height. U starts at the edge of the cut.
        const int y = jambTop.y * 16 + v.y - ((scale * (v.by - k * v.cos) + 128) >> 8);
        const unsigned t = unsigned(y - ((dy * 7) >> 1)) * jambScale;
        unsigned phase = unsigned((start - jamb) * scale + scale / 2);
        unsigned i = (start - strip.left) / 2 + skip;
        const unsigned n = i + (stop - start) / 2;
        for (; i < n; ++i) {
            const int idx = strip.small ? (i / 8) * 16 + i % 8 : (i / 8) * 32 + i % 8;
            constexpr unsigned margin = profile::jambMargin;
            const unsigned u = phase >> (profile::texelShift + 4) < margin ? phase >> (profile::texelShift + 4) : margin - 1;
            const auto* src = texture + (strip.side ? profile::jambWidth - margin + u : margin - 1 - u) * 64;
            unsigned word = 0;
#pragma GCC unroll 8
            for (unsigned j = 0; j < 8; ++j)
                word |= unsigned(src[(t + j * step) >> 26]) << (4 * j);
            dst[off + idx] = word;
            phase += unsigned(scale) * 2;
        }
    }
}
IWRAM_CODE GBA_OPTIMIZE("Os")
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
    // The outer sidewall can also show beside the lintel. Cover its
    // entire span plus one block of rounding slack.
    const int outer = v.sin > 0 ? (s.wallStart >> 4) - 1 : last + 1;
    const int far = clamp((int((int64_t(d) * (s.ratio + s.step * outer)) >> 24) - 2) & ~1);
    const int stride = strip.small ? -16 : strip.stride - 32;
    const int skip = strip.slim() ? 4 : 0;
    if (strip.left < near) {
        View c = v;
        c.room = s.room;
        // The inner wall is occluded outside the cut. Leave a whole word of
        // coverage at each endpoint for the two-pixel sample footprint.
        c.first = first;
        c.end = last + 1;
        draw(dst, c, inner, strip.left, stride, near, skip);
    }
    if (far < strip.end) draw(dst, v, d, far, stride, strip.end, skip + (far - strip.left) / 2);
    if ((int64_t(d) * (r > end ? r : end) >> 24) < strip.left ||
        (int64_t(inner) * (r < end ? r : end) >> 24) >= strip.end)
        return;
    overlay(dst, v, strip, s);
}

// Each word covers 16 display rows. Only the boundary word can
// contain both siblings. Shade that word twice and splice its nibbles.
GBA_COLD_CODE void branchStrip(uint32_t* dst, const Strip& strip, View v, const ObjFrame& frame) {
    // OBJ samples outside the cuts can extend beyond a tilted BG
    // window. Leave those texels transparent even on a reused page.
    const int words = strip.small ? 160 : 3 * strip.stride;
    for (int i = 0; i < words; ++i) dst[i] = 0;
    const unsigned gate = level::sectors[frame.root].opening;
    const int stride = strip.small ? -16 : strip.stride - 32;
    const int first = strip.slim() ? 4 : 0;
    auto paint = [&](unsigned edge, int begin, int end, uint32_t* out) {
        if (end <= begin) return;
        v.room = level::openings[edge].next;
        v.first = begin;
        v.end = end;
        draw(out, v, strip.distance, strip.left, stride, strip.end, first);
    };
    const auto& a = frame.entrances[gate];
    const auto& b = frame.entrances[gate + 1];
    const int lo = b.first / 16, hi = (b.end + 15) / 16;
    const int start = a.first / 16, end = (a.end + 15) / 16;
    paint(gate, start, end, dst);
    if (!b.end) return;
    if (lo >= end || hi <= start) {
        paint(gate + 1, lo, hi, dst);
        return;
    }
    const int k = lo < start ? start : lo;
    paint(gate + 1, lo, k, dst);
    paint(gate + 1, k + 1, hi, dst);
    auto* src = workspace::storage.strip;
    paint(gate + 1, k, k + 1, src);
    unsigned mask = 0;
    for (int j = 0; j < 8; ++j) {
        const int row = k * 16 + 2 * j + 1;
        if (row >= b.first && row < b.end) mask |= 15u << (j * 4);
    }
    const int off = strip.small ? k * 8 + (k / 2) * 16
                                : 8 + k * 8 + (k >= 3 ? stride : 0) + (k >= 7 ? stride : 0);
    for (int u = strip.left; u < strip.end; u += 2) {
        const int col = first + (u - strip.left) / 2;
        const int at = off + (col / 8) * (strip.small ? 16 : 32) + col % 8;
        dst[at] = (dst[at] & ~mask) | (src[at] & mask);
    }
}

struct Plan {
    Seam seam{};
    // Two strip groups, two sides, up to two strips on each side.
    Strip strips[MaxWallStrips];
    int count = 0;
    int frontCount = 0;

    __attribute__((noinline)) GBA_OPTIMIZE("Os") void add(int side, int distance, int room, int lo,
                                                          int end) {
        // Overlap by one sample to account for the half-open edge of a
        // flipped sprite. Every column stays on the same screen grid.
        int u = lo > 1 ? (lo & ~1) - 2 : 0;
        end = (end + 1) & ~1;
        while (u < end) {
            const int limit = end < u + 64 ? end : u + 64;
            int stride = ((limit - u + 15) >> 4) * 32;
            auto& strip = strips[count++];
            strip = {distance, room, u, limit, side, 0, stride, false, 0, 0, 0};
            if (limit == end)
                break;
            u += 62;
        }
    }
    // Prefer the cheaper strip where it fits the resident page.
    // Five short squares need more tile rows than three big ones.
    int cycles = 0;
    GBA_OPTIMIZE("Os") bool fit() {
        unsigned words = 0;
        for (int i = 0; i < count; ++i) {
            auto& strip = strips[i];
            strip.small = strip.stride <= 64;
            if (strip.slim()) words += 16;
            words += strip.small ? 160 : 3 * strip.stride;
        }
        if (words > WallWordCapacity) {
            for (int i = 0; i < count; ++i) {
                if (strips[i].slim()) strips[i].small = false;
            }
        }
        cycles = 0;
        words = 0;
        for (int i = 0; i < count; ++i) {
            auto& strip = strips[i];
            strip.tile = FirstStreamTile + words / 8;
            cycles += objCycles(strip.slim() ? 16 : strip.small ? 32 : 64);
            words += strip.small ? (strip.slim() ? 176 : 160) : 3 * strip.stride;
        }
        return words <= WallWordCapacity && cycles <= ObjScanlineCycles;
    }
    WALL_STRIP_CODE __attribute__((noinline)) GBA_OPTIMIZE("Os")
    void emit(ObjFrame& frame, View& v, [[maybe_unused]] bool reverse) const {
        frame.wallCycles = cycles;
        frame.jambRatio = seam.ratio;
        frame.jambStep = seam.step;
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
            // OAM selects one palette per strip. Evaluate forward depth
            // at its midpoint rather than using the camera's sector.
            const unsigned mid = (strip.left + strip.end) / 2;
            const unsigned scale = (strip.distance * reciprocals.factors[mid] + 32768) >> 16;
            const unsigned depth = unsigned((uint64_t(scale) * v.focal + 2048) >> 12);
            int room = strip.room;
#ifdef SHOP_FOLDED
            if (reverse) room = reverseView::room(room);
#endif
            const auto light = level::sectors[room].lightLevel;
            const int level = int(lighting::level(light, depth));
            const bool shared = profile::joined && seam.last && j >= frontCount;
            const unsigned bank = shared ? 0 : generated::assets::wallBanks[level];
            // -128 on a flipped 16-wide OBJ samples row 20 at the
            // outside edge, one beyond the eight resident rows.
            const int16_t pc = strip.side ? 128 : (slim ? -127 : -128);
            const auto matrix = internMatrix(frame, {0, 128, pc, 0});
            for (int i = 0; i < length; ++i) {
                const int index = frame.entryCount++;
                auto& obj = frame.oam[index];
                obj.attr0 = (slim ? 0x8100 : 0x300) | ((i * height - (strip.small ? 0 : 16)) & 255);
                obj.attr1 = (strip.small && !slim ? 0x4000 : 0x8000) | (matrix << 9) | (x & 511);
                obj.attr2 = (bank << 12) | 0xc00 | (strip.tile + i * (stride / 8));
            }
            // A single-size 16x32 sprite samples source rows 12..19.
            // Skip one 16-word tile row and start four samples into
            // the next. The doubled 16x16 format starts at row zero.
            if (slim) frame.wallWordCount += 16;
            auto* dst = frame.words + frame.wallWordCount;
            frame.wallWordCount += length * stride;
            v.room = room;
            v.side = strip.side ^ reverse;
            v.shift = shared ? 4 : 0;
            if (shared)
                joined(dst, v, strip, seam);
            else if (profile::forks && j >= frontCount && profile::exitCounts[frame.root] == 2)
                branchStrip(dst, strip, v, frame);
            else
                draw(dst, v, strip.distance, strip.left, strip.small ? -16 : stride - 32,
                     strip.end, slim ? 4 : 0);
            if (strip.clipEnd)
                trim(dst, strip, v);
        }
    }
};

int project(int distance, int ratio) { return int((int64_t(distance) * ratio) >> 24); }
} // namespace
#ifdef SHOP_GAME
IWRAM_CODE GBA_OPTIMIZE("Os")
#endif
bool appendWalls(ObjFrame& frame, const Camera& camera, bsp::SectorId id, const PortalSpan& span) {
#ifdef SHOP_FOLDED
    const auto& map = camera.reverse ? reverseView::map : level::runtime;
    const auto* ends = camera.reverse ? reverseView::tables.ends : profile::endLines;
#else
    const auto& map = level::runtime;
    const auto* ends = profile::endLines;
#endif
    const auto& p = camera.projection;
    const int x = camera.x.raw(), y = camera.y.raw(), z = camera.z.raw();
    const int sine = (p.forwardY + 32) >> 6, cosine = (p.forwardZ + 32) >> 6;
    const int ray = (p.focalDistance * cosine + 2048) >> 12;
    View v{-y * 16, z * 16, (p.focalDistance * sine + 2048) >> 12, ray,
           cosine, sine, p.focalDistance, 0, 0};
    const int tilt = (80 * (sine < 0 ? -sine : sine) + 15) >> 4;
    v.by += (145 * cosine + 16) >> 5;
    v.bz -= (145 * sine + 16) >> 5;
    frame.wallWordCount = 0;
    if (id >= map.sectors.count)
        return false;
    const bool hasSeam = profile::joined && span.seamEnd;
    constexpr int layers = 2;
    Plan plan;
    // The leftmost pixel is 120 pixels from center. Its two-pixel
    // sample extends to the exclusive offset 122.
    int end[2] = {122, 122};
    int entryZ = 0, entryWidth[2]{};
    for (int k = 0; k < layers; ++k) {
        const auto& room = map.sectors[id];
        const auto& l = map.layers[map.layerStacks[room.stackOffset]];
        const auto& area = map.visibilityChains[room.polygonOffset];
        const int depth = area.farZ - z;
        if (depth <= 0)
            break;
        int ratio;
        if (k != 1 || !hasSeam) {
            ratio = fixedRatioQ16(ray - tilt, depth);
            if (sine) {
                // Extreme camera depth on the far wall. Only vertices at the
                // far Z can win for the slopes and pitch range of the compiled profile.
                const auto& edge =
                    map.linedefs[ends[id]];
                const int a = map.vertices[edge.v0].y, b = map.vertices[edge.v1].y;
                int farY = ((a > b) == (sine > 0)) ? a : b;
                if constexpr (profile::forks) {
                    // The split can be on BG3 behind an ordinary doorway.
                    // Its end line need not be the first compiled opening.
                    const bool split = profile::exitCounts[id] == 2;
                    if (split || (k && profile::exitCounts[frame.root] == 2)) {
                        const auto* pair = map.openings.data + map.sectors[split ? id : frame.root].opening;
                        const auto& other = map.linedefs[split
                            ? pair[pair[0].linedef == profile::endLines[id]].linedef
                            : profile::endLines[pair[1].next]];
                        const int y2 = map.vertices[sine > 0 ? other.v1 : other.v0].y;
                        if ((y2 > farY) == (sine > 0)) farY = y2;
                    }
                }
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
                         span.wallStart,     -l.xOffset - gate.right,
                         gate.next,          int((int64_t(v.bz) * inv) >> 12),
                         (sine * inv) >> 12, fixedRatioQ16(depth, mid) >> 4};
        }
        const int begin = plan.count;
        for (int side = 0; side < 2; ++side) {
            int d = side ? l.xOffset + l.xWidth - x : x - l.xOffset;
            if (d < 0 || end[side] <= 0)
                continue;
            const int lo = project(plan.seam.last ? d - plan.seam.width : d, ratio);
            if (lo >= end[side] || lo > 120)
                continue;
            // With pitch the widest doorway and the innermost wall column
            // can occur on different rows. A ray reaching this wall must
            // still pass the preceding jamb in XZ. Allow a texel of slack
            // for the affine doorway edge, and keep testing deeper rooms.
            if (entryZ && !plan.seam.last && d * entryZ > (entryWidth[side] + (1 << profile::texelShift)) * depth) continue;
            plan.add(side, d, id, lo, end[side]);
        }
        if (k == 0) plan.frontCount = plan.count;
        if (room.opening == bsp::InvalidId || k + 1 >= layers)
            break;
        const auto& gate = map.openings[room.opening];
#ifdef SHOP_FOLDED
        if (camera.passage >= 0 && camera.passage != profile::gateByLine[gate.linedef]) break;
#endif
        const int gateZ = gate.z - z;
        if (gateZ <= 0)
            break;
        int gateScale = fixedRatioQ16(ray + tilt, gateZ);
        if (sine) {
            int nearY = sine < 0 ? gate.top : gate.bottom;
            if constexpr (profile::forks) {
                if (profile::exitCounts[id] == 2) {
                    const auto& peer = map.openings[room.opening + 1];
                    if (sine < 0 && peer.top > nearY) nearY = peer.top;
                    if (sine > 0 && peer.bottom < nearY) nearY = peer.bottom;
                }
            }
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
            int limit = w > 0 ? project(w, gateScale) + (hasSeam ? 5 : 3) : 0;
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
    while (!plan.fit()) {
        if (hasSeam || !plan.count) return false;
        --plan.count;
    }
#ifdef SHOP_FOLDED
    if (camera.reverse) {
        v.z = -v.z;
        v.bz = -v.bz;
        v.sin = -v.sin;
    }
#endif
    plan.emit(frame, v, camera.reverse);
    return true;
}
