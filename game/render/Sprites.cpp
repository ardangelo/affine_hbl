#include "Workspace.hpp"
#include "Sprites.hpp"
#include "VisibilityTrace.hpp"

#include <climits>

#include "Renderer.hpp"
#include "Lighting.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "game/level/Level.hpp"
#include "math/division.hpp"
#include "system/Optimize.hpp"
#include "math/trig.hpp"
#if defined(SYS_GBA)
#include "system/System.hpp"
#else
#define IWRAM_CODE
#endif

#include "system/ActorTiles.hpp"
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#include "Elbow.hpp"
#ifdef SHOP_TEAM
#include "RunnerArt.hpp"
#endif
#endif

namespace {
__attribute__((always_inline)) inline int32_t roundShift(int64_t value, unsigned bits) {
    // Products here have headroom for the half-unit bias. Arithmetic
    // shift rounds down, so subtract one for negative half-way cases.
    const int64_t bias = (1 << (bits - 1)) - int(value < 0);
    return fixed::clampI64((value + bias) >> bits);
}

} // namespace
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
GBA_OPTIMIZE("Os")
#endif
#if defined(SYS_GBA) && defined(SHOP_TEAM)
__attribute__((section(".iwram1.inspect")))
#elif defined(SHOP_LONGPLAY)
GBA_COLD_CODE
#endif
__attribute__((noinline)) bool projectWorldPoint(const Camera& camera, WorldX x, MapCoord y,
                                                 MapCoord z, ProjectedPoint& result) {
    const int32_t dx = x.raw() - camera.x.raw();
    const int32_t dy = y.raw() - camera.y.raw();
    const int32_t dz = z.raw() - camera.z.raw();
    const int32_t depth = roundShift(
        int64_t(dy) * camera.projection.forwardY + int64_t(dz) * camera.projection.forwardZ, 18);
    if (depth <= ObjNearDepthQ8) return false;
    const int32_t up =
        roundShift(int64_t(dy) * camera.projection.upY + int64_t(dz) * camera.projection.upZ, 18);
    const int32_t lateralRatioQ16 = fixedRatioQ16(dx, depth);
    const int32_t upRatioQ16 = fixedRatioQ16(up, depth);
    result.xQ8 = fixed::saturatingAdd(
        120 << 8, roundShift(int64_t(camera.projection.focalDistance) * lateralRatioQ16, 16));
    result.yQ8 = fixed::saturatingSub(
        80 << 8, roundShift(int64_t(camera.projection.focalDistance) * upRatioQ16, 16));
    result.depthQ8 = depth;
    return true;
}

uint8_t billboardRotation(const Camera& camera, const Mobj& mobj) {
    const uint16_t view =
        uint16_t(_cordic_atan2(camera.z.raw() - mobj.z.raw(), camera.x.raw() - mobj.x.raw()));
    const uint16_t relative = uint16_t(view - mobj.facing.raw());
    return uint8_t(((uint32_t(relative) + 0x1000u) >> 13) & 7u);
}

namespace {
constexpr int min(int a, int b) { return a < b ? a : b; }
constexpr int max(int a, int b) { return a > b ? a : b; }
namespace portals = generated::profile;

#ifdef SHOP_TEAM
// For small divisors, rounding 2^32/d up overestimates the integer
// quotient by at most one. Correct before restoring the sign.
struct Inverse {
    uint32_t table[2049]{};
    constexpr Inverse() {
        for (unsigned d=2;d<=2048;++d) table[d]=~0u/d+1;
    }
};
constexpr Inverse inverse;
__attribute__((noinline)) int pixelRatio(int n,int d) {
    const unsigned a=__builtin_abs(n), b=__builtin_abs(d);
    unsigned q;
    if (b-2>2046) q=udiv(a,b);
    else {
        q=(uint64_t(a)*inverse.table[b])>>32;
        q-=q*b>a;
    }
    return (n^d)<0 ? -int(q) : int(q);
}
__attribute__((noinline)) int artRatio(int n,int d) {
    if (unsigned(n)+32767>65534 || unsigned(d)+2048>4096 || !d) return fixedRatioQ16(n,d);
    return pixelRatio(n*65536,d);
}
#else
constexpr auto artRatio=fixedRatioQ16;
#endif

struct Interval {
    int lo, hi;
    void intersect(int left, int right) {
        lo = max(lo, left);
        hi = min(hi, right);
    }
    // Restrict a positive, linear Q8 texture coordinate to [left,right).
    void texture(int x, int step, int left, int right) {
        if (x + (hi - 1) * step < left || x + lo * step >= right) {
            hi = lo;
            return;
        }
        if (x + lo * step < left) lo = 1 + (fixedRatioQ16(left - 1 - x, step) >> 16);
        if (x + (hi - 1) * step >= right) hi = 1 + (fixedRatioQ16(right - 1 - x, step) >> 16);
    }
};

struct Candidate {
    const bsp::SpritePatch* patch;
    int cx, cy, z, room, bank;
    ObjAffine transform;
    int left, top, right, bottom;
#ifdef SHOP_TEAM
    const uint16_t* source = nullptr;
    unsigned destination = 0;
#endif
    unsigned tile() const {
#ifdef SHOP_TEAM
        return destination;
#else
        return patch->tileIndex;
#endif
    }
    const volatile uint16_t* pixels() const {
#ifdef SHOP_TEAM
        // During construction VRAM still holds the displayed guard pose.
        if (source) return source;
#endif
        return residentActorTiles()+patch->tileIndex*16;
    }
    __attribute__((always_inline)) int u(int x, int y) const {
        return (patch->size * 128 + transform.pa * (x - cx) + transform.pb * (y - cy)) >> 8;
    }
    __attribute__((always_inline)) int v(int y) const {
        return (patch->size * 128 + transform.pd * (y - cy)) >> 8;
    }
};

// Quantizing large images to multiples of four maps a 64-pixel
// displacement to an integral source offset on both axes. Thus all
// pieces sample the same image, even across a pitched seam.
#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_ELBOW)
// Keep projection separate from admission to reduce actor overlay size.
__attribute__((noinline))
#endif
GBA_OPTIMIZE("Os")
bool project(const bsp::MapData& map, const Camera& camera, const Mobj& m, Candidate& c, int lift,
             [[maybe_unused]] int widthLimit, [[maybe_unused]] const SpritePlan& plan,
             [[maybe_unused]] unsigned slot) {
    auto& type = map.thingTypes[m.type];
    const int dz = m.z.raw() - camera.z.raw();
    const auto& p = camera.projection;
    if (dz <= 0) return false;
    const int reach = __builtin_abs(m.x.raw() - camera.x.raw()) - type.sizeXQ8;
    const int nearRay =
        int((int64_t(p.forwardZ) * p.focalDistance) >> 8) - 80 * __builtin_abs(p.forwardY);
    if (reach > 0 && int64_t(reach) * nearRay > int64_t(dz) * (121 << 18)) return false;
    auto state=m.state;
#ifdef SHOP_TEAM
    const bool guard=plan.counterEdges && slot<GuardStream::slots &&
                     type.kind==bsp::ThingKind::Enemy;
    if (guard) {
        if (plan.guardCollapse[slot]) state=type.spawnState;
        else if (plan.guardReaction[slot]) state=map.spriteStates[type.spawnState].next;
    }
#endif
    // Folded guards have already selected their camera-relative view.
    // Avoid projecting their bearing again solely for fallback art.
    const bsp::SpritePatch* patch=nullptr;
    bool flip=false;
#ifdef SHOP_LONGPLAY
    if (slot<3) {
        patch=plan.guardArt[slot].patch;
        flip=plan.guardArt[slot].mirror;
    }
#elif defined(SHOP_TEAM)
    const uint16_t* source = nullptr;
    if (guard) {
        const auto& drawing=plan.guardArt[slot];
        if (drawing.patch && drawing.pixels && drawing.patch->size==32) {
            patch=drawing.patch;
            source=drawing.pixels;
            flip=drawing.mirror;
        }
    }
#endif
    if (!patch) {
        const auto& frame=map.spriteFrames[map.spriteStates[state].frame];
        const int dir=frame.patchCount==1 ? 0 : billboardRotation(camera,m);
        flip=frame.mirrorMask & (1<<dir);
        patch=&map.spritePatches[frame.patches[dir]];
    }
#ifdef SHOP_TEAM
    // Inspection uses the original tile addresses, including on the first
    // frame back from play, before VBlank has restored the overwritten art.
    if (!source && (guard || patch->tileIndex<GuardStream::slots*GuardStream::tiles))
        source=generated::assets::objTiles+patch->tileIndex*16;
#endif
    const auto& art = *patch;
    const int size = art.size;
    const unsigned shift = size == 32 ? 5 : size == 16 ? 4 : 3;
    const int bottom = m.y.raw() + lift - (((size - art.pivotY) * type.sizeYQ8) >> shift);
    const int x = m.x.raw() + (((size / 2 - art.pivotX) * type.sizeXQ8) >> shift) * (flip ? -1 : 1);
    int depth = dz, width, height, skew = 0, cx, cy;
    const auto scaled = [](int value, int scale) {
        return int((int64_t(value) * scale + 32768) >> 16);
    };
    // Longplay only uses transformActors, which keeps verticals upright
    // and moves the horizon instead of tilting the projection basis.
#ifdef SHOP_LONGPLAY
    constexpr bool upright=true;
#else
    const bool upright=!p.forwardY;
#endif
    int scale=0;
    if (upright) {
        if (dz <= ObjNearDepthQ8) return false;
        scale = fixedRatioQ16(p.focalDistance, dz);
        width = scaled(type.sizeXQ8, scale);
        height = scaled(type.sizeYQ8, scale);
        cx = 120 + ((scaled(x - camera.x.raw(), scale) + 128) >> 8);
        cy = 80 + ((scaled(camera.y.raw() - bottom, scale) - height / 2 + 128) >> 8);
    } else {
        // Only the inspection camera tilts the projection basis. Avoid
        // copying both endpoint projections on every folded play frame.
        const auto pitched=[&]()
#if defined(SYS_GBA) && defined(SHOP_TEAM)
            __attribute__((section(".iwram1.inspect"),noinline))
#endif
        {
            // If an endpoint crosses the near plane, fit to the visible
            // segment instead. Extend its basis back to the original pivot.
            const int top = bottom + type.sizeYQ8;
            auto endpoint = [&](int y, int& clipped, ProjectedPoint& result)
#if defined(SYS_GBA) && defined(SHOP_TEAM)
                __attribute__((section(".iwram1.inspect"),noinline))
#endif
            {
                const int forward =
                    scaled(y - camera.y.raw(), p.forwardY >> 2) + scaled(dz, p.forwardZ >> 2);
                if (forward <= ObjNearDepthQ8) {
                    const int dy = (fixedRatioQ16(ObjNearDepthQ8 + 2 - forward, p.forwardY >> 2));
                    y += dy;
                    if (y < bottom || y > top) return false;
                }
                clipped = y;
                return projectWorldPoint(camera, WorldX::fromRaw(x), MapCoord::fromRaw(y), m.z, result);
            };
            int lo, hi;
            ProjectedPoint foot, head;
            if (!endpoint(bottom, lo, foot) || !endpoint(top, hi, head) || hi <= lo) return false;
            depth = (foot.depthQ8 + head.depthQ8) / 2;
            width = scaled(type.sizeXQ8, fixedRatioQ16(p.focalDistance, depth));
            height = foot.yQ8 - head.yQ8;
            skew = foot.xQ8 - head.xQ8;
            if (lo != bottom || hi != top) {
                const int offset = fixedRatioQ16(lo - bottom, hi - lo);
                const int factor = fixedRatioQ16(type.sizeYQ8, hi - lo);
                foot.xQ8 += scaled(skew, offset);
                foot.yQ8 += scaled(height, offset);
                height = scaled(height, factor);
                skew = scaled(skew, factor);
            }
            cx = (foot.xQ8 - skew / 2 + 128) >> 8;
            cy = (foot.yQ8 - height / 2 + 128) >> 8;
            return true;
        };
        if (!pitched()) return false;
    }
    if (width <= 0 || height <= 0) return false;
    int pa = fixedRatioQ16(size, width), pd = height == width ? pa : fixedRatioQ16(size, height);
    if (pa > 32767 || pd > 32767) return false;
    int pb = skew ? -scaled(pa, fixedRatioQ16(skew, height)) : 0;
    if (pb < -32767 || pb > 32767) return false;
    if (pa < 128 || pd < 128 || pa < 128 + __builtin_abs(pb)) {
#ifdef TURN_CROWD
        // Keep every 64-pixel piece inside its 32-texel source, even
        // at the transition from a single OBJ. Trim skew before scale.
        const int a = min(128, max(4, (pa + 2) & ~3));
        const int d = min(128, max(4, (pd + 2) & ~3));
        const int b = max(a - 128, min(128 - a, (pb + 2) & ~3));
#else
        const int d = max(4, (pd + 2) & ~3);
        int a = max(4, (pa + 2) & ~3), b = (pb + 2) & ~3;
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
        // A prone silhouette spans more than one guard box up close.
        // Keep the authored aspect ratio and let piece() clip at the
        // screen edge instead of narrowing the body to fit 64 pixels.
        if (widthLimit)
            a=max(a,((art.right-art.left)*widthLimit+3)&~3);
#endif
#endif
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
        if (plan.counterEdges) {
            // The scenery uses vertical faces and an offset horizon. Anchor
            // the quantized OBJ at the authored contact, even at overscale.
#ifdef SHOP_TEAM
            if (!upright)
#endif
                scale=fixedRatioQ16(p.focalDistance,dz);
            cy=p.horizon+((scaled(camera.y.raw()-m.y.raw()-lift,scale)
                           -artRatio(art.pivotY-size/2,d)+128)>>8);
        } else
#endif
        {
            // Preserve the center ray as the slope is rounded. An offscreen
            // pivot otherwise amplifies a 1/256 step into a large jump.
            const int oldY = cy;
            if (pd != d) cy = 80 + scaled(cy - 80, fixedRatioQ16(pd, d));
            if (pa != a || pb != b || (pb && oldY != cy))
                cx = 120 + sdiv((cx - 120) * pa + pb * (oldY - 80) - b * (cy - 80), a);
        }
        pa = a;
        pd = d;
        pb = b;
    }
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
    else if (plan.counterEdges) cy+=p.horizon-80;
#endif
    if (flip) {
        pa = -pa;
        pb = -pb;
    }
    // Invert the actual fixed-point coefficients, rounding outwards.
    // Bound only the authored nontransparent rectangle.
    const int t = cy + ((artRatio(art.top - size / 2, pd) + 255) >> 8);
    const int b = cy + ((artRatio(art.bottom - size / 2, pd) + 255) >> 8);
    if (t >= 160 || b <= 0) return false;
    const int h0 = pb * (max(t, 0) - cy), h1 = pb * (min(b, 160) - cy);
    const int l = cx + (artRatio((art.left - size / 2) * 256 - max(h0, h1), pa) >> 16);
    const int r = cx + (artRatio((art.right - size / 2) * 256 - min(h0, h1), pa) >> 16);
    int left = max(0, min(l, r)), right = min(240, max(l, r) + 1);
    if (right > left && !pb) {
        if (unsigned(((left - cx) * pa + size * 128) >> 8) - art.left >=
            unsigned(art.right - art.left))
            ++left;
        if (unsigned(((right - 1 - cx) * pa + size * 128) >> 8) - art.left >=
            unsigned(art.right - art.left))
            --right;
    }
    if (left >= right) return false;
    int light = lighting::level(map.sectors[m.sector].lightLevel, depth);
    c = {&art,
         cx,
         cy,
         dz,
         m.sector,
         portals::actorBase + ((light * (16 - portals::actorBase)) >> 5),
         {int16_t(pa), int16_t(pb), 0, int16_t(pd)},
         left,
         max(0, t),
         right,
         min(160, b)};
#ifdef SHOP_TEAM
    c.source=source;
    c.destination=guard ? slot*GuardStream::tiles : art.tileIndex;
#endif
    return true;
}

// A row's entrance is the intersection of the actual cuts made by
// drawSector. A nested aperture uses the sampled tint to distinguish
// the last room from the nearer surfaces.
struct Geometry {
    const bsp::MapData& map;
    const Camera& eye;
    const RenderFrame& bg;
    const LightingFrame& light;
    const MapDepthFrame& depth;
    const ObjFrame& obj;

