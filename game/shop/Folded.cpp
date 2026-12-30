#include "Folded.hpp"
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#include "math/division.hpp"
#include "system/Optimize.hpp"

namespace turns::elbow {
namespace {
// Axial contacts stay exact until feedback needs a position. The compiled
// shop and actor samples fit a signed halfword on each axis.
static_assert(east+half<32768 && stockEnd-southWall<32768 && ceilingY-floorY<32768);
struct Fraction {
    int n,d;
    bool before(Fraction other) const { return n*other.d<other.n*d; }
};

struct Segment {
    Contact a,b;
    Fraction first{2,1};

#ifdef SHOP_TEAM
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
    // GCC otherwise reuses registers across successive kitchen boxes.
#ifdef SYS_GBA
    __attribute__((noipa))
#endif
    GBA_OPTIMIZE("Os") void test(const Box& box,bool ramp=false) {
        if ((a.x<box.x0 && b.x<box.x0) || (a.x>box.x1 && b.x>box.x1) ||
            (a.z<box.z0 && b.z<box.z0) || (a.z>box.z1 && b.z>box.z1) ||
            (a.y>box.y1 && b.y>box.y1)
#ifdef SHOP_TEAM
            || (a.y<box.y0 && b.y<box.y0)
#endif
            ) return;
        Fraction enter{0,1}, leave{1,1};
        // Below the Kitchen incline, x - corner.x >= 2 * (y - base).
        // The ordinary box top caps the slope at the flat landing.
        if (ramp && !clip(a.x-2*a.y,b.x-2*b.y,kitchen::corner.x-2*kitchen::base,
                          east-2*stockBase,enter,leave)) return;
        if (clip(a.x,b.x,box.x0,box.x1,enter,leave) &&
            clip(a.z,b.z,box.z0,box.z1,enter,leave) &&
            clip(a.y,b.y,box.y0,box.y1,enter,leave) && enter.before(first))
            first=enter;
    }

    GBA_OPTIMIZE("Os") void partitions() {
        for (const auto& panel:panels()) {
            const int z0=north-shutter.z+panel.z0;
            if (a.z<z0 && b.z<z0) break;
            const int z1=north-shutter.z+panel.z1;
            if (a.z>z1 && b.z>z1) continue;
            Box solid{int16_t(shutterCenter+panel.x0),int16_t(shutterCenter+panel.x1),
                      int16_t(z0),int16_t(z1),stockBase,ceilingY};
            if (&panel==&elbow::partitions[kitchen::slot]) {
                using namespace kitchen;
                if (a.x<corner.x && b.x<corner.x) continue;
                // Leave the back wall and the landing door full height.
                solid.z0+=width;
                test(solid);
                solid.z0-=width;
                solid.x0+=end;
                test(solid);
                solid.x0-=end;
                solid.y1=base+rise;
                test(solid,true);
                continue;
            }
            if (lowMask()&(1u<<(&panel-panels()))) {
                solid.y1=counterY+counterHeight;
                if (bank==Street) {
                    solid.y1=parkingY+hoodHeight;
                    test(solid);
                    solid.x0+=trunk;
                    solid.x1-=hood;
                    solid.y1=parkingY+sedanHeight;
                }
            }
            test(solid);
        }
    }

    // Intersect the finite YZ edges of the same descending profile used
    // for foot placement. A tread's leading vertical face catches shots
    // from the lower side, including rays parallel to the floor.
    GBA_OPTIMIZE("Os") void floorEdge(int z0,int y0,int z1,int y1) {
        if ((a.z<z0 && b.z<z0) || (a.z>z1 && b.z>z1) ||
            (a.y>y0 && b.y>y0) || (a.y<y1 && b.y<y1)) return;
        const int rz=b.z-a.z, ry=b.y-a.y;
        const int dz=z1-z0, dy=y1-y0;
        const int den=dy*rz-dz*ry;
        if (den<=0) return;
        const int edge=(a.y-y0)*rz-(a.z-z0)*ry;
        if (edge<0 || edge>den) return;
        const int ray=(a.y-y0)*dz-(a.z-z0)*dy;
        if (ray<0 || ray>den) return;
        // Remove the common edge length on axial faces. Only the two
        // ramps need a Q16 parameter to keep later products in 32 bits.
        const Fraction t=!dy ? Fraction{a.y-y0,-ry} :
                         !dz ? Fraction{a.z-z0,-rz} :
                         Fraction{fixedRatioQ16(ray,den),65536};
        if (t.before(first)) first=t;
    }

