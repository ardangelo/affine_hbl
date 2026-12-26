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

GBA_OPTIMIZE("Os") Point constrainBoom(Point p,Point eye) {
    constexpr int margin=48;
    for (const auto& b:partitions) {
        const int near=b.z0-margin, far=b.z1+margin;
        if (p.z<=near && eye.z<=near) break;
        if (p.z>=far && eye.z>=far) continue;
        const int left=b.x0-margin, right=b.x1+margin;
        const int spare=p.x<=left ? left-p.x : p.x>=right ? p.x-right : 0;
        if (p.z<=near || p.z>=far) {
            // Ease the depth out around each corner as the shoulder
            // slides clear, instead of jumping from contact to full boom.
            if (p.z<=near && eye.z>near+2*spare) eye.z=near+2*spare;
            if (p.z>=far && eye.z<far-2*spare) eye.z=far-2*spare;
            const int side=__builtin_abs(eye.z-p.z)/2;
            if (eye.x>p.x+side) eye.x=p.x+side;
            if (eye.x<p.x-side) eye.x=p.x-side;
        }
        if (p.x<=left && eye.x>left) eye.x=left;
        if (p.x>=right && eye.x<right) eye.x=right;
    }
    return eye;
}

GBA_OPTIMIZE("Os") int trace(Contact from,Contact to,Contact& impact,const Contact* targets) {
    Segment ray{from,to};
    if (from.y<=floorY || from.y>=ceilingY) { impact=from; return -1; }
    if (to.y<=floorY) ray.first={from.y-floorY,from.y-to.y};
    if (to.y>=ceilingY) ray.first={ceilingY-from.y,to.y-from.y};
    for (const auto& box:walls) ray.test(box);
    constexpr int first=north-shutter.z+partitions[0].z0;
    if (from.z>=first || to.z>=first) {
        for (const auto& b:partitions) {
            const int z0=north-shutter.z+b.z0;
            if (from.z<z0 && to.z<z0) break;
            const int z1=north-shutter.z+b.z1;
            if (from.z>z1 && to.z>z1) continue;
            ray.test({int16_t(shutterCenter+b.x0),int16_t(shutterCenter+b.x1),
                      int16_t(z0),int16_t(z1),floorY,ceilingY});
        }
    }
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