    // A merge can be reached along either arm. Their row ranges
    // are disjoint. Only the first two cuts are hardware windows.
    const portals::Route* route(int room, int row = -1) const {
        for (auto& p : workspace::storage.actors.paths[room])
            if (p.end && (row < 0 || (row >= p.first && row < p.end))) return &portals::routes[p.index];
        return nullptr;
    }

    bool reachable(int room) const {
        if (room == obj.root) return true;
        if constexpr (portals::compact) return obj.entrances[room - 1].end;
        return route(room);
    }

    // BG3 may contain a full, reduced or terminal view.
    // The material generator validates every gate's central opening.
    const portals::Layout& aperture(int gate, bool rear) const {
        if (!portals::compact && rear) return portals::pages[gate].area;
#ifdef SHOP_FOLDED
        if (eye.reverse) gate = profile::gates-1-gate;
#endif
        return rear ? obj.portal.aperture() : portals::apertures[gate];
    }

#if defined(SYS_GBA) && defined(SHOP_TEAM)
    __attribute__((section(".iwram1.inspect")))
#elif defined(SHOP_LONGPLAY)
    GBA_COLD_CODE
#endif
    __attribute__((noinline)) GBA_OPTIMIZE("Os") Interval
        clip(const Candidate& c, int y, bool checkDepth = true) const {
        Interval span{c.left, c.right};
        const auto& p = eye.projection;
        const int ray = (int64_t(p.forwardZ) * p.focalDistance >> 8) + (y - 80) * p.forwardY;
        if (ray <= 0) return {};
        const auto& room = map.sectors[c.room];
        const auto& layer = map.layers[map.layerStacks[room.stackOffset]];
        const int x = eye.x.raw();
        // The side planes occlude past their intersection with the
        // actor's constant-Z plane, not at the far BG window edge.
        const int left = layer.xOffset - x, right = left + layer.xWidth;
        const int rz = ray >> 10;
        if (left * rz > (span.lo - 120) * c.z * 256 || right * rz <= (span.hi - 121) * c.z * 256) {
            const int ratio = fixedRatioQ16(rz, c.z);
            span.intersect(120 + int((int64_t(left) * ratio + 0xffffff) >> 24),
                           120 + int((int64_t(right) * ratio + 0xffffff) >> 24));
        }
        const auto& lamps = light.rows[y];
        const auto& d = depth.rows[y];
        int hit = lamps.front.room == c.room  ? d.frontQ16
                  : lamps.back.room == c.room ? d.backQ16
                                              : 0;
        if (checkDepth && hit > 0 && int64_t(hit) * ray <= (int64_t(c.z) << 26)) return {};
#ifdef TURN_CROWD
        // Most crowd billboards belong to the eye's sector. Keep that
        // clip in the overlay and pay for portal traversal only on demand.
        if (c.room == obj.root) return span;
        return portalClip(c, y, span);
    }