    GBA_OPTIMIZE("Os") void terrain() {
        int z=southWall;
        constexpr int offset=north-shutter.z;
        for (const auto& g:level::cameraPath::grades) {
            if (a.y>g.y0 && b.y>g.y0) return;
            if (a.z>offset+g.z1 && b.z>offset+g.z1) {
                z=offset+g.z1;
                continue;
            }
            const int start=offset+g.z0;
            floorEdge(z,g.y0,start,g.y0);
            if (a.z<start && b.z<start) return;
            z=start;
            if (g.steps) {
                for (int i=0;i<g.steps;++i) {
                    const int lip=start+i*256+128, y=g.y0-i*64;
                    // A stationary ray at the lip belongs to the lower tread.
                    if (a.z!=lip || b.z!=lip) floorEdge(z,y,lip,y);
                    floorEdge(lip,y,lip,y-64);
                    z=lip;
                }
                floorEdge(z,g.y1,offset+g.z1,g.y1);
            } else floorEdge(start,g.y0,offset+g.z1,g.y1);
            z=offset+g.z1;
        }
        floorEdge(z,stockBase,stockEnd,stockBase);
    }
};
}

GBA_OPTIMIZE("Os") Point constrainBoom(Point p,Point eye,int clearance,int sightY,int approach) {
    constexpr int margin=panelInset;
    for (const auto& b:panels()) {
        const int near=b.z0-margin, far=b.z1+margin;
        if (p.z+768<=near && eye.z<=near) break;
        if (p.z-768>=far && eye.z>=far) continue;
        const int left=b.x0-margin, right=b.x1+margin;
        // Keep the shoulder in the flight while climbing or looking
        // downhill. A northbound runner can still pass along the aisle.
        if (&b==partitions+kitchen::slot && p.z>=b.z0+margin &&
            p.z<=b.z0+kitchen::width-margin &&
            (p.x>left || (eye.x+approach>left && eye.x-p.x>__builtin_abs(eye.z-p.z)))) {
            // Seek the preferred shoulder over several tics on entry.
            // Only the physical inset has to be satisfied immediately.
            const int wall=b.z0+kitchen::width;
            const int stop=wall-(clearance ? clearance : margin);
            if (eye.z>stop) eye.z=approach && p.x<=left && eye.z-stop>104 ? eye.z-104 : stop;
            if (eye.x<=left && p.x<=left) continue;
            if (eye.z>wall-margin) eye.z=wall-margin;
            if (eye.z<b.z0+margin) eye.z=b.z0+margin;
            if (eye.x>b.x0+kitchen::end-margin) eye.x=b.x0+kitchen::end-margin;
            continue;
        }
        // Do not shorten the boom when both endpoints clear the same side.
        if ((p.x<=left && eye.x<=left) || (p.x>=right && eye.x>=right)) continue;
        if ((lowMask()&(1u<<(&b-panels()))) &&
            sightY>(bank==Street ? parkingY+sedanHeight : counterY+counterHeight)+margin)
            continue;
        if (p.z<=near || p.z>=far) {
            const int dz=p.z<=near ? near-p.z : p.z-far;
            const bool clear=p.z<=near ? eye.z<=near : eye.z>=far;
            // Approach a parallel face before crossing its end. When
            // backing out, prefer a free shoulder over a very short boom.
            if (p.x<=left || p.x>=right) {
                if (clear && !clearance) {
                    const int shift=p.x<=left ? eye.x-left : right-eye.x;
                    const int step=shift-dz/2;
                    if (step>0) {
                        const int move=step<80 ? step : 80;
                        eye.x+=p.x<=left ? -move : move;
                    }
                }
                if (clear) continue;
                if (dz<256) {
                    eye.x=p.x<=left ? left : right;
                    continue;
                }
            }
            if (clear) continue;
            // An eye around the end can stay farther back if the
            // whole segment clears a 45° bevel.
            const int reach=eye.x<left ? left-eye.x : eye.x-right;
            const int across=eye.x<left ? left-p.x : p.x-right;
            const int spare=reach<dz+across ? reach : dz+across;
            int depth=spare>0 ? spare : 0;
            if (!clearance) {
                // Match the cutaway shoulder continuously at three units.
                const int limit=dz+depth>768 ? dz+depth-256 : 512;
                if (eye.x>p.x+limit) eye.x=p.x+limit;
                if (eye.x<p.x-limit) eye.x=p.x-limit;
                const int room=eye.x<left ? left-eye.x : eye.x-right;
                if (depth>room) depth=room>0 ? room : 0;
            }
            if (p.z<=near && eye.z>near+depth) eye.z=near+depth;
            if (p.z>=far && eye.z<far-depth) eye.z=far-depth;
        } else {
            if (p.x<=left && eye.x>left) eye.x=left;
            if (p.x>=right && eye.x<right) eye.x=right;
        }
    }
    return eye;
}

bool screened(Contact from,Contact to) {
    Segment ray{from,to};
    ray.partitions();
    return ray.first.n<=ray.first.d;
}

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
    if (from.y<=floorY || to.y-pad<=floorY ||
        from.y>=ceilingY || to.y+pad>=ceilingY ||
        from.z>=north || to.z+pad>=north) return false;
    auto overlaps=[&](const Box& b) {
        return !((from.x<b.x0 && to.x+pad<b.x0) || (from.x>b.x1 && to.x-pad>b.x1) ||
                 (from.z<b.z0 && to.z+pad<b.z0) || (from.z>b.z1 && to.z-pad>b.z1) ||
                 (from.y<b.y0 && to.y+pad<b.y0) || (from.y>b.y1 && to.y-pad>b.y1));
    };
    auto include=[&](const Box& b) {
        if (!overlaps(b)) return true;
        if (count==sizeof(boxes)/sizeof(*boxes)) return false;
        boxes[count++]=&b;
        return true;
    };
    for (const auto& b:walls) if (!include(b)) return false;
    for (const auto& b:counters) if (!include(b)) return false;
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
    const bool arcade=from.x<wall;
    if (from.y>=ceilingY || (from.y<=floorY && (arcade || from.y<=physicalGroundAt(from.z)))) {
        impact=from;
        return -1;
    }
#ifdef SHOP_TEAM
    // A finite sight segment wholly inside the open part of a flat room
    // cannot meet its enclosure. A blocked burst can need four of these.
    auto inside=[](Contact p) {
        return p.x>wall && p.x<east && p.z>aisle && p.z<north &&
               p.y>floorY && p.y<ceilingY;
    };
    if (inside(from) && inside(to)) {
        if (from.y<=railY || to.y<=railY)
            for (unsigned i=2;i<sizeof(counters)/sizeof(*counters);++i) ray.test(counters[i]);
        return finishTrace(ray,impact,targets,count);
    }
#endif
    if (to.y>=ceilingY) ray.first={ceilingY-from.y,to.y-from.y};
    // Resolve the Arcade enclosure first. A shot stopped before the
    // arch cannot reach a Gallery display or a lower aisle floor.
    constexpr int enclosure=6;
    static_assert(walls[enclosure-1].x1==wall && walls[enclosure].z0==aisle);
    for (int i=0;i<enclosure;++i) ray.test(walls[i]);
    const bool local=arcade && (to.x<wall ||
        !Fraction{wall-from.x,to.x-from.x}.before(ray.first));
    if (!local)
        for (unsigned i=enclosure;i<sizeof(walls)/sizeof(*walls);++i) ray.test(walls[i]);
    constexpr int slope=north-shutter.z+level::cameraPath::grades[0].z0;
    const bool flat=local || (from.z<=slope && (to.z<=slope ||
        !Fraction{slope-from.z,to.z-from.z}.before(ray.first)));
    if (from.y<=floorY || to.y<=floorY) {
        if (!flat) ray.terrain();
        else if (to.y<=floorY) {
            const Fraction floorHit{from.y-floorY,from.y-to.y};
            if (floorHit.before(ray.first)) ray.first=floorHit;
        }
    }
    if (!local) ray.partitions();
    if (from.y<=railY || to.y<=railY)
        for (unsigned i=0;i<(local ? 2u : sizeof(counters)/sizeof(*counters));++i) ray.test(counters[i]);
    return finishTrace(ray,impact,targets,count);
}

bool blocked(Contact from,Contact to,Contact& impact) {
    return trace(from,to,impact,nullptr)==-1;
}
}
#endif
