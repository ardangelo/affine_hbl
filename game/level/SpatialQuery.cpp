#include "SpatialQuery.hpp"
#include "game/level/Level.hpp"
#include "game/shop/Grade.hpp"
#include "game/shop/Folded.hpp"
#include <initializer_list>
#include "math/division.hpp"

namespace spatial {
namespace {
constexpr auto& map = level::runtime;
constexpr int min(int a, int b) { return a < b ? a : b; }
constexpr int max(int a, int b) { return a > b ? a : b; }

// Omit vertical edges. The adjacent spans already encode every riser.
struct Edge {
    bsp::Vertex a, b;
    bool floor;
};
#ifdef SHOP_ELBOW
constexpr auto finalAisle = level::openings[1].next;
constexpr unsigned extraTreads = [] {
    unsigned n = 0;
    for (auto& g : level::cameraPath::grades) n += g.steps;
    return n;
}();
#else
constexpr unsigned extraTreads = 0;
#endif
struct Index {
    Bounds rooms[profile::rooms]{};
    Edge edges[map.linedefs.count + extraTreads]{};
    unsigned offset[profile::rooms + 1]{};
    constexpr Index() {
        unsigned n = 0;
        for (unsigned i = 0; i < profile::rooms; ++i) {
            const auto& s = map.sectors[i];
            const auto& l = map.layers[map.layerStacks[s.stackOffset]];
            auto& r = rooms[i];
            r = {l.xOffset, l.xOffset + l.xWidth, 262144, -262144};
            for (int j = 0; j < s.polygonCount; ++j) {
                const auto& line = map.linedefs[map.sectorBoundaryLinedefs[s.polygonOffset + j]];
                auto a = map.vertices[line.v0], b = map.vertices[line.v1];
                if (a.z == b.z) continue;
                r.start = min(r.start, min(a.z,b.z));
                r.end = max(r.end, max(a.z,b.z));
#ifdef SHOP_ELBOW
                // Expand stair noses at compile time. Segment tests see
                // the actual horizontal treads, including both half treads.
                if (i == finalAisle && a.z < b.z) {
                    for (const auto& g : level::cameraPath::grades) {
                        if (!g.steps || g.z0 != a.z) continue;
                        for (int z = g.z0 + 128; z < g.z1; z += 256) {
                            edges[n++] = {a,{a.y,z},true};
                            a = {turns::elbow::groundAt(z),z};
                        }
                        break;
                    }
                }
#endif
                edges[n++] = a.z < b.z ? Edge{a,b,true} : Edge{b,a,false};
            }
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
            if (i==finalAisle) {
                r.start=turns::elbow::rearEdge;
                r.end=turns::elbow::exitEdge;
                r.left=turns::elbow::leftEdge;
                r.right=turns::elbow::rightEdge;
            }
#endif
            offset[i+1] = n;
        }
    }
};
constexpr Index index{};

// BSP edge deltas fit signed 16 bits. Round into the room's solid
// clearance constraint (ceil for support, floor for headroom).
int height(const Edge& e, int z) {
    if (e.a.y == e.b.y || z == e.a.z) return e.a.y;
    if (z == e.b.z) return e.b.y;
    int span = e.b.z - e.a.z;
    int n = (e.b.y - e.a.y) * (z - e.a.z);
    if (e.floor && n > 0) n += span - 1;
    if (!e.floor && n < 0) n -= span - 1;
    return e.a.y + sdiv(n, span);
}

bsp::SectorId neighbor(const bsp::Opening& gate, bsp::SectorId id, bool forward) {
    auto front = map.linedefs[gate.linedef].frontSector;
    if (forward && front == id) return gate.next;
    if (!forward && gate.next == id) return front;
    return bsp::InvalidId;
}

bool resolve(Point& p, Body body, bool grounded) {
    if (p.sector >= profile::rooms || body.radius <= 0 || body.height <= 0) return false;
    int first = p.z - body.radius, last = p.z + body.radius;
    if (first > index.rooms[p.sector].end || last < index.rooms[p.sector].start) return false;
    int low = grounded ? p.y - body.drop : p.y;
    int high = grounded ? p.y + body.step : p.y;
    int support = -262144;
    auto visit = [&](bsp::SectorId id) {
        const auto& r = index.rooms[id];
        if (p.x - body.radius < r.left || p.x + body.radius > r.right) return false;
        int lo = max(first,r.start), hi = min(last,r.end);
#ifdef SHOP_ELBOW
        // Follow the foot planted at the body center on the graded
        // aisle. The full body still has to clear both sides of a gate.
        if (id == finalAisle) lo = hi = max(r.start, min(r.end,p.z));
#endif
        auto h = sample(id, lo, hi);
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
        if (id==finalAisle) {
            h.floor=turns::elbow::groundAt(p.x,p.z);
            h.ceiling=turns::elbow::highRoof;
        }
#endif
        support = max(support,h.floor);
        high = min(high,h.ceiling - body.height);
        return max(low,support) <= high;
    };
    const auto origin = p.sector;
    if (!visit(origin)) return false;
    for (int dir = 0; dir < 2; ++dir) {
        auto id = origin;
        while (dir ? last > index.rooms[id].end : first < index.rooms[id].start) {
            bsp::SectorId next = bsp::InvalidId;
            for (const auto& g : map.openings) {
                auto candidate = neighbor(g,id,dir);
                if (candidate == bsp::InvalidId || p.x - body.radius < g.left ||
                    p.x + body.radius > g.right || max(max(low,support),g.bottom) >
                    min(high,g.top - body.height)) continue;
                next = candidate;
                support = max(support,g.bottom);
                high = min(high,g.top - body.height);
                if (dir ? p.z >= g.z : p.z < g.z) p.sector = next;
                break;
            }
            if (next == bsp::InvalidId || !visit(next)) return false;
            id = next;
        }
    }
    if (grounded) {
        if (support < low) return false;
        p.y = support;
    }
    return true;
}

// Compare a linear coordinate at offset t against a plane. Use the
// engine wide multiply for long traces across several rooms.
int compare(int a, int b, int t, int span, int plane) {
    if (min(a,b) > plane) return 1;
    if (max(a,b) < plane) return -1;
    auto lhs = multiplyWide(b-a,t), rhs = multiplyWide(plane-a,span);
    return (lhs > rhs) - (lhs < rhs);
}

bool trace(Point a, Point b) {
    auto id = a.sector;
    const int span = b.z - a.z;
    if (a.z < bounds(id).start || a.z > bounds(id).end) return false;
    for (;;) {
        const auto& r = bounds(id);
        for (int z : {max(a.z,r.start), min(b.z,r.end)}) {
            if (compare(a.x,b.x,z-a.z,span,r.left) <= 0 ||
                compare(a.x,b.x,z-a.z,span,r.right) >= 0) return false;
        }
        // Two linear functions can only change order between their
        // overlapping endpoints. Check whichever segment owns each end.
        for (unsigned i = index.offset[id]; i < index.offset[id+1]; ++i) {
            const auto& e = index.edges[i];
            if (e.b.z < a.z || e.a.z > b.z) continue;
            auto clear = [&](int side) { return e.floor ? side > 0 : side < 0; };
            auto at = [&](bsp::Vertex v) {
                return clear(compare(a.y,b.y,v.z-a.z,span,v.y));
            };
            auto inside = [&](Point p) {
                return clear(-compare(e.a.y,e.b.y,p.z-e.a.z,e.b.z-e.a.z,p.y));
            };
            if (!(e.a.z >= a.z ? at(e.a) : inside(a)) ||
                !(e.b.z <= b.z ? at(e.b) : inside(b))) return false;
        }
        if (id == b.sector) return b.z <= r.end;
        if (b.z < r.end) return false;
        bool crossed = false;
        for (const auto& g : map.openings) {
            if (neighbor(g,id,true) == bsp::InvalidId) continue;
            int t = g.z - a.z;
            if (compare(a.x,b.x,t,span,g.left) < 0 || compare(a.x,b.x,t,span,g.right) >= 0 ||
                compare(a.y,b.y,t,span,g.bottom) < 0 || compare(a.y,b.y,t,span,g.top) > 0)
                continue;
            id = g.next;
            crossed = true;
            break;
        }
        if (!crossed) return false;
    }
}
} // namespace

const Bounds& bounds(bsp::SectorId id) { return index.rooms[id]; }

Clearance sample(bsp::SectorId id, int start, int end) {
    if (id >= profile::rooms || start > end || start < bounds(id).start || end > bounds(id).end)
        return {262144,-262144};
#ifdef SHOP_ELBOW
    // Support follows the highest tread covered by the interval.
    if (id == finalAisle) return {turns::elbow::groundAt(end), profile::lastTop};
#endif
    Clearance h{-262144,262144};
    for (unsigned i = index.offset[id]; i < index.offset[id+1]; ++i) {
        const auto& e = index.edges[i];
        int lo = max(start,e.a.z), hi = min(end,e.b.z);
        if (lo > hi || (lo == hi && start != end)) continue;
        int y = height(e, (e.b.y > e.a.y) == e.floor ? hi : lo);
        if (e.floor) h.floor = max(h.floor,y);
        else h.ceiling = min(h.ceiling,y);
    }
    return h;
}

bool fits(Point p, Body body) { return resolve(p,body,false); }

bool step(Point& p, Body body, int dx, int dz) {
    if (__builtin_abs(dx) > body.radius || __builtin_abs(dz) > body.radius) return false;
    Point next{p.x+dx,p.y,p.z+dz,p.sector};
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
    namespace hall=turns::elbow;
    if (p.sector==finalAisle) {
        // One continuous chart has no BSP lintel between adjacent treads.
        // Check both head positions against its common roof.
        if (body.height<=0 || body.radius<=0 || next.x-body.radius<hall::leftEdge ||
            next.x+body.radius>hall::rightEdge || next.z-body.radius<hall::rearEdge ||
            next.z+body.radius>hall::exitEdge) return false;
        next.y=hall::groundAt(next.x,next.z);
        if (__builtin_abs(next.y-p.y)>hall::treadRise ||
            max(p.y,next.y)+body.height>hall::highRoof) return false;
        p=next;
        return true;
    }
#endif
    if (!resolve(next,body,true)) return false;
    // A rise must also fit under the old lintel. For a drop, clear the
    // destination ceiling before lowering the trailing foot.
    if (next.y > p.y && !fits({p.x,next.y,p.z,p.sector},body)) return false;
    if (next.y < p.y && !fits({next.x,p.y,next.z,next.sector},body)) return false;
    p = next;
    return true;
}

#ifdef SHOP_GAME
bool previewStep(Point& p, Body body, int dx, int dz, uint16_t rooms) {
    if constexpr (!profile::forks) return step(p,body,dx,dz);
    // Stacked passages share X, but a grounded runner cannot climb to
    // the upper doorway. Use a short ramp in the common room.
    // Use the same clearance checks on the way up and on the return.
    const auto& r = bounds(p.sector);
    const int z = p.z+dz;
    if (z <= r.start || z >= r.end) return step(p,body,dx,dz);
    const auto h = sample(p.sector,max(z-body.radius,r.start),min(z+body.radius,r.end));
    for (const auto& g : map.openings) {
        const auto front = map.linedefs[g.linedef].frontSector;
        if ((front!=p.sector && g.next!=p.sector) || g.bottom<=h.floor ||
            !(rooms & (1u<<front)) || !(rooms & (1u<<g.next))) continue;
        const int distance = max(0,__builtin_abs(g.z-z)-body.radius);
        if (distance>=approach) continue;
        int lift = (g.bottom-h.floor)*(approach-distance)/approach;
        Point next{p.x+dx,h.floor+lift,z,p.sector};
        if (!fits(next,body)) return false;
        p = next;
        return true;
    }
    return step(p,body,dx,dz);
}
#endif

bool clearSegment(Point a, Point b) {
    if (a.sector >= profile::rooms || b.sector >= profile::rooms) return false;
    if (a.z == b.z) {
        if (a.sector != b.sector) return false;
        const auto& r = bounds(a.sector);
        if (a.z < r.start || a.z > r.end) return false;
        auto h = sample(a.sector,a.z,a.z);
        return min(a.x,b.x) > r.left && max(a.x,b.x) < r.right &&
               min(a.y,b.y) > h.floor && max(a.y,b.y) < h.ceiling;
    }
    return a.z < b.z ? trace(a,b) : trace(b,a);
}
} // namespace spatial
