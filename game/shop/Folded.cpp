#include "Folded.hpp"
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#include "math/division.hpp"
#include "system/Optimize.hpp"

#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
#define QUERY_CODE __attribute__((section(".iwram"),long_call,noinline))
#else
#define QUERY_CODE
#endif

namespace turns::elbow {
namespace {
// Store the same extents in the shooting chart at compile time.
constexpr int count=sizeof(panels())/sizeof(*panels());
constexpr int dz=north-shutter.z;
struct Volumes {
    Box boxes[count+39]{};
    constexpr Volumes() {
        for (int i=0;i<count;++i) {
            const auto& p=panels()[i];
            boxes[i]={int16_t(p.x0+shutterCenter),int16_t(p.x1+shutterCenter),
                      int16_t(p.z0+dz),int16_t(p.z1+dz),floorY,
                      int16_t(lowPanel(i) ? lid(i) : highRoof)};
        }
        constexpr int a=leftEdge+shutterCenter,b=rightEdge+shutterCenter;
        constexpr int c=rearEdge+dz,d=exitEdge+dz;
        boxes[count]={a,a,c,d,floorY,highRoof};
        boxes[count+1]={b,b,c,d,floorY,highRoof};
        boxes[count+2]={a,b,c,c,floorY,highRoof};
        boxes[count+3]={a,b,d,d,floorY,highRoof};
        for (int i=0;i<5;++i) {
            int z=stairStart+treadRun/2+i*treadRun;
            boxes[count+4+i]={a,b,int16_t(z+dz),d,
                              floorY,int16_t(groundAt(z))};
        }
        // The three outer flights occupy disjoint strips. A shot
        // from the lower landing can hit any one of their risers.
        auto edge=[](int x) { return int16_t(x+shutterCenter); };
        auto depth=[](int z) { return int16_t(z+dz); };
        for (int i=0;i<15;++i) {
            const int run=96+i*treadRun;
            const auto top=int16_t(lidY+(i+1)*treadRise);
            boxes[count+9+i]={edge(northAt(64)),edge(northAt(60)),c,
                              depth(eastAt(23)+320-run),floorY,top};
            if (i<5)
                boxes[count+24+i]={edge(northAt(60)),edge(northAt(53)-run),
                    depth(eastAt(27)),depth(eastAt(36)),floorY,int16_t(floorY+(i+1)*treadRise)};
            if (i<10)
                boxes[count+29+i]={a,edge(northAt(88)-run),depth(p10),d,floorY,top};
        }
    }
};
constexpr Volumes volumes{};
struct Fraction {
    int n,d;
    bool before(Fraction other) const { return n*other.d<other.n*d; }
};

struct Segment {
    Contact a,b;
    Fraction first{2,1};

#if defined(SHOP_TEAM) || defined(SHOP_LONGPLAY)
    // An entire pellet fan crosses this slab test in a single update.
    // Keep the running interval in registers across all three axes.
    __attribute__((always_inline))
#endif
    static bool clip(int a,int b,int lo,int hi,Fraction& entry,Fraction& exit) {
        if (a==b) return a>=lo && a<=hi;
        const int d=__builtin_abs(b-a);
        const Fraction near{b>a ? lo-a : a-hi,d}, far{b>a ? hi-a : a-lo,d};
        if (entry.before(near)) entry=near;
        if (far.before(exit)) exit=far;
        return !exit.before(entry);
    }

    // Keep each slab test behind a complete call boundary. On ARM7
    // GCC otherwise reuses registers across successive shop boxes.
#ifdef SYS_GBA
    __attribute__((noipa))
#endif
    QUERY_CODE GBA_OPTIMIZE("Os") void test(const Box& box) {
        if ((a.x<box.x0 && b.x<box.x0) || (a.x>box.x1 && b.x>box.x1) ||
            (a.z<box.z0 && b.z<box.z0) || (a.z>box.z1 && b.z>box.z1) ||
            (a.y>box.y1 && b.y>box.y1)
#ifdef SHOP_TEAM
            || (a.y<box.y0 && b.y<box.y0)
#endif
            ) return;
        Fraction enter{0,1}, leave{1,1};
        if (clip(a.x,b.x,box.x0,box.x1,enter,leave) &&
            clip(a.z,b.z,box.z0,box.z1,enter,leave) &&
            clip(a.y,b.y,box.y0,box.y1,enter,leave) && enter.before(first))
            first=enter;
    }