    GBA_COLD_CODE GBA_OPTIMIZE("Os")
    Interval portalClip(const Candidate& c, int y, Interval span) const {
        const auto& lamps = light.rows[y];
        const int x = eye.x.raw();
#endif
        const portals::Route* path = nullptr;
        int first = obj.root, limit = c.room;
        if (!portals::compact && c.room != obj.root) {
            path = route(c.room, y);
            if (!path) return {};
            first = 0;
            limit = min(2, path->depth);
        }
        for (int k = first; k < limit; ++k) {
            const int i = portals::compact ? k : path->path[k];
            const auto& entry = obj.entrances[i];
            if (y < entry.first || y >= entry.end || span.lo >= span.hi) return {};
            using E = ObjFrame::Entrance;
            if (entry.route == E::Full) continue;
            if (portals::compact && entry.route == E::Joined) {
                // Match the two-pixel sample grid and 16-line jamb
                // phase of SideWalls::overlay, including pitch.
                const auto& gate = map.openings[i];
                const int ratio = obj.jambRatio + obj.jambStep * (y >> 4);
                auto edge = [&](int offset) {
                    return (int((int64_t(offset) * ratio) >> 24) + 1) & ~1;
                };
                span.intersect(120 - edge(x - gate.left), 120 + edge(gate.right - x));
                continue;
            }
            const bool rear = (portals::compact || portals::pageTiles != 0) && entry.route == E::Vista;
            const auto a = renderLayer(bg, y, rear);
            span.intersect(a.left, a.right);
            if (span.lo >= span.hi) return {};
            const auto& hole = aperture(i, rear);
            span.texture(a.X, a.PA, hole.left * 256, hole.right * 256);
            if (rear) {
                if (lamps.back.group != lighting::vistaGroup) return {};
                const int v = a.Y >> 8;
                if (v < hole.top || v >= hole.bottom) return {};
                const int origin = hole.left;
                if (portals::compact ? portals::nested && i == portals::exitOpening &&
                                      obj.portal.view != PortalFrame::Terminal : path->depth == 3) {
                    auto reachesLast = [&](int sx)
#ifdef TURN_CROWD
                        __attribute__((always_inline))
#endif
                    {
                        const int u = (a.X + a.PA * sx) >> 8;
                        const unsigned base = portals::compact ? 0 : portals::pages[i].base;
                        const unsigned tile = base +
                            ((v - hole.top) >> 3) * (hole.width() / 8) + ((u - origin) >> 3);
                        const unsigned pixel = tile * 64 + (v & 7) * 8 + (u & 7);
                        const int tint =
                            (obj.portal.words[pixel >> 2] >> ((pixel & 3) * 8 + 4)) & 15;
                        if constexpr (!portals::compact) {
                            const auto& last = portals::chambers[c.room];
                            return tint == (last.wall >> 4) || tint == (last.flat >> 4);
                        }
                        return tint == (portals::lastWall >> 4) || tint == (portals::lastFlat >> 4);
                    };
                    while (span.lo < span.hi && !reachesLast(span.lo))
                        ++span.lo;
                    while (span.lo < span.hi && !reachesLast(span.hi - 1))
                        --span.hi;
                }
            }
        }
        return span;
    }
};

constexpr auto& scratch = workspace::storage.actors;


uint32_t mask(int lo, int hi) {
    return hi <= 0 || lo >= 32 || hi <= lo
               ? 0
               : (0xffffffffu << max(lo, 0)) & (0xffffffffu >> (32 - min(hi, 32)));
}
#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_ELBOW)
IWRAM_CODE __attribute__((target("thumb"),noinline))
#elif defined(TURN_CROWD)
__attribute__((noinline))
#else
__attribute__((always_inline)) inline
#endif
uint32_t range(const Candidate& c, int y, int l, int r) {
    if (l >= r) return 0;
    const int a = c.u(l, y), b = c.u(r - 1, y);
    return mask(min(a, b), max(a, b) + 1);
}

#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
// Intersect the silhouette at its own camera depth. Group adjacent rays
// before projecting the hidden rows back onto the affine source. A texel
// seen on both sides of an edge goes through the normal OBJ repair pass.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
// Only folded gameplay supplies counterEdges. Its guard cut runs
// in the same actor phase as the per-ray contact masks.
#if defined(SYS_GBA) && defined(SHOP_CARTRIDGE) && defined(SHOP_TEAM)
__attribute__((section(".iwram9"),noinline))
#else
IWRAM_CODE __attribute__((noinline))
#endif
GBA_OPTIMIZE("Os")
bool cutGuard(Candidate& c,const ObjFrame& page,int edge,bool& masked) {
    const auto& art=*c.patch;
#if defined(SHOP_TEAM) || defined(SHOP_LONGPLAY)
    // A wide, upright drawing needs exact per-ray stops, including
    // disjoint openings at the same height. No source masks are needed.
    if (c.right-c.left>64) {
        // The first and last tiles may include unused rays outside
        // the silhouette. Initialize their padding before sampling.
        static_assert(sizeof scratch.hidden>=120);
        __builtin_memset(scratch.hidden,0,120);
        auto* stops=reinterpret_cast<unsigned char*>(scratch.hidden);
        int bottom=0;
        for (int i=c.left/2;i<(c.right+1)/2;++i) {
            int end=min(c.bottom,2*turns::elbow::opening(page,i,c.z,edge).bottom);
            stops[i]=end;
            masked|=end<c.bottom;
            bottom=max(bottom,end);
        }
        c.bottom=bottom;
        return bottom>c.top;
    }
#endif
    // Every opening starts at row zero. Record only the last visible
    // screen row of each run and the two source rows straddling the
    // cut. Prefix/suffix scans recover the same masks in linear time.
    int first=c.left, end=first, hi=0;
    int l=c.right, r=c.left, b=c.top;
    unsigned hidden=0, visible=0;
    bool partial=false;
    for (;;) {
        int bottom=0,next=end;
        if (end<c.right) {
            const auto span=turns::elbow::opening(page,end/2,c.z,edge);
            bottom=min(c.bottom,2*span.bottom);
#ifndef SHOP_EXPOSURE
            // A shared scenery ray can have two distinct lid heights.
            next=min(c.right,(end|1)+1);
#else
            const int rays=turns::elbow::fullPairs ? 60 : turns::elbow::outerRays;
            next=min(c.right,!(end&3) && turns::elbow::paired(end/2,rays) ? end+4 : (end|1)+1);
#endif
            if (end==first || bottom==hi) {
                hi=bottom;
                end=next;
                continue;
            }
        }
        if (first==c.left && end==c.right) {
            if (hi<=c.top) return false;
            if (hi==c.bottom) return true;
        }
        const unsigned columns=range(c,0,first,end);
        if (hi<=c.top) hidden|=columns;
        else {
            l=min(l,first);
            r=end;
            while (b<hi) scratch.rows[b++]={uint8_t(first),0};
            scratch.rows[hi-1].right=end;
            if (hi==c.bottom) visible|=columns;
            else {
                if (!partial) {
                    for (int v=0;v<art.size;++v) scratch.visible[v]=scratch.hidden[v]=0;
                    partial=true;
                }
                scratch.visible[c.v(hi-1)]|=columns;
                scratch.hidden[c.v(hi)]|=columns;
            }
        }
        if (end==c.right) break;
        first=end;
        hi=bottom;
        end=next;
    }
    if (l>=r) return false;
    int last=0;
    for (int j=b-1;j>=c.top;--j) {
        last=max(last,scratch.rows[j].right);
        scratch.rows[j].right=last;
    }
    unsigned any=0, mixed=0;
    const int firstRow=c.v(c.top),lastRow=c.v(c.bottom-1);
    for (int v=firstRow;v<=lastRow;++v) {
        if (partial) hidden|=scratch.hidden[v];
        scratch.hidden[v]=hidden;
    }
    for (int v=lastRow;v>=firstRow;--v) {
        if (partial) visible|=scratch.visible[v];
        const unsigned show=visible&art.rows[v];
        scratch.visible[v]=show;
        any|=show;
        mixed|=show&scratch.hidden[v];
    }
    masked=true;
    scratch.repair=mixed!=0;
    c.left=l; c.right=r; c.bottom=b;
    return any!=0;
}
#endif

// Longplay has no inspection camera. Its only call is the folded
// foreground pass in renderCorner, with per-ray clipping in cutGuard.
#ifndef SHOP_LONGPLAY
// Thumb lacks the signed long multiply used by pitched aperture tests.
// Keep those products on ARM and share the rest of the resident space
// between the geometry and foreground clippers.
#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_ELBOW)
IWRAM_CODE __attribute__((target("arm"), noinline))
#else
inline
#endif
int64_t clipProduct(int a, int b) { return int64_t(a) * b; }

// Only texels visible everywhere they are sampled may survive on an
// affine object. Outside crowd mode, repair mixed texels in screen space.
// The crowd pass can share the actor overlay once its infrequent
// portal and screen-tile paths no longer occupy that space.
#ifndef TURN_CROWD
#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_ELBOW)
__attribute__((target("thumb")))
#endif
#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_ELBOW)
// Folded play uses cutGuard. Only the inspection pass calls classify.
GBA_COLD_CODE
#else
IWRAM_CODE
#endif
#endif
__attribute__((noinline)) GBA_OPTIMIZE("Os") bool classify(const Geometry& g, const Candidate& c, bool& masked) {
    const auto& art = *c.patch;
    const bool level = g.eye.projection.forwardY == 0;
    // Intersect all entrances before checking horizontal visibility.
    Interval uniform{c.left, c.right};
    int t = c.top, b = c.bottom;
    for (int i = g.obj.root; portals::compact && i < c.room; ++i) {
        t = max(t, g.obj.entrances[i].first);
        b = min(b, g.obj.entrances[i].end);
    }
    // A merge may have a gap between its arms. Bound their union here,
    // then keep the per-row path test inside that range.
    if constexpr (!portals::compact) {
        if (c.room != g.obj.root) {
            const auto& paths = workspace::storage.actors.paths[c.room];
            t = max(t, paths[1].end ? min(paths[0].first, paths[1].first) : paths[0].first);
            b = min(b, max(paths[0].end, paths[1].end));
        }
    }
    if (t >= b) return false;
    // Except for the nested software aperture, a level view has
    // constant horizontal cuts. Under pitch the side planes and joined
    // jambs move monotonically, but BG sampling is independently rounded.
    // Check those hardware texture coordinates on every covered row.
    using E = ObjFrame::Entrance;
    bool uniformX =
        !portals::nested || c.room <= portals::exitOpening ||
        g.obj.portal.view == PortalFrame::Terminal ||
        g.obj.entrances[portals::exitOpening].route != E::Vista;
    int firstCut = g.obj.root, endCut = c.room;
    if constexpr (!portals::compact) {
        // A direct child has one BG2 cut even on the way to a fork.
        // In pitched views prove that every intervening sample is clear.
        uniformX = c.room == g.obj.root;
        if (!uniformX) {
            const auto* route = g.route(c.room);
            if (route && route->depth == 1 && !workspace::storage.actors.paths[c.room][1].end) {
                firstCut = route->path[0];
                endCut = firstCut+1;
                uniformX = true;
            }
        }
    }
    const auto& p = g.eye.projection;
    const int step = p.forwardY;
    const int base = int(clipProduct(p.forwardZ, p.focalDistance) >> 8) - 80 * step;
    const int lambda = level ? fixedRatioQ16(c.z, p.focalDistance) : 0;
    if (uniformX) {
        uniform = g.clip(c, t, false);
        if (level && uniform.lo >= uniform.hi) return false;
        if (!level) {
            const auto end = g.clip(c, b - 1, false);
            uniformX = uniform.lo == c.left && uniform.hi == c.right && end.lo == c.left &&
                       end.hi == c.right;
#ifdef TURN_CROWD
            if (c.room == g.obj.root) {
                uniform.intersect(end.lo, end.hi);
                if (uniform.lo >= uniform.hi) return false;
                uniformX = true;
            }
#endif
            for (int i = firstCut; uniformX && i < endCut; ++i) {
                auto route = g.obj.entrances[i].route;
                if (route == E::Front || route == E::Vista) {
                    const bool rear = route == E::Vista;
                    const auto& hole = g.aperture(i, rear);
                    for (int j = t + 1; j < b - 1; ++j) {
                        const auto row = renderLayer(g.bg, j, rear);
                        if (row.left > c.left || row.right < c.right ||
                            row.X + c.left * row.PA < hole.left * 256 ||
                            row.X + (c.right - 1) * row.PA >= hole.right * 256 ||
                            (rear && (g.light.rows[j].back.group != lighting::vistaGroup ||
                                      (row.Y >> 8) < hole.top || (row.Y >> 8) >= hole.bottom))) {
                            uniformX = false;
                            break;
                        }
                    }
                }
            }
        }
    }
    auto blocked = [&](int j) __attribute__((always_inline)) {
        auto m = g.light.rows[j];
        const auto& d = g.depth.rows[j];
        const int hit = m.front.room == c.room ? d.frontQ16 : m.back.room == c.room ? d.backQ16 : 0;
        return hit > 0 &&
               (level ? hit <= lambda : clipProduct(hit, base + j * step) <= (int64_t(c.z) << 26));
    };
    if (uniformX && t == c.top && b == c.bottom && uniform.lo == c.left && uniform.hi == c.right) {
        int j = t;
        while (j < b && !blocked(j))
            ++j;
        if (j == b) {
            // A pitched box grazing an edge can consist entirely of
            // transparent padding. Prove at least one run survives.
            if (!level) {
                int k = t;
                while (k < b && !(art.rows[c.v(k)] & range(c, k, c.left, c.right)))
                    ++k;
                if (k == b) return false;
            }
            masked = false;
            return true;
        }
    }
#ifdef TURN_CROWD
    if (c.room == g.obj.root) {
        // The projected side cuts and affine shear are monotone. Drop
        // any source column that can sample outside either wall.
        int left = 0, right = art.size;
        auto trim = [&](int x, bool lower) {
            const int first = c.u(x, t), last = c.u(x, b - 1);
            if (lower) left = max(first, last) + 1;
            else right = min(first, last);
        };
        if (uniform.lo > c.left) trim(uniform.lo - 1, c.transform.pa > 0);
        if (uniform.hi < c.right) trim(uniform.hi, c.transform.pa < 0);
        const unsigned inside = mask(left, right);
        if (!inside) return false;
        masked = true;
        scratch.repair = false;
        for (int v = 0; v < art.size; ++v) scratch.hidden[v] = ~inside;
        for (int y = t; y < b; ++y)
            if (blocked(y)) scratch.hidden[c.v(y)] = ~0u;
        for (int y = t; y < b; ++y) {
            const int v = c.v(y);
            if (art.rows[v] & ~scratch.hidden[v] & range(c, y, c.left, c.right)) return true;
        }
        return false;
    }
#endif
    // The row walk shares the inspection-only prefix with Geometry::clip.
    // Folded play replaces that prefix with its own guard and contact code.
#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_ELBOW)
    const auto walk=[&]()
#if defined(SHOP_CARTRIDGE) && defined(SHOP_TEAM)
        __attribute__((section(".iwram1.inspect")))
#else
        IWRAM_CODE
#endif
        __attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os") {
#endif
    for (int v = 0; v < art.size; ++v)
        scratch.hidden[v] = scratch.visible[v] = 0;
    uint32_t any = 0, cut = 0;
    // Pitch can change depth each row even on an unsheared sprite.
    // Its horizontal mask stays constant whenever the clip does.
    const bool fixedX = !c.transform.pb && uniformX;
    const unsigned full = fixedX ? range(c, t, c.left, c.right) : 0;
    const unsigned inside = fixedX ? range(c, t, uniform.lo, uniform.hi) : 0;
    const unsigned outside =
        fixedX ? range(c, t, c.left, uniform.lo) | range(c, t, uniform.hi, c.right) : 0;
    for (int y = c.top; y < c.bottom; ++y) {
        const int v = c.v(y);
        auto& row = scratch.rows[y];
        row = {};
        if (v < art.top || v >= art.bottom || !art.rows[v]) continue;
        Interval span{};
        if (y >= t && y < b) {
            if (!uniformX)
                span = g.clip(c, y);
            else if (!blocked(y))
                span = uniform;
        }
        if (span.lo >= span.hi) span = {c.left, c.left};
        row = {uint8_t(span.lo), uint8_t(span.hi)};
        const unsigned bits = art.rows[v];
        unsigned seen, lost;
        if (fixedX) {
            seen = span.lo < span.hi ? bits & inside : 0;
            lost = bits & (span.lo < span.hi ? outside : full);
        } else {
            seen = bits & range(c, y, span.lo, span.hi);
            lost = bits & (range(c, y, c.left, span.lo) | range(c, y, span.hi, c.right));
        }
        scratch.visible[v] |= seen;
        scratch.hidden[v] |= lost;
        any |= seen;
        cut |= lost;
    }
    masked = cut != 0;
    // Crowds conservatively erase mixed texels instead of repairing edges.
    scratch.repair = false;
#ifndef TURN_CROWD
    if (masked)
        for (int v = art.top; v < art.bottom; ++v)
            if (scratch.hidden[v] & scratch.visible[v]) {
                scratch.repair = true;
                break;
            }
#endif
    return any;
#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_ELBOW)
    };
    return walk();
#endif
}

