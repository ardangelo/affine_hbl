#include "Folded.hpp"
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#include "math/division.hpp"
#include "system/Optimize.hpp"

namespace turns::elbow {
namespace {
// Fractions stay exact until feedback needs a position. The compiled
// shop and actor samples fit a signed halfword on each axis.
static_assert(east+half<32768 && stockEnd-southWall<32768 && ceilingY-floorY<32768);
struct Fraction {
    int n,d;
    bool before(Fraction other) const { return n*other.d<other.n*d; }
};

struct Segment {
    Contact a,b;
    Fraction first{2,1};

    static bool clip(int a,int b,int lo,int hi,Fraction& entry,Fraction& exit) {
        if (a==b) return a>=lo && a<=hi;
        const int d=__builtin_abs(b-a);
        const Fraction near{b>a ? lo-a : a-hi,d}, far{b>a ? hi-a : a-lo,d};
        if (entry.before(near)) entry=near;
        if (far.before(exit)) exit=far;
        return !exit.before(entry);
    }

    GBA_OPTIMIZE("Os") void test(const Box& box) {
        if ((a.x<box.x0 && b.x<box.x0) || (a.x>box.x1 && b.x>box.x1) ||
            (a.z<box.z0 && b.z<box.z0) || (a.z>box.z1 && b.z>box.z1) ||
            (a.y>box.y1 && b.y>box.y1)) return;
        Fraction enter{0,1}, leave{1,1};
        if (clip(a.x,b.x,box.x0,box.x1,enter,leave) &&
            clip(a.z,b.z,box.z0,box.z1,enter,leave) &&
            clip(a.y,b.y,box.y0,box.y1,enter,leave) && enter.before(first))
            first=enter;
    }
};
}

GBA_OPTIMIZE("Os") int trace(Contact from,Contact to,Contact& impact,const Contact* targets) {
    Segment ray{from,to};
    if (from.y<=floorY || from.y>=ceilingY) { impact=from; return -1; }
    if (to.y<=floorY) ray.first={from.y-floorY,from.y-to.y};
    if (to.y>=ceilingY) ray.first={ceilingY-from.y,to.y-from.y};
    for (const auto& box:walls) ray.test(box);
    if (from.y<=railY || to.y<=railY)
        for (const auto& box:counters) ray.test(box);
    int hit=-1;
    if (targets) for (int i=0;i<3;++i) {
        auto target=targets[i];
        if (!(target.x || target.y || target.z)) continue;
        // The base follows the actor over a rail and drops with a duck.
        // The room's floor clips any submerged part of a crouched body.
        const auto previous=ray.first;
        const int16_t x=target.x, z=target.z;
        auto body=[&](int radius,int lower,int upper) {
            ray.test({int16_t(x-radius),int16_t(x+radius),int16_t(z-radius),int16_t(z+radius),
                      int16_t(target.y+lower),int16_t(target.y+upper)});
        };
        body(94,0,442);
        body(123,442,816);
        body(72,816,970);
        if (ray.first.before(previous)) hit=i;
    }
    const auto t=ray.first;
    if (t.n>t.d) { impact=to; return -2; }
    auto at=[&](int a,int b) { return a+sdiv((b-a)*t.n,t.d); };
    impact={at(from.x,to.x),at(from.y,to.y),at(from.z,to.z)};
    return hit;
}

bool blocked(Contact from,Contact to,Contact& impact) {
    return trace(from,to,impact,nullptr)==-1;
}
}
#endif