    QUERY_CODE GBA_OPTIMIZE("Os") void partitions() {
        const int lo=(a.z<b.z ? a.z : b.z)-dz,hi=a.z+b.z-lo-2*dz;
        const int end=regionEnd(hi);
        // Most boxes in a long shot's Z region lie across an aisle.
        // Reject these before spilling the segment for a full slab test.
        const int left=a.x<b.x ? a.x : b.x, right=a.x+b.x-left;
        const int low=a.y<b.y ? a.y : b.y;
        for (int i=regionStart(lo);i<end;++i) {
            const auto& box=volumes.boxes[i];
            if (left>box.x1 || right<box.x0 || low>box.y1 ||
                lo+dz>box.z1 || hi+dz<box.z0) continue;
            test(box);
        }
        if (end<count && lo<eastAt(36))
            for (int i=69;i<80;++i) test(volumes.boxes[i]);
        const int n=(lo<eastAt(36) || hi>eastAt(85)) &&
            (a.x<p08+shutterCenter || b.x<p08+shutterCenter) ? count+39 :
            a.y>lidY && b.y>lidY ? count+4 : count+9;
        for (int i=count;i<n;++i) test(volumes.boxes[i]);
    }
};
}

QUERY_CODE GBA_OPTIMIZE("Os") bool inLane(int,int x,int z,int r) {
    if (x<lowerX(z-r)+r || x>upperX(z-r)-r || z<rearEdge+r || z>exitEdge-r) return false;
    const auto& bin=strip(z);
    for (int j=0;j<bin.n;++j) {
        const auto& b=panels()[bin.ids[j]];
        if (z+r>b.z0 && z-r<b.z1 && x+r>b.x0 && x-r<b.x1) return false;
    }
    return true;
}

// Clip a shoulder segment against expanded solids, including both jambs.
// The drawing eye may extend behind a wall, the physical camera cannot.
QUERY_CODE GBA_OPTIMIZE("Os") Point constrainBoom(Point p,Point eye,int,int sightY,int) {
    Fraction stop{1,1};
    constexpr int r=panelInset;
    const int lo=(p.z<eye.z ? p.z : eye.z)-r,hi=p.z+eye.z-lo;
    const int x0=(p.x<eye.x ? p.x : eye.x)-r+shutterCenter;
    const int x1=p.x+eye.x-x0+2*shutterCenter;
    const int last=hi<p09 ? (hi<eastAt(62) ? 32 : 34) : 69;
    const int tail=lo<eastAt(36) && x0<shutterCenter+p08 ? 69 :
                   hi>eastAt(85) && x0<shutterCenter+northAt(56) ? 80 : count;
    const int n=hi<stairStart || sightY>lidY+r ? count+4 : count+9;
    for (int i=hi<eastAt(27) ? 69 : regionStart(lo);i<n;++i) {
        if (i==last) i=tail;
        const auto& b=volumes.boxes[i];
        if (sightY>b.y1+r || lo+dz>b.z1 || hi+dz<b.z0 || x1<b.x0 || x0>b.x1) continue;
        Fraction enter{0,1}, leave=stop;
        if (Segment::clip(p.x,eye.x,b.x0-shutterCenter-r,b.x1-shutterCenter+r,enter,leave) &&
            Segment::clip(p.z,eye.z,b.z0-dz-r,b.z1-dz+r,enter,leave)) stop=enter;
    }
    if (stop.n==stop.d) return eye;
    return {p.x+sdiv((eye.x-p.x)*stop.n,stop.d),p.z+sdiv((eye.z-p.z)*stop.n,stop.d)};
}

// A windup may trace four samples per body. Stop at the first
// obstruction and skip every low volume for a standing sightline.
// Ballistic traces below still need the closest contact.
QUERY_CODE GBA_OPTIMIZE("Os") bool screened(Contact from,Contact to) {
    Segment ray{from,to};
    const int x0=from.x<to.x ? from.x : to.x, x1=from.x+to.x-x0;
    const int z0=from.z<to.z ? from.z : to.z, z1=from.z+to.z-z0;
    const bool outer=(x0<shutterCenter+p08 && z0-dz<eastAt(36)) ||
                   (x0<shutterCenter+northAt(56) && z1-dz>eastAt(85));
    const int last=outer ? count :
        from.y>lid(54) && to.y>lid(54) && z1-dz>=eastAt(62) ? 54 : regionEnd(z1-dz);
    const bool standing=from.y>lidY && to.y>lidY;
    const bool interior=z0>rearEdge+dz && z1<exitEdge+dz &&
        x0>leftEdge+shutterCenter && x1<rightEdge+shutterCenter;
    const int end=outer ? count+39 : standing || z1<stairStart+dz ? (interior ? last : count+4) : count+9;
    for (int i=regionStart(z0-dz);i<end;++i) {
        if (i==last) i=count;
        const auto& b=volumes.boxes[i];
        if ((from.y>b.y1 && to.y>b.y1) || x1<b.x0 || x0>b.x1 || z1<b.z0 || z0>b.z1) continue;
        ray.test(b);
        if (ray.first.n<=ray.first.d) return true;
    }
    return false;
}
#undef QUERY_CODE

namespace {
int finishTrace(Segment& ray,Contact& impact,const Contact* targets,int count) {
    int hit=-1;
    if (targets) for (int i=0;i<count;++i) {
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
        body(72,816,guardHead);
        if (ray.first.before(previous)) hit=i;
    }
    const auto& from=ray.a;
    const auto& to=ray.b;
    const auto t=ray.first;
    if (t.n>t.d) { impact=to; return -2; }
    auto at=[&](int a,int b) { return a+sdiv((b-a)*t.n,t.d); };
    impact={at(from.x,to.x),at(from.y,to.y),at(from.z,to.z)};
    return hit;
}
}

bool Fan::prepare(Contact from,Contact to,int pad) {
    count=0;
    if (from.y<=floorY || to.y-pad<=floorY || from.y>=highRoof || to.y+pad>=highRoof)
        return false;
    for (const auto& b:volumes.boxes) {
        if ((from.x<b.x0 && to.x+pad<b.x0) || (from.x>b.x1 && to.x-pad>b.x1) ||
            (from.z<b.z0 && to.z+pad<b.z0) || (from.z>b.z1 && to.z-pad>b.z1) ||
            (from.y>b.y1 && to.y-pad>b.y1)) continue;
        if (count==sizeof(boxes)/sizeof(*boxes)) return false;
        boxes[count++]=&b;
    }
    return true;
}

int Fan::trace(Contact from,Contact to,Contact& impact,const Contact* targets) const {
    Segment ray{from,to};
    for (unsigned i=0;i<count;++i) ray.test(*boxes[i]);
#ifdef SHOP_TEAM
    return finishTrace(ray,impact,targets,4);
#else
    return finishTrace(ray,impact,targets,3);
#endif
}

GBA_OPTIMIZE("Os") int trace(Contact from,Contact to,Contact& impact,const Contact* targets
#ifdef SHOP_TEAM
          ,int count
#endif
          ) {
#ifndef SHOP_TEAM
    constexpr int count=3;
#endif
    Segment ray{from,to};
    if (from.y>=highRoof || from.y<=floorY) { impact=from; return -1; }
    if (to.y>=highRoof) ray.first={highRoof-from.y,to.y-from.y};
    if (to.y<=floorY) ray.first={from.y-floorY,from.y-to.y};
    ray.partitions();
    return finishTrace(ray,impact,targets,count);
}

bool blocked(Contact from,Contact to,Contact& impact) {
    return trace(from,to,impact,nullptr)==-1;
}
}
#endif