#endif // !SHOP_LONGPLAY

// OBJ charges are constant over a hardware box. A typical scene has
// only a dozen distinct starts and ends. Split runs at most twice per
// insertion, then charge just the overlapped intervals.
IWRAM_CODE __attribute__((noinline)) GBA_OPTIMIZE("Os")
#ifdef SHOP_TEAM
bool charge(int y, int height, int cost, int reserve=0) {
#else
bool charge(int y, int height, int cost) {
#endif
    const int first = max(0, y), end = min(160, y + height);
    if (first >= end) return true;
    auto* r = scratch.runs;
#ifdef SHOP_TEAM
    // Reject before touching any run. Count the optional margin for
    // this test only, leaving those cycles free for actual contacts.
    auto* a=r;
    while (a[1].first<=first) ++a;
    auto* b=a;
    do {
        if (b->cost+cost+reserve>ObjScanlineCycles) return false;
    } while ((++b)->first<end);
    const int left=a->first<first,right=b->first>end;
    const int extra=left+right;
    if (extra) {
        for (auto* i=r+scratch.count;i>=b;--i) i[extra]=*i;
        if (right) b[left]={uint16_t(end),b[-1].cost};
        scratch.count+=extra;
    }
    // Shift and charge the covered spans in a single backwards pass.
    do {
        --b;
        b[left]={b->first,uint16_t(b->cost+cost)};
    } while (b>a);
    a[left].first=first;
#else
    int a = 0;
    while (r[a + 1].first <= first)
        ++a;
    int b = a;
    do {
        if (r[b].cost + cost > ObjScanlineCycles) return false;
    } while (r[++b].first < end);
    const int left = r[a].first < first, right = r[b].first > end;
    if (left + right) {
        for (int i = scratch.count; i >= b; --i)
            r[i + left + right] = r[i];
        if (right) r[b + left] = {uint16_t(end), r[b - 1].cost};
        if (left) {
            for (int i = b; i > a; --i)
                r[i] = r[i - 1];
            r[++a].first = first;
            ++b;
        }
        scratch.count += left + right;
    }
    for (int i = a; i < b; ++i)
        r[i].cost += cost;
#endif
    return true;
}
void uncharge(int y, int h, int cost) { charge(y, h, -cost); }

// Leave one 8x8 fragment for each minimum footprint, including
// runner and partner. Their uploads append after the actor prefix.
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
constexpr unsigned ActorFragmentWords=FragmentWords-5*8;
#else
constexpr unsigned ActorFragmentWords=FragmentWords;
#endif

enum class Result { Ok, Line, Tiles, Entries, Matrices };
struct Writer {
    ObjFrame& out;
    int palette;
    int rowMask=-1;
#ifdef SHOP_TEAM
    // Two full-size masked contacts and one 8px kernel. Price this only
    // against optional affine boxes. Bands can still use all remaining rows.
    int contactRoom=0;
#endif

    // Match the even origins renderCorner publishes on turns.
    bool charge(int y,int height,int cost) const {
        return ::charge(y&rowMask,height,cost);
    }
    void uncharge(int y,int height,int cost) const {
        charge(y,height,-cost);
    }
    // The actor overlay owns all calls to add. Keep charge resident.
#if defined(SYS_GBA) && (defined(SHOP_LONGPLAY) || defined(SHOP_TEAM))
    __attribute__((target("thumb")))
#endif
    __attribute__((noinline)) GBA_OPTIMIZE("Os") Result
        add(int x, int y, int size, bool twice, unsigned tile, ObjAffine matrix) {
        if (out.entryCount >= MaxObjEntries) return Result::Entries;
        // Edge tiles already contain screen pixels. Standard OBJ charges
        // one cycle per pixel and consumes no transform.
        const bool plain = matrix.pa == 256 && !matrix.pb && matrix.pd == 256 && !twice;
        const int w = size * (twice ? 2 : 1), cost = objCycles(w, !plain);
#ifdef SHOP_TEAM
        const int reserve=cost>=objCycles(32) ? contactRoom : 0;
        if (!::charge(y&rowMask,w,cost,reserve)) return Result::Line;
#else
        if (!charge(y, w, cost)) return Result::Line;
#endif
        const unsigned id = plain ? 0 : internMatrix(out, matrix);
        if (id == MaxObjAffineMatrices) {
            uncharge(y, w, cost);
            return Result::Matrices;
        }
        auto& a = out.oam[out.actorCount++];
        ++out.entryCount;
        a.attr0 = (y & 255) | (plain ? 0 : twice ? 0x300 : 0x100);
        a.attr1 = (x & 511) | (id << 9) | ((size == 32 ? 2 : size == 16 ? 1 : 0) << 14);
        a.attr2 = tile | (palette << 12) | 0x400;
        return Result::Ok;
    }
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
    __attribute__((target("thumb"))) GBA_OPTIMIZE("Os")
#endif
    GBA_COLD_CODE void rollback(int first) {
#ifdef SHOP_LONGPLAY
        // A rejected sprite can have written beyond the final word count.
        frames::discardedFragments=true;
#endif
        while (out.actorCount > first) {
            const auto& a = out.oam[--out.actorCount];
            --out.entryCount;
            int y = a.attr0 & 255;
            if (y >= 160) y -= 256;
            const int w = (8 << (a.attr1 >> 14)) * (a.attr0 & 512 ? 2 : 1);
            if (a.attr0&0x4000) uncharge(y,8,2*w);
            else uncharge(y, w, objCycles(w, a.attr0 & 0x100));
        }
    }
    unsigned nextTile() const { return FirstStreamTile + (out.wallWordCount + out.fragmentWords) / 8; }
    uint32_t* dst() const { return actorFragments(out) + out.fragmentWords; }
};
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#include "Runner.hpp"
#ifdef SHOP_TEAM
#include "KaneArt.hpp"
#endif
#endif
#ifdef SHOP_FOLDED
// Rasterize one visible interval in tile order. Keep the source row and
// mask in registers, including under shear, and pack from right to left.
__attribute__((noinline)) GBA_OPTIMIZE("O2")
unsigned packRow(const volatile uint16_t* src, unsigned bits, int pa, int sample, int count) {
    unsigned word = 0;
    do {
        const unsigned u=unsigned(sample)>>8;
        unsigned ink=0;
        if (u<32 && (bits & (1u<<u))) {
            const unsigned pair=src[(u>>3)*16+((u>>2)&1)];
            ink=(pair>>((u&3)*4))&15;
        }
        do {
            word=(word<<4)|ink;
            sample-=pa;
        } while (--count && unsigned(sample)>>8==u);
    } while (count);
    return word;
}
#else
unsigned texel(const bsp::SpritePatch& patch, int u, int v) {
    const unsigned tile = patch.tileIndex + (v / 8) * (patch.size / 8) + u / 8;
    return (residentActorTiles()[tile * 16 + (v & 7) * 2 + ((u & 7) >> 2)] >> ((u & 3) * 4)) & 15;
}

#endif

// Spread eight opacity bits into the low bit of each nibble.
unsigned erase(unsigned word, unsigned bits) {
    bits = (bits | (bits << 12)) & 0x000f000f;
    bits = (bits | (bits << 6)) & 0x03030303;
    bits = (bits | (bits << 3)) & 0x11111111;
    return word & ~(bits * 15);
}

// Shift a source rectangle, leaving transparent padding. Skip tile
// rows above and below the hardware's actual sampling footprint.
#if defined(SYS_GBA) && (defined(SHOP_LONGPLAY) || defined(SHOP_TEAM))
__attribute__((target("thumb"),noinline))
#endif
GBA_OPTIMIZE("Os") Result piece(Writer& w, const Candidate& c, int x, int y, bool masked) {
    const auto& patch = *c.patch;
    const int du = c.u(x, y) - 16, dv = c.v(y) - 16;
    const int l = max(c.left, x - 32), r = min(c.right, x + 32);
    const int t = max(c.top, y - 32), b = min(c.bottom, y + 32);
    if (l >= r || t >= b) return Result::Ok;
    // Drop empty corner pieces before charging a complete double-size
    // hardware box or allocating transparent source padding.
    unsigned used = 0;
    for (int v = max(patch.top, c.v(t)); v <= min(patch.bottom - 1, c.v(b - 1)); ++v)
        used |= patch.rows[v] & (masked ? ~scratch.hidden[v] : 0xffffffffu);
    const int a = c.u(l, t), e = c.u(r - 1, t), f = c.u(l, b - 1), h = c.u(r - 1, b - 1);
    if (!(used & mask(min(min(a, e), min(f, h)), max(max(a, e), max(f, h)) + 1))) return Result::Ok;
    if (!masked && !du && !dv && patch.size == 32)
        return w.add(x - 32, y - 32, 32, true, c.tile(), c.transform);
    // The OBJ restarts at the piece center. Subtracting two rounded
    // source positions can skip the first tile row at a fractional pivot.
    auto tileRow = [&](int dy) { return (16*256 + c.transform.pd*dy) >> 11; };
    const int first =
        min(int((w.nextTile() - FirstStreamTile) / 4), max(0, tileRow(max(-y, -32))));
    const int end = min(4, tileRow(min(159-y, 31)) + 1);
    if (first >= end) return Result::Ok;
    const unsigned words = (end - first) * 32;
    if (w.out.fragmentWords + words > ActorFragmentWords) return Result::Tiles;
    const int tile = w.nextTile() - 4 * first;
    auto result = w.add(x - 32, y - 32, 32, true, tile, c.transform);
    if (result != Result::Ok) return result;
    auto* dst = w.dst();
    // Shift the packed row as a unit. Guard words on both sides cover
    // every horizontal shift with at least one occupied column.
    unsigned buf[12]{};
    const unsigned* in = buf + 4 + (du >> 3);
    const int shift = (du & 7) * 4;
    const auto* src = c.pixels();
    for (int j = first * 8; j < end * 8; ++j) {
        const int v = j + dv;
        auto* line = dst + (j / 8 - first) * 32 + (j & 7);
        if (v < patch.top || v >= patch.bottom
#ifdef SHOP_FOLDED
            || !(patch.rows[v] & (masked ? ~scratch.hidden[v] : 0xffffffffu))
#endif
        ) {
            line[0] = line[8] = line[16] = line[24] = 0;
            continue;
        }
        const auto* row = src + (v / 8) * (patch.size * 2) + (v & 7) * 2;
        unsigned hide = masked ? scratch.hidden[v] : 0;
#pragma GCC unroll 4
        for (int i = 0; i < patch.size; i += 8) {
            unsigned word = row[i * 2] | (unsigned(row[i * 2 + 1]) << 16);
            if (hide & 255) word = erase(word, hide & 255);
            hide >>= 8;
            buf[4 + i / 8] = word;
        }
#pragma GCC unroll 4
        for (int k = 0; k < 4; ++k)
            line[k * 8] = (in[k] >> shift) | ((in[k + 1] << 1) << (31 - shift));
    }
    w.out.fragmentWords += words;
    return Result::Ok;
}

// Tiles in a band are contiguous in the DMA stream, including across
// separate openings. Coalesce only adjacent screen tiles into 16x8 and
// 32x8 boxes. The horizontal shapes cost exactly as much as their pixels.
#ifdef SYS_GBA
__attribute__((target("thumb"),noinline))
#endif
GBA_OPTIMIZE("Os")
Result bandObjects(Writer& w,int x,int y,unsigned used,int first) {
    int entries=0;
    const int cost=w.out.fragmentWords-first;
    unsigned tile=w.nextTile()-cost/8;
    for (;used;used>>=1,x+=8) {
        if (!(used&1)) continue;
        if (w.out.entryCount+entries>=MaxObjEntries) return Result::Entries;
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
        const int count=(used&15)==15 ? 4 : (used&3)==3 ? 2 : 1;
#else
        // Other maps retain their one-entry-per-tile admission order.
        constexpr int count=1;
#endif
        auto& obj=w.out.oam[w.out.actorCount+entries++];
        obj.attr0=(y&255) | (count>1 ? 0x4000 : 0);
        obj.attr1=(x&511) | (count==4 ? 0x4000 : 0);
        obj.attr2=tile | (w.palette<<12) | 0x400;
        tile+=count;
        x+=8*(count-1);
        used>>=count-1;
    }
    if (!w.charge(y,8,cost)) return Result::Line;
    w.out.entryCount+=entries;
    w.out.actorCount+=entries;
    return Result::Ok;
}

#ifdef TURN_CROWD
GBA_COLD_CODE
#elif defined(SYS_GBA) && (defined(SHOP_LONGPLAY) || defined(SHOP_TEAM))
__attribute__((target("thumb"),noinline))
#endif
GBA_OPTIMIZE("Os") Result boundary(Writer& w, const Candidate& c, bool all) {
#ifdef SHOP_FOLDED
    // The source belongs to the entire drawing, even at a split jamb.
    const auto* pixels=c.pixels();
    const unsigned pitch=c.patch->size*2;
#endif
    for (int y = c.top; y < c.bottom; y += 8) {
        int l = c.right, r = c.left;
        unsigned mixed = 0;
        // Group repeated source rows once per band. At close range a
        // single texel can cover several screen rows in every tile.
        struct Run { uint8_t left,right,v,begin,end; unsigned bits; };
        Run runs[8];
        int count=0;
        for (int j=y;j<min(y+8,c.bottom);++j) {
            const auto row=scratch.rows[j];
            if (row.left>=row.right) continue;
            const int v=c.v(j);
            const auto bits=scratch.visible[v] & (all ? ~0u : scratch.hidden[v]);
            if (!bits) continue;
            mixed|=bits;
            l=min(l,row.left);
            r=max(r,row.right);
            if (!c.transform.pb && count) {
                auto& last=runs[count-1];
                if (last.v==v && last.end==j && last.left==row.left && last.right==row.right) {
                    ++last.end;
                    continue;
                }
            }
            runs[count++]={row.left,row.right,uint8_t(v),uint8_t(j),uint8_t(j+1),bits};
        }
        if (l >= r) continue;
        const int pa = c.transform.pa, pb = c.transform.pb;
        const int base = c.patch->size * 128 - pa * c.cx + pb * (y - c.cy);
        // Avoid sampling the whole middle of the sprite when only
        // the outer columns or scattered rail texels need repair.
        unsigned used = 0;
        const int first=w.out.fragmentWords;
        for (int x = l; x < r; x += 8) {
            const unsigned columns=pb ? ~0u : range(c,y,x,x+8);
            if (!(mixed & columns)) continue;
            uint32_t words[8]{};
            unsigned any = 0;
            for (int i=0;i<count;++i) {
                const auto& row=runs[i];
                const int v=row.v,j=row.begin;
                const unsigned bits=row.bits;
                if (!(bits & columns)) continue;
                unsigned word = 0;
                const int start = max(x, row.left);
#ifdef SHOP_FOLDED
                const int stop = min(x+8,row.right);
                if (stop<=start) continue;
                const auto* src = pixels+(v>>3)*pitch+(v&7)*2;
                int sample = base + pa*(stop-1) + pb*(j-y);
                word = packRow(src,bits,pa,sample,stop-start)<<((start-x)*4);
#else
                int sample = base + pa * start + pb * (j - y);
                for (int i = start; i < min(x + 8, row.right); ++i, sample += pa) {
                    int u = sample >> 8;
                    if (unsigned(u) < 32 && (bits & (1u << u)))
                        word |= texel(*c.patch, u, v) << ((i - x) * 4);
                }
#endif
                any |= word;
                for (int k=j;k<row.end;++k) words[k-y]=word;
            }
            if (!any) continue;
            if (w.out.fragmentWords + 8u > ActorFragmentWords) return Result::Tiles;
#if !defined(SHOP_GAME) || !defined(SHOP_ELBOW)
            // Preserve first-failure reporting when both pools would overflow.
            if (w.out.entryCount+(w.out.fragmentWords-first)/8>=MaxObjEntries)
                return Result::Entries;
#endif
            used|=1u<<((x-l)>>3);
            auto* dst = w.dst();
#pragma GCC unroll 8
            for (int k = 0; k < 8; ++k)
                dst[k] = words[k];
            w.out.fragmentWords += 8;
        }
        if (used) {
            const auto result=bandObjects(w,l,y,used,first);
            if (result!=Result::Ok) return result;
        }
    }
    return Result::Ok;
}
#if defined(SHOP_TEAM) || defined(SHOP_LONGPLAY)
// Price the whole affine grid before copying its first patch. Every
// nonempty column charges a complete 64px box, even at a screen edge.
// The silhouette can only use fewer boxes than its bounding rectangle.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("Os")
bool fitsPieces(const Writer& w,const Candidate& c) {
    const int cols=1+((c.right-1-c.cx)>>6)-((c.left-c.cx)>>6);
    const int first=(c.top-c.cy+32)>>6;
    const int last=1+((c.bottom-1-c.cy+32)>>6);
    const int boxes=cols*(last-first);
    if (w.out.entryCount+boxes>MaxObjEntries ||
        w.out.fragmentWords+boxes*128u>ActorFragmentWords) return false;
    const int start=(c.cy-32)&w.rowMask;
    const int top=start+64*first, bottom=start+64*last;
    for (int i=0;i<scratch.count && scratch.runs[i].first<bottom;++i)
        if (scratch.runs[i+1].first>top &&
            scratch.runs[i].cost+cols*objCycles(64)>ObjScanlineCycles) return false;
    return true;
}

// A rail can split one row into several visible spans. Expand the
// drawing once per source scanline. A byte corresponds to one ray.
#if defined(SYS_GBA) && defined(SHOP_TEAM)
__attribute__((target("thumb")))
#endif
__attribute__((noinline)) GBA_OPTIMIZE("Os")
Result stretch(Writer& w,const Candidate& c,bool masked) {
    const auto* stops=reinterpret_cast<const unsigned char*>(scratch.hidden);
    const auto* pixels=c.pixels();
    uint8_t sample[240];
    const int first=masked ? c.left&~7 : c.left,cols=(c.right-first+7)>>3;
    for (int x=0;x<cols*8;++x)
        sample[x]=first+x<c.left || first+x>=c.right ? 32 : c.u(first+x,0);
    unsigned ink[33],line[30],band[30][8];
    ink[32]=0;
    int last=-1;
    for (int y=c.top;y<c.bottom;y+=8) {
        unsigned used=0;
        __builtin_memset(band,0,cols*32);
        const int limit=min(c.bottom,y+8);
        for (int j=y;j<limit;) {
            const int v=c.v(j);
            int end=j+1;
            while (end<limit && c.v(end)==v) ++end;
            if (v!=last) {
                last=v;
                const auto* src=pixels+(v>>3)*64+(v&7)*2;
                for (int u=0;u<32;u+=4) {
                    const unsigned pair=src[(u>>3)*16+((u>>2)&1)];
#pragma GCC unroll 4
                    for (int k=0;k<4;++k) ink[u+k]=(pair>>(k*4))&15;
                }
                for (int i=0;i<cols;++i) {
                    unsigned word=0;
#pragma GCC unroll 8
                    for (int k=0;k<8;++k) word|=ink[sample[i*8+k]]<<(k*4);
                    line[i]=word;
                }
            }
            for (int i=0;i<cols;++i) {
                unsigned word=line[i];
                if (!word) continue;
                // In most repeated rows a ray is either entirely clear
                // or entirely blocked. Only split at an actual stop.
                const auto* stop=stops+first/2+4*i;
                int k=j;
                do {
                    int until=end;
                    if (masked) {
#pragma GCC unroll 4
                        for (int bit=0;bit<4;++bit) {
                            if (k>=stop[bit]) word&=~(255u<<(bit*8));
                            else until=min(until,stop[bit]);
                        }
                        if (!word) break;
                    }
                    used|=1u<<i;
                    do band[i][k-y]=word; while (++k<until);
                } while (k<end);
            }
            j=end;
        }
        if (!used) continue;
        const int start=w.out.fragmentWords;
        for (int i=0;i<cols;++i) {
            if (!(used&(1u<<i))) continue;
            if (w.out.fragmentWords+8u>ActorFragmentWords) return Result::Tiles;
            __builtin_memcpy(w.dst(),band[i],32);
            w.out.fragmentWords+=8;
        }
        const auto result=bandObjects(w,first,y,used,start);
        if (result!=Result::Ok) return result;
    }
    return Result::Ok;
}
#endif
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
// Keep vertical boxes an integral source displacement from the mask
// origin. Starting at the clipped top changes the affine phase. Retain
// the original horizontal pivot whenever the silhouette fits one box.
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
__attribute__((target("thumb"))) GBA_OPTIMIZE("Os")
#endif
GBA_COLD_CODE Result centeredPieces(Writer& w,const Candidate& c,bool masked) {
    // A clipped sliver costs fewer row cycles as ordinary 8px tiles.
    // Otherwise anchor wide pieces at the pivot even when the left
    // edge is off screen, keeping the sampling phase across a strafe.
    const bool wide=4*(c.patch->right-c.patch->left)>__builtin_abs(c.transform.pa);
    if (wide && masked && c.right-c.left<=32)
        return boundary(w,c,true);
    const int first=wide && (!masked || c.right-c.left>64) ?
        c.cx+32+64*((c.left-c.cx)>>6) :
        c.left>=c.cx-32 && c.right<=c.cx+32 ? c.cx : (c.right+c.left)/2;
    const int start=c.cy+64*((c.top-c.cy+32)>>6);
    for (int y=start;y<c.bottom+32;y+=64)
        for (int x=first;x<c.right+32;x+=64) {
            // A rail can mask the guard's feet without touching the center
            // box. Check every source row sampled by the full 64px box,
            // including rows outside the clipped silhouette. An untouched
            // center reuses the resident 32px patch without restreaming it.
            bool cut=masked;
            if (cut && x==c.cx && y==c.cy && c.patch->size==32) {
                cut=false;
                const int end=min(31,c.v(y+31));
                for (int row=max(0,c.v(y-32));row<=end;++row)
                    if (scratch.hidden[row]) { cut=true; break; }
            }
            auto result=piece(w,c,x,y,cut);
            if (result!=Result::Ok) return result;
        }
    return masked && scratch.repair ? boundary(w,c,false) : Result::Ok;
}
#endif

#ifdef SHOP_FOLDED
// Only pitched masks extending beyond a doubled OBJ need this fallback.
// Keep it outside the actor image copied to IWRAM on each overlay swap.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("Os")
Result repairOverhang(Writer& w, const Candidate& c, bool local) {
    const int size = c.patch->size;
    auto edge = c;
    Result result;
    edge.bottom = c.cy-size;
    // Align the repair tile above the doubled box. No scanline
    // should pay for both the transparent tail and the body.
    if (local && edge.top<edge.bottom && edge.bottom>=8) {
        while (edge.top>edge.bottom-8) scratch.rows[--edge.top]={};
    }
    if (edge.top<edge.bottom && (result=boundary(w,edge,true))!=Result::Ok) return result;
    edge.top = c.cy+size;
    edge.bottom = c.bottom;
    if (edge.top<edge.bottom && (result=boundary(w,edge,true))!=Result::Ok) return result;
    if (!scratch.repair) return Result::Ok;
    edge.top = max(c.top,c.cy-size);
    edge.bottom = min(c.bottom,c.cy+size);
    return boundary(w,edge,false);
}
#endif

#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
GBA_OPTIMIZE("Os")
#endif
Result emit(Writer& w, const Candidate& c, bool masked, [[maybe_unused]] bool local) {
#if defined(SHOP_TEAM) || defined(SHOP_LONGPLAY)
    // A rail needs exact stops on each ray. Keep clear interiors
    // affine when they fit, switching to grouped bands under pressure.
    if (local && c.patch->size==32 && c.right-c.left>32) {
        if (masked) {
            if (c.right-c.left>64) return stretch(w,c,true);
        } else if (4*(c.patch->right-c.patch->left)>__builtin_abs(c.transform.pa) &&
                   !fitsPieces(w,c))
            return stretch(w,c,false);
    }
#endif
    const int size = c.patch->size;
    auto fits = [&](int half) {
        return c.left >= c.cx - half && c.right <= c.cx + half && c.top >= c.cy - half &&
               c.bottom <= c.cy + half;
    };
    bool retry = false;
    if (!masked && fits(size)) {
        const int half = fits(size / 2) ? size / 2 : size;
        const Result result = w.add(c.cx - half, c.cy - half, size, half == size, c.tile(),
                                    c.transform);
        // Crowds can exhaust a row with ordinary fitted actors alone. Retry
        // a tiny projection as one exact, non-affine 8x8 entry.
        // A failed charge leaves the writer untouched.
        if constexpr (level::runtime.mapThings.count * objCycles(64) <= ObjScanlineCycles)
            return result;
        if (result != Result::Line || c.right - c.left > 8 || c.bottom - c.top > 8)
            return result;
        retry = true;
    }
    // A fitted mask preserves the original 1D tile layout and matrix.
    // Clear only the source samples that could escape a boundary.
#ifdef SHOP_FOLDED
    // A pitched mask can extend a few rows past the double-size box.
    // Keep the exact source in the box and rasterize just the exposed rows.
    const bool overhang = c.left>=c.cx-size && c.right<=c.cx+size &&
        c.top>=c.cy-size-8 && c.bottom<=c.cy+size+8;
#else
    constexpr bool overhang = false;
#endif
    if (masked && (fits(size) || overhang)
#ifndef TURN_CROWD
        && (c.right - c.left) * (c.bottom - c.top) > 320
#endif
    ) {
        const unsigned words = size * size / 8;
        if (w.out.fragmentWords + words > ActorFragmentWords) return Result::Tiles;
        const auto* src = c.pixels();
        auto* dst = w.dst();
        for (int i = 0; i < size * size / 8; ++i) {
            const int v = (i >> (size == 32 ? 5 : size == 16 ? 4 : 3)) * 8 + (i & 7);
            unsigned word = src[i * 2] | (unsigned(src[i * 2 + 1]) << 16);
            if (word && scratch.hidden[v]) {
                const int shift = (i & (size - 1)) & ~7;
                word = erase(word, (scratch.hidden[v] >> shift) & 255);
            }
            dst[i] = word;
        }
        const int half = fits(size / 2) ? size / 2 : size;
        auto result =
            w.add(c.cx - half, c.cy - half, size, half == size, w.nextTile(), c.transform);
        if (result != Result::Ok) return result;
        w.out.fragmentWords += words;
#ifdef SHOP_FOLDED
        if (!fits(size)) return repairOverhang(w,c,local);
#endif
        return scratch.repair ? boundary(w, c, false) : Result::Ok;
    }
    // Small masks and extreme foreshortening use exact screen tiles.
    if (retry || (masked && (c.right - c.left) * (c.bottom - c.top) <= 320) || c.transform.pd > 128 ||
        __builtin_abs(c.transform.pa) + __builtin_abs(c.transform.pb) > 128) {
#ifdef TURN_CROWD
        // The local clip stores only a source mask. A sliver of a large
        // sprite can still go through the small screen-tile fallback.
        if (!masked || c.room == w.out.root) {
#else
        if (!masked) {
#endif
            for (int i = c.top; i < c.bottom; ++i) {
                const int v = c.v(i);
                scratch.rows[i] = {uint8_t(c.left), uint8_t(c.right)};
                scratch.visible[v] = c.patch->rows[v];
#ifdef TURN_CROWD
                if (masked) scratch.visible[v] &= ~scratch.hidden[v];
#endif
            }
        }
#ifdef SHOP_GAME
        // A pitched billboard can miss fitting a double-size box by
        // just a few rows. Keep the original affine samples in that box
        // and rasterize only the overhang as ordinary screen tiles.
        if (!masked && c.left >= c.cx-size && c.right <= c.cx+size &&
            (c.top < c.cy-size) != (c.bottom > c.cy+size) &&
            c.top < c.cy+size && c.bottom > c.cy-size) {
            const auto result = w.add(c.cx-size,c.cy-size,size,true,c.tile(),c.transform);
            if (result == Result::Ok) {
                auto edge = c;
                if (c.top < c.cy-size) edge.bottom = c.cy-size;
                else edge.top = c.cy+size;
                return boundary(w, edge, true);
            }
        }
#endif
        return boundary(w, c, true);
    }
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
    if (local) return centeredPieces(w,c,masked);
#endif
    for (int y = c.cy + 64 * ((c.top - c.cy + 32) >> 6); y - 32 < c.bottom; y += 64) {
        for (int x = c.cx + 64 * ((c.left - c.cx + 32) >> 6); x - 32 < c.right; x += 64) {
            auto result = piece(w, c, x, y, masked);
            if (result != Result::Ok) return result;
        }
    }
    return masked && scratch.repair ? boundary(w, c, false) : Result::Ok;
}

// Find the supporting edge under the pivot, including for hovering
// enemies. A shadow is optional and must fit entirely on a visible flat.
// Keep the wide projection products in ARM code when admission is Thumb.
#if defined(SYS_GBA) && defined(SHOP_TEAM)
// Only inspection uses this projection and the generic portal clipper.
__attribute__((section(".iwram1.inspect"),noinline))
#endif
GBA_OPTIMIZE("Os") bool shadow(const Geometry& g, const Mobj& m, int rx, Writer& w) {
    const auto& map = g.map;
    const auto& room = map.sectors[m.sector];
    const int z = m.z.raw();
    if (m.sector > g.obj.root) {
        if constexpr (portals::compact) {
            if (g.obj.entrances[m.sector - 1].route == ObjFrame::Entrance::Vista) return false;
        } else {
            const auto* path = g.route(m.sector);
            if (!path || path->depth > 1) return false;
        }
    }
    int floor = INT_MIN;
    for (int i = 0; i < room.polygonCount; ++i) {
        const auto& line = map.linedefs[map.sectorBoundaryLinedefs[room.polygonOffset + i]];
        const auto& a = map.vertices[line.v0];
        const auto& b = map.vertices[line.v1];
        if (z < min(a.z, b.z) || z >= max(a.z, b.z) || min(a.y, b.y) > m.y.raw()) continue;
        const int y = a.y == b.y ? a.y : a.y + sdiv((z - a.z) * (b.y - a.y), b.z - a.z);
        if (y <= m.y.raw()) floor = max(floor, y);
    }
    if (floor == INT_MIN || floor >= g.eye.y.raw()) return false;
    ProjectedPoint foot;
    if (!projectWorldPoint(g.eye, m.x, MapCoord::fromRaw(floor), m.z, foot)) return false;
    const int cx = (foot.xQ8 + 128) >> 8, cy = (foot.yQ8 + 128) >> 8;
    if (unsigned(cx) >= 240 || unsigned(cy) >= 160) return false;
    // Width follows the whole silhouette even when clipped or airborne.
    const int radius = map.thingTypes[m.type].sizeXQ8 / 2;
    const int ry =
        min(rx / 2,
            max(1, int((rx * int64_t(fixedRatioQ16(g.eye.y.raw() - floor, foot.depthQ8)) + 32768) >>
                       16)));
    Candidate bound{};
    bound.left = max(0, cx - rx);
    bound.right = min(240, cx + rx);
    bound.room = m.sector;
    bound.z = z - g.eye.z.raw();
    const int layer = g.light.rows[cy].front.room == m.sector ? 0 : 1;
    const auto& p = g.eye.projection;
    const int ray0 = int(int64_t(p.forwardZ) * p.focalDistance >> 8);
    // Flatten a contact at a tread boundary instead of painting the riser.
    int height = 0;
    for (int h = 1; h <= ry; ++h) {
        int j = cy - h;
        for (; j <= cy + h - 1; j += 2 * h - 1) {
            if (unsigned(j) >= 160) continue;
            const auto& l = layer ? g.light.rows[j].back : g.light.rows[j].front;
            if (l.room != m.sector || l.group != uint8_t(bsp::LightingGroup::Horizontal) ||
                renderLeft(g.bg, j, layer) > bound.left ||
                renderRight(g.bg, j, layer) < bound.right)
                break;
            const auto& d = g.depth.rows[j];
            const int lambda = layer ? d.backQ16 : d.frontQ16;
            const int ray = ray0 + (j - 80) * p.forwardY;
            if (__builtin_abs(int((int64_t(lambda) * ray) >> 26) - bound.z) > radius * 2) break;
            if (m.sector != g.obj.root && (j == cy - 1 || p.forwardY)) {
                auto visible = g.clip(bound, j, false);
                if (visible.lo > bound.left || visible.hi < bound.right) break;
            }
        }
        if (j <= cy + h - 1) break;
        height = h;
    }
    if (!height || w.out.entryCount == MaxObjEntries) return false;
    const int size = rx <= 16 ? 16 : rx <= 32 ? 32 : 64;
    const int code = size == 16 ? 0 : size == 32 ? 2 : 3;
    const bool twice = rx * 2 > size;
    const int width = twice ? 2 * size : size;
    const int top = cy - width / 4;
    if (!charge(top, width / 2, objCycles(width))) return false;
    const int tile = generated::assets::shadowTile + (size == 16 ? 0 : size == 32 ? 2 : 10);
    // Round up so the nontransparent samples stay within the tested footprint.
    const auto matrix =
        internMatrix(w.out, {int16_t((fixedRatioQ16(size * 128, rx) + 65535) >> 16), 0, 0,
                             int16_t((fixedRatioQ16(size * 64, height) + 65535) >> 16)});
    if (matrix == MaxObjAffineMatrices) {
        uncharge(top, width / 2, objCycles(width));
        return false;
    }
    auto& a = w.out.oam[w.out.actorCount++];
    ++w.out.entryCount;
    a.attr0 = (top & 255) | (twice ? 0x4700 : 0x4500);
    a.attr1 = ((cx - width / 2) & 511) | (matrix << 9) | (code << 14);
    a.attr2 = tile | (portals::actorBase << 12) | 0x400;
    return true;
}

#ifdef TURN_CROWD
GBA_COLD_CODE
#elif defined(SYS_GBA) && defined(SHOP_CARTRIDGE) && defined(SHOP_TEAM)
// The folded camera supplies room banks and counter edges directly.
// Keep portal traversal out of the actor code copied during play.
__attribute__((section(".iwram1.inspect"),target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#else
__attribute__((always_inline)) inline
#endif
void preparePaths(const ObjFrame& out) {
    if constexpr (!portals::compact) {
        // Intersect the active cuts once per route, outside the pixel tests.
        for (auto& pair : scratch.paths) pair[0].end = pair[1].end = 0;
        for (int i = 0; i < portals::routeCount; ++i) {
            const auto& route = portals::routes[i];
            if (route.root != out.root || (!portals::pageTiles && route.depth > 1)) continue;
            int begin = 0, end = 160;
            for (int k = 0; k < min(2, route.depth); ++k) {
                const auto& entry = out.entrances[route.path[k]];
                begin = max(begin, entry.first);
                end = min(end, entry.end);
            }
            if (begin >= end) continue;
            auto& pair = scratch.paths[route.destination];
            pair[pair[0].end != 0] = {uint8_t(begin), uint8_t(end), uint8_t(i)};
        }
    }
}
} // namespace

#if defined(SYS_GBA) && (defined(SHOP_TEAM) || defined(SHOP_LONGPLAY))
__attribute__((target("thumb")))
#endif
GBA_OPTIMIZE("Os")
void emitActors(const bsp::MapData& map, const Camera& camera, const Mobj (&mobjs)[MaxMobjs],
                const RenderFrame& bg, const LightingFrame& light, const MapDepthFrame& depth,
                ObjFrame& out, SpriteDiagnostics& diag, bool shadows, const SpritePlan& plan) {
#if defined(TURN_CROWD) || defined(SHOP_LONGPLAY)
    // Longplay only draws the folded foreground, which uses floorContacts.
    shadows = false;
#endif
    ::new (&scratch) workspace::Actors;
    diag = {};
#ifdef SHOP_TEAM
    auto& guards=out.portal.guards;
    for (unsigned slot=0;slot<GuardStream::slots;++slot)
        guards.source[slot]=plan.counterEdges ? nullptr :
            generated::assets::objTiles+slot*GuardStream::halfwords;
#endif
    const int walls = out.entryCount - out.actorCount;
    for (int i = 0; i < walls; ++i) {
        const auto& a = out.oam[i + out.actorCount];
        scratch.walls[i] = {a.attr0, a.attr1, a.attr2};
    }
    // Charge the overlay before admission. Only the actual wall and actor
    // entries are published here. The platform supplies the overlay later.
    const int reserved = min(plan.overlayEntries, MaxObjEntries - walls);
    out.entryCount = walls + reserved;
    out.actorCount = out.fragmentWords = 0;
    // The folded HUD already gives us three constant-cost bands.
    // Reserve an entry per contact and at least one 8px tile of
    // headroom, doubling that allowance over the feet and labels.
    const auto base=uint16_t(out.wallCycles+plan.overlayCycles);
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
    const bool contacts=plan.contacts && plan.counterEdges;
    if (plan.counterEdges) {
        const int margin=contacts ? 8 : 0;
        if (contacts) out.entryCount+=5;
        scratch.runs[0]={0,uint16_t(base+2*margin)};
        scratch.runs[1]={HudStart,uint16_t(base+margin-EdgeAllowance)};
        scratch.runs[2]={HudEnd,uint16_t(base+2*margin)};
        scratch.runs[3]={160,0};
        scratch.count=3;
    } else
#endif
    {
        scratch.runs[0]={0,base};
        scratch.runs[1]={160,0};
        scratch.count=1;
    }
    const Geometry g{map, camera, bg, light, depth, out};
#ifdef TURN_CROWD
    bool pathsReady = false;
    uint32_t pending = 0;
#elif !defined(SHOP_LONGPLAY)
    // The folded camera already mapped every actor to the root sector.
#ifdef SHOP_TEAM
    if (!plan.counterEdges || !plan.roomBanks)
#endif
        preparePaths(out);
#endif
    // Parallel upright planes never cross. Their order on every ray is
    // increasing Z, including when pitched.
    int n = 0;
    for (int i = 0; i < MaxMobjs; ++i) {
        auto& m = mobjs[i];
        if (!m.active) continue;
        ++diag.activeMobjs;
        if (m.sector < out.root || m.sector >= map.sectors.count ||
            m.type >= map.thingTypes.count || m.state >= map.spriteStates.count ||
            m.z <= camera.z
#ifdef SHOP_LONGPLAY
            || m.sector!=out.root
#elif !defined(TURN_CROWD)
            || !g.reachable(m.sector)
#endif
        ) continue;
#ifdef TURN_CROWD
        // Build the graph cuts only if another sector actually contributes.
        if (!portals::compact && !pathsReady && m.sector != out.root) {
            preparePaths(out);
            pathsReady = true;
        }
        if (!g.reachable(m.sector)) continue;
        pending |= 1u << i;
        scratch.ids[n++] = i; // Ranked below, Z order restored after admission.
#else
        int j = n++;
        while (j && mobjs[scratch.ids[j - 1]].z > m.z) {
            scratch.ids[j] = scratch.ids[j - 1];
            --j;
        }
        scratch.ids[j] = i;
#endif
    }
    int priority = 0;
    auto promote = [&](MobjId id) __attribute__((always_inline)) {
        if (id == InvalidMobjId) return;
        for (int i = priority; i < n; ++i) {
            if (scratch.ids[i] != id) continue;
            for (; i > priority; --i) scratch.ids[i] = scratch.ids[i-1];
            scratch.ids[priority++] = id;
            break;
        }
    };
#ifdef TURN_CROWD
    CrowdHistory transient{};
    auto& history = plan.history ? *plan.history : transient;
    if (history.root != out.root || plan.turning) history = {};
    const auto incumbents = history.admitted;
    // A budget rejection must clear for two passes before re-entry.
    // This never keeps stale pixels or overrides a hardware limit.
    const uint32_t waiting = history.denied | history.previousDenied;
    history.previousDenied = history.denied;
    history.denied = 0;
    history.root = out.root;
    history.admitted = 0;
    // Stable enemy-first admission by ground distance. Q5 gives
    // sub-tile resolution and keeps both squared terms in 31 bits.
    unsigned rank[MaxMobjs];
    MobjId nearest = InvalidMobjId;
    unsigned closest = ~0u;
    for (int i = 0; i < n; ++i) {
        const auto id = scratch.ids[i];
        const auto& m = mobjs[id];
        const int dx = min(32767, __builtin_abs(m.x.raw() - camera.x.raw()) >> 3);
        const int dz = min(32767, (m.z.raw() - camera.z.raw()) >> 3);
        const unsigned distance = dx * dx + dz * dz;
        const bool enemy = map.thingTypes[m.type].kind == bsp::ThingKind::Enemy;
        if (enemy && distance < closest) {
            nearest = id;
            closest = distance;
        }
        // The nearest enemy always wins. For other tight races give
        // visible actors an eighth of their squared distance in credit.
        const unsigned margin = incumbents & (1u << id) ? distance >> 3 : 0;
        rank[id] = (enemy ? 0 : 1u << 31) | (distance - margin);
        int j = i;
        while (j && rank[scratch.ids[j-1]] > rank[id]) {
            scratch.ids[j] = scratch.ids[j-1];
            --j;
        }
        scratch.ids[j] = id;
    }
    // Budget setup plus one unit per affine box. Props pay for their
    // projected height too, leaving time for combat and background work.
    // Reserve the worst shared scanline before doing any masking work.
    int budget = plan.workBudget;
    int line = ObjScanlineCycles - out.wallCycles - plan.overlayCycles;
#endif
    promote(plan.subject);
#ifdef SHOP_TEAM
    // Admit both Armature drawings before guards. Only the latter can
    // fall back to screen-space tiles. Restore depth order as usual.
    if (plan.counterEdges) promote(KaneSlot);
#endif
    promote(plan.focus);
#ifdef TURN_CROWD
    promote(nearest);
    priority = n; // Restore Z order below. Equal planes keep admission order.
#endif
    for (int i = 0; i < n; ++i) {
#ifdef TURN_CROWD
        // Each yaw frame stamps one live source into the cached view.
        if (!budget || line < 16 || (plan.turning && diag.admittedObjects)) break;
        const uint32_t bit = 1u << scratch.ids[i];
        pending &= ~bit;
#endif
        Candidate c;
        const bool subject=scratch.ids[i]==plan.subject;
        int widthLimit=0;
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#ifdef SHOP_TEAM
        const bool ally=plan.counterEdges && scratch.ids[i]==KaneSlot;
#else
        constexpr bool ally=false;
#endif
        // Minimum inverse scale per source column in Q8. A live guard
        // gets 64 pixels, a runner 128. Fallen guards can span the screen.
        if (plan.counterEdges) {
            widthLimit=subject || ally ? 2 : 4;
#if defined(SHOP_TEAM) || defined(SHOP_LONGPLAY)
            if (plan.guardBodies&(1u<<scratch.ids[i])) widthLimit=0;
#endif
        }
#endif
        if (!project(map, camera, mobjs[scratch.ids[i]], c,
                     subject ? plan.subjectLiftQ8 : 0, widthLimit, plan, scratch.ids[i])) continue;
#if defined(STAGE_CAMERA) && defined(SHOP_ELBOW)
        if (subject && plan.counterEdges) {
            const auto& patch=*c.patch;
            const int y=c.cy+((patch.pivotY-patch.size/2)*256+c.transform.pd/2)/c.transform.pd;
            turns::elbow::audit::subject={c.cx,y,c.transform.pb,true};
        }
#endif
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
        if (plan.roomBanks) c.bank=plan.roomBanks[scratch.ids[i]];
#endif
#ifdef SHOP_VISIBILITY_TRACE
        auto& trace=visibility::slots[scratch.ids[i]];
        trace.actor="occluded";
        trace.left=c.left; trace.top=c.top;
        trace.right=c.right; trace.bottom=c.bottom;
#endif
        ++diag.visibleObjects;
#ifdef TURN_CROWD
        const int nx = ((c.right - 1 - c.cx + 32) >> 6) - ((c.left - c.cx + 32) >> 6) + 1;
        const int ny = ((c.bottom - 1 - c.cy + 32) >> 6) - ((c.top - c.cy + 32) >> 6) + 1;
        const int size = c.patch->size;
        const int extent = max(max(c.cx - c.left, c.right - c.cx), max(c.cy - c.top, c.bottom - c.cy));
        const auto slot = scratch.ids[i];
        const bool prop = rank[slot] >> 31;
        const int setup = 1 + (prop ? (c.bottom - c.top) / 12 : 0);
        const int cost = extent <= size ? 1 + setup : nx * ny + setup;
        const bool plain = extent <= size / 2 && c.transform.pa == 256 &&
                           c.transform.pd == 256 && !c.transform.pb;
        const int box = extent > size ? 64 : extent <= size / 2 ? size : 2 * size;
        const int cycles = nx * objCycles(box, !plain);
        if ((cost > budget && diag.admittedObjects) || cycles > line) {
            history.denied |= bit;
            // Do not let a smaller prop displace a higher ranked enemy.
            if (!prop) break;
            continue;
        }
        if ((waiting & bit) && diag.admittedObjects && slot != nearest &&
            slot != plan.subject && slot != plan.focus) continue;
#endif
        bool masked = false;
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
        if (plan.counterEdges && !ally && scratch.ids[i]!=plan.subject &&
            !cutGuard(c,out,plan.counterEdges[scratch.ids[i]],masked)) continue;
#endif
#ifndef SHOP_LONGPLAY
#ifdef SHOP_GAME
        if (!plan.foreground)
#endif
            if (!classify(g, c, masked)) continue;
#endif
#ifdef SHOP_VISIBILITY_TRACE
        trace.actor="empty";
        trace.masked=masked;
#endif
        Writer w{out, c.bank};
#ifdef SHOP_TEAM
        // Limit extra raster work to drawings smaller than a 48x48 cell.
        if (contacts && !ally && !subject && (c.right-c.left)*(c.bottom-c.top)<48*48)
            w.contactRoom=2*32+8;
#endif
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
        if (plan.doubleContacts) w.rowMask=~1;
#endif
        auto first = out.actorCount, matrices = out.matrixCount;
        auto words = out.fragmentWords;
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
        auto result =
#ifdef SHOP_TEAM
                      ally ? emitKane(w,c,plan) :
#endif
                      subject && plan.counterEdges && !masked ? emitRunner(w,c,plan) :
                      emit(w,c,masked,plan.counterEdges);
#else
        auto result = emit(w,c,masked,false);
#endif
#ifdef SHOP_FOLDED
        // At a jamb, three wall strips plus a close runner can leave fewer
        // cycles than a double-size guard box. Charge only occupied 8px
        // screen tiles, retaining the original projection and visibility.
        if (result == Result::Line && scratch.ids[i] != plan.subject
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
            && !(plan.counterEdges && c.right-c.left>64)
#endif
#ifdef SHOP_TEAM
            && !ally
#endif
        ) {
            w.rollback(first);
            out.matrixCount = matrices;
            out.fragmentWords = words;
            if (!masked) {
                for (int j=c.top; j<c.bottom; ++j) {
                    scratch.rows[j] = {uint8_t(c.left),uint8_t(c.right)};
                    scratch.visible[c.v(j)] = c.patch->rows[c.v(j)];
                }
            }
            result = boundary(w,c,true);
        }
#endif
        if (result != Result::Ok) {
            w.rollback(first);
            out.matrixCount = matrices;
            out.fragmentWords = words;
#ifdef SHOP_VISIBILITY_TRACE
            trace.actor=result==Result::Line ? "row" : result==Result::Tiles ? "tiles" :
                        result==Result::Entries ? "entries" : "matrix";
#endif
            ++diag.droppedObjects;
            if (result == Result::Line) ++diag.lineDrops;
            if (result == Result::Tiles) ++diag.tileDrops;
            if (result == Result::Entries) ++diag.entryDrops;
            if (result == Result::Matrices) ++diag.matrixDrops;
        } else if (out.actorCount != first) {
            // Preserve full width when an edge is hidden by a wall.
            int radius = 0;
            if (shadows) {
                const int pa = __builtin_abs(c.transform.pa);
                radius = min(64, max(2, (fixedRatioQ16((c.patch->right - c.patch->left) * 128, pa) +
                                         32768) >>
                                            16));
            }
#ifdef TURN_CROWD
            // Large pieces are emitted row-major, and blank cells are
            // skipped. Return their unused budget to the next actor.
            if (extent > size) {
                int peak = 0, row = 0;
                for (int k = first; k < out.actorCount; ++k) {
                    if (k == first || out.oam[k].attr0 != out.oam[k-1].attr0) row = 0;
                    peak = max(peak, ++row);
                }
                line -= peak * objCycles(64);
                budget = max(0, budget - (out.actorCount - first + setup));
            } else {
                budget = max(0, budget - cost);
                line -= cycles;
            }
            history.admitted |= bit;
#endif
            // Restore stable depth order by inserting the new block before
            // farther priority actors. Never move interleaved affine words.
            const auto id = scratch.ids[i];
#ifdef SHOP_VISIBILITY_TRACE
            trace.actor="ok";
#endif
#ifdef SHOP_TEAM
            // Commit only after all budget retries. A guard made entirely
            // from fragments has no need for a second copy in its slot.
            if (plan.counterEdges && id<GuardStream::slots && c.source)
                for (int k=first;k<out.actorCount;++k)
                    if ((out.oam[k].attr2&1023u)==id*GuardStream::tiles)
                        guards.source[id]=c.source;
#endif
            int j = diag.admittedObjects++;
            if (priority) {
                while (j) {
                    const auto prev = scratch.admitted[j-1].id;
#ifdef TURN_CROWD
                    if (mobjs[prev].z <= mobjs[id].z)
#else
                    if (mobjs[prev].z < mobjs[id].z || (mobjs[prev].z == mobjs[id].z && prev < id))
#endif
                        break;
                    scratch.admitted[j] = scratch.admitted[j-1];
                    scratch.admitted[j].end += out.actorCount - first;
                    --j;
                }
                const int dest = j ? scratch.admitted[j-1].end : 0;
                if (dest < first) {
                    for (int k = first; k < out.actorCount; ++k) {
                        const auto src = out.oam[k];
                        int to = k;
                        for (; to > dest + k - first; --to) {
                            auto& a = out.oam[to];
                            const auto& b = out.oam[to-1];
                            a.attr0 = b.attr0;
                            a.attr1 = b.attr1;
                            a.attr2 = b.attr2;
                        }
                        auto& a = out.oam[to];
                        a.attr0 = src.attr0;
                        a.attr1 = src.attr1;
                        a.attr2 = src.attr2;
                    }
                }
            }
            const int start = j ? scratch.admitted[j-1].end : 0;
            scratch.admitted[j] = {id, uint8_t(radius), uint8_t(start + out.actorCount - first)};
            diag.maskedObjects += masked;
        }
    }
#ifdef TURN_CROWD
    if (plan.turning) history.denied = 0;
    else history.denied |= pending;
#endif
    if (shadows) {
        Writer w{out, 8};
        for (int i = 0; i < diag.admittedObjects; ++i)
            diag.shadows += shadow(g, mobjs[scratch.admitted[i].id], scratch.admitted[i].radius, w);
    }
    // Geometry is reserved first, but only the nearest surviving object
    // wins OBJ selection. Move attributes alone, never matrix components.
    for (int i = 0; i < walls; ++i) {
        auto& a = out.oam[i + out.actorCount];
        auto& src = scratch.walls[i];
        a.attr0 = src.a;
        a.attr1 = src.b;
        a.attr2 = src.c;
    }
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
    if (contacts) {
        out.entryCount-=5;
        for (int i=0;i<scratch.count;++i) {
            auto& run=scratch.runs[i];
            run.cost-=run.first>=HudStart && run.first<HudEnd ? 8 : 16;
        }
    }
#endif
    out.entryCount -= reserved;
    diag.visiblePrimitives = out.actorCount;
    diag.matrices = out.matrixCount;
    diag.entries = out.entryCount;
    diag.fragmentBytes = out.fragmentWords * 4;
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
    if (plan.counterEdges) return; // Report the final row peak after repairs and contacts.
#endif
    for (int i = 0; i < scratch.count; ++i)
        diag.peakCycles = max(diag.peakCycles, scratch.runs[i].cost);
}

#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
// Called after the actor overlay has been replaced. Charge the complete
// hardware box, including transparent samples on clipped rows.
GBA_COLD_CODE bool chargeContact(int top,int height,int cycles) {
    return charge(top,height,cycles);
}

GBA_COLD_CODE uint32_t admittedActors(const SpriteDiagnostics& diag) {
    static_assert(MaxMobjs<=32);
    uint32_t mask=0;
    for (int i=0;i<diag.admittedObjects;++i) mask|=1u<<scratch.admitted[i].id;
    return mask;
}

// The actor scratch survives until HUD draw. A long horizontal beam can
// use spare cycles after actor admission. charge() split the runs at both
// HUD boundaries before any runner edge fragments borrowed their budget.
#ifdef SYS_GBA
IWRAM_CODE __attribute__((target("thumb"),noinline))
#endif
GBA_OPTIMIZE("Os") void chargeHudEdges(uint8_t* rows, int extraCycles) {
    for (int i=0;i<scratch.count;++i) {
        const int first=scratch.runs[i].first;
        const int borrowed=first>=HudStart && first<HudEnd ? EdgeAllowance : 0;
        const int excess=scratch.runs[i].cost+borrowed+extraCycles-ObjScanlineCycles;
        if (excess<=0) continue;
        for (int y=first;y<scratch.runs[i+1].first;++y)
            rows[y]=(excess+7)/8;
    }
}
// These helpers run only while the runner overlay owns IWRAM.
#if defined(SYS_GBA) && defined(SHOP_CARTRIDGE)
#define EDGE_REPAIR __attribute__((section(".iwram5"),noinline))
#else
#define EDGE_REPAIR GBA_COLD_CODE
#endif
EDGE_REPAIR bool reserveRunnerEdge(ObjFrame& page, int x, int y, unsigned reserved) {
    if (page.entryCount + reserved >= MaxObjEntries ||
        page.fragmentWords + 8u > FragmentWords || !charge(y, 8, objCycles(8, false)))
        return false;
    // The two-byte silhouette rows are now free to hold tile (x,y)
    // positions until the whole block can be inserted in one move.
    static_assert(sizeof(scratch.rows) / sizeof(scratch.rows[0]) >= MaxObjEntries);
    scratch.rows[page.entryCount++] = {uint8_t(x), uint8_t(y)};
    page.fragmentWords += 8;
    return true;
}

EDGE_REPAIR void publishRunnerEdges(ObjFrame& page, SpriteDiagnostics& diag, unsigned runner,
                                      unsigned previous) {
    const unsigned count = page.entryCount - previous;
    // Keep the fragments beside their parent in depth order. Affine
    // coefficients have independent indices and must stay in place.
    const unsigned first = runner + 1;
    for (unsigned i = previous; i > first; --i) {
        auto& dst = page.oam[i - 1 + count];
        const auto& src = page.oam[i - 1];
        dst.attr0 = src.attr0;
        dst.attr1 = src.attr1;
        dst.attr2 = src.attr2;
    }
    const unsigned tile = FirstStreamTile + (page.wallWordCount + page.fragmentWords) / 8 - count;
    for (unsigned i = 0; i < count; ++i) {
        const auto [x,y] = scratch.rows[previous + i];
        auto& dst = page.oam[first + i];
        dst.attr0 = y;
        dst.attr1 = x;
        dst.attr2 = (page.oam[runner].attr2 & ~1023u) | (tile + i);
    }
    page.actorCount += count;
    diag.visiblePrimitives = page.actorCount + diag.shadows;
    diag.entries = page.entryCount;
    diag.fragmentBytes = page.fragmentWords * 4;
}
#undef EDGE_REPAIR
#endif
