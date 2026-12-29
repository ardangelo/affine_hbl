#ifdef SHOP_GAME
#include "Encounter.hpp"
#ifdef SHOP_ELBOW
#include "Corner.hpp"
#include "system/Optimize.hpp"

namespace shop {
namespace {
namespace room = turns::elbow;
constexpr int radius=movement.body.radius;
constexpr int pace=64;
constexpr int spacing=4*256;
constexpr int windup=26;
constexpr int ready=cycle-28;

constexpr int clamp(int x,int lo,int hi) { return x<lo ? lo : x>hi ? hi : x; }
constexpr int nearRail(int leg) { return (leg ? secondExit-room::eastWidth : firstRail)-radius; }
constexpr int farRail(int leg) { return (leg ? secondExit : firstRail+room::northWidth)+radius; }

// All navigation is in the same room charts as the runner. The lateral
// approach to a door must finish inside the aperture before crossing it.
// The room number changes only at the common physical plane.
struct Goal { int x,z; };
Goal exitRoute(const Mobj& a,int leg,int lane) {
    const int x=a.x.raw(), z=a.z.raw();
    if (!a.sector) return {room::wall,room::center-lane};
    if (a.sector==2) return {lane,x==lane ? room::shutter.z : room::shutter.z+radius};
    if (!leg) return {lane,gate.z};
    const int jamb=room::center-room::north;
    const int post=room::shutterCenter+room::pivot+lane;
    return {z==post ? jamb : clamp(x,jamb+radius,4*256),post};
}

void cross(Mobj& a,int leg) {
    const int index=leg<a.sector ? a.sector-1 : a.sector;
    const auto v=room::rebase(index,a.x.raw(),a.z.raw(),leg<a.sector);
    a.x=WorldX::fromRaw(v.x);
    a.z=MapCoord::fromRaw(v.z);
    a.sector+=leg<a.sector ? -1 : 1;
}

// Vertical takeoff and landing keep the entire body clear of the tread.
// The horizontal portion only starts after the guard clears the top.
template<class Tactic>
void vault(Mobj& a,Tactic& t) {
    const int start=nearRail(a.sector), end=farRail(a.sector);
    const bool forward=t.vault<32;
    const int k=t.vault&31;
    const int h=clamp(k<=10 ? k : 20-k,0,5);
    a.y=MapCoord::fromRaw(room::floorY+120*h);
    const int travel=(end-start)*clamp(k-5,0,10)/10;
    a.z=MapCoord::fromRaw(forward ? start+travel : end-travel);
    t.vault=k==20 ? 0 : t.vault+1;
}

// Cross one row at a time. Align with a free aisle before entering
// the row, then keep that side until the trailing edge clears. The
// two-unit gaps between rows leave a turning strip in both directions.
GBA_OPTIMIZE("Os") Goal aisle(int x,int z,Goal g) {
    const bool forward=g.z>=z;
    const auto& panels=room::panels();
    constexpr int count=sizeof(panels)/sizeof(*panels);
    for (int n=0;n<count;++n) {
        const auto& b=panels[forward ? n : count-1-n];
        const int near=b.z0-radius, far=b.z1+radius;
        if (forward ? g.z<=near : g.z>=far) break;
        if (forward ? z>=far : z<=near) continue;
        const int left=b.x0-radius, right=b.x1+radius;
        // Pick the nearer edge of a freestanding kiosk. If the target
        // is already alongside it, approach along the target's side.
        const bool inside=z>near && z<far;
        const bool beside=g.z>near && g.z<far;
        const bool goLeft=right>room::half-radius ||
            (left>=radius-room::half && 2*(beside ? g.x : x)<left+right);
        if (inside && beside && goLeft!=(x<=left))
            return {x,z-near<far-z ? near : far};
        const int lane=goLeft ? clamp(g.x,radius-room::half,left) : clamp(g.x,right,room::half-radius);
        const bool clear=goLeft ? x<=left : x>=right;
        return {lane,clear ? g.z : forward ? near : far};
    }
    return g;
}

template<class Tactic>
GBA_OPTIMIZE("Os") void step(Mobj& a,Tactic& t,Goal g,int run=0) {
    const int x=a.x.raw(), z=a.z.raw();
    if (a.sector==2 && (z>room::panels()[0].z0-radius || g.z>room::panels()[0].z0-radius))
        g=aisle(x,z,g);
    const int dx=g.x-x, dz=g.z-z;
    const int speed=run ? (dx && dz ? run*3/4 : run) : (!a.sector || (dx && dz) ? 40 : pace);
    int nx=x+clamp(dx,-speed,speed), nz=z+clamp(dz,-speed,speed);
    if (a.sector<2) {
        const int start=nearRail(a.sector), end=farRail(a.sector);
        if (z<=start && nz>start) {
            nz=start;
            if (z==start) t.vault=1;
        }
        if (z>=end && nz<end) {
            nz=end;
            if (z==end) t.vault=33;
        }
    }
    t.moving=nx!=x || nz!=z;
    a.x=WorldX::fromRaw(nx);
    a.z=MapCoord::fromRaw(nz);
    if (a.sector==2) a.y=MapCoord::fromRaw(room::groundAt(nz));
}

Goal station(int i,int leg,const Mobj& a,const Mobj& p,Status::Tactic& t,bool alerted) {
    const int z=a.z.raw(), px=p.x.raw(), pz=p.z.raw();
    const int front=z>=pz ? 1 : -1;
    const int lane=i==1 ? 832 : i==2 ? -704 : -768;
    if (leg==2) {
        // The Lookout covers the aperture. The outside shooters spread
        // before aiming so they won't both stop on the narrow threshold.
        if (!i) return {0,room::shutter.z+2*256};
        const int depth=(i==1 ? 6 : 8)*256;
        const int outer=clamp(px/2,-448,448)+(i==1 ? 6*256 : -6*256);
        int stop=clamp(pz+front*depth,room::shutter.z+2*256,stockContact);
        if (pz>=room::panels()[0].z0-radius) {
            // Keep distinct firing positions on the runner's side of
            // each island, even when both pursuers stop at the same row.
            int lo=radius-room::half, hi=room::half-radius;
            for (const auto& b:room::panels()) {
                const int near=b.z0-radius, far=b.z1+radius;
                if (near>=pz && near>=stop) break;
                if (far<=pz && far<=stop) continue;
                if (near<pz && pz<far) {
                    // Hold the open aisle even if the runner has gone
                    // up the Kitchen flight inside this row.
                    if (px<b.x0 || b.x1==room::half) hi=b.x0-radius;
                    else lo=b.x1+radius;
                    stop=clamp(stop,near+1,far-1);
                    break;
                }
                stop=front<0 ? far : near;
            }
            return {clamp(px+(i==1 ? spacing : -spacing),lo,hi),stop};
        }
        return {outer,stop};
    }
    int rear=leg ? gate.z+radius : 2*256;
    int far=leg ? room::shutterCenter+room::pivot+3*256 : room::arcadeLimit-radius;
    const int rail=front>0 ? farRail(leg) : nearRail(leg);
    const bool opposite=front>0 ? pz<=nearRail(leg) && z>=rail : pz>=farRail(leg) && z<=rail;
    if (opposite) {
        // The point man shifts along the rail after a shot. The reserve
        // backs off to cover his partner's lane if isolated.
        // Keep the counter landing clear when covering the return trip.
        if (!leg && !i && alerted && z>=rail && pz<rail) return {-5*256,rail};
        const int slot=i==0 && leg ? 0 : lane;
        if (t.rush) return {a.x.raw(),front>0 ? nearRail(leg) : farRail(leg)};
        if (leg==1 && front>0 && (i==2 || (i==1 && t.bursts)))
            return {slot,rail+6*256};
        t.underCover=z==rail;
        return {slot+((t.bursts&1) ? (slot>0 ? -448 : 448) : 0),rail};
    }
    // Don't backpedal over the obstacle when a runner gets close.
    if (z<=nearRail(leg)) far=nearRail(leg);
    else rear=farRail(leg);
    // Track on a committed side. Keep separate ranges when all three
    // arrive through a doorway, so the rear rank doesn't stack on the lead.
    const int offset=(t.bursts&1 ? 3*256 : 4*256)*(i==1 ? 1 : -1);
    const int x=!i && !leg && alerted ? -5*256 : !i && leg ? (z<pz ? -576 : 0) : clamp(px/2+offset,-4*256,4*256);
    const int depth=i==0 ? 8*256 : i==1 ? 5*256 : 7*256;
    if (t.rush) return {x,clamp(pz-5*256,rear,far)};
    return {x,clamp(pz+front*depth,rear,far)};
}
} // namespace

int Status::defeated() const {
#ifdef SHOP_TEAM
    if (independent) return casualties;
#endif
    int count=0;
    for (const auto& g:enemies) count+=!g.health;
    for (const auto& r:reserve) count+=!r.guard.health;
    for (const auto& row:relief) for (const auto& r:row) count+=!r.guard.health;
    return count;
}

GBA_OPTIMIZE("Os") void Status::swapPost(World& w,int i,Reserve& r,bool deployed) {
    marks[i].life=0; // This slot now belongs to a different guard.
    const Reserve old{w.actor(i),enemies[i],tactics[i],incoming[i],deployed};
    w.actor(i)=r.actor;
    enemies[i]=r.guard;
    tactics[i]=r.tactic;
    incoming[i]=r.impact;
    r=old;
    w.spritePlan.guardDrop[i]=tactics[i].duck*duckStep;
}

// The door hides the local-origin change. Keep both sets of guard
// states intact, including casualties, between any number of crossings.
GBA_OPTIMIZE("Os") void Status::changeBank(World& w,bool forward) {
    // In single-controller play the doorway stores its inactive side.
    const int edge=int(room::bank)-!forward;
    room::bank=room::Bank(edge+forward);
    emerge=7;
    auto& p=w.actor(playerSlot);
    const int z=forward ? room::marketEntry+256 : stockContact-256;
    p.z=MapCoord::fromRaw(z);
    runner.ground=room::groundAt(z);
    p.y=MapCoord::fromRaw(runner.ground);
    flipped=true;
    lock=-1;
    ceaseFire=42;
    phase=Gallery;
#ifdef SHOP_TEAM
    if (independent) return; // Session binds the new posts after both moves.
#endif
    for (int i=0;i<3;++i) {
        auto& r=relief[edge][i];
        swapPost(w,i,r,false);
    }
}
GBA_OPTIMIZE("Os") void Status::deploy(World& w) {
    const int z=w.actor(playerSlot).z.raw();
    for (int i=0;i<2;++i) {
        auto& r=reserve[i];
        // The upper guard holds behind the shutter or the service
        // landing. On retreat wait until the far post is hidden again.
        const auto& wall=room::panels()[i ? 2 : 0];
        if (r.deployed ? z>wall.z0-6*256 : z<wall.z1-radius) continue;
#ifdef SHOP_TEAM
        if (independent) r.deployed=!r.deployed;
        else
#endif
        swapPost(w,i,r,!r.deployed);
        if (lock==i) lock=-1;
        if (enemies[i].health && phase==Won) phase=Gallery;
    }
}

GBA_OPTIMIZE("Os") void Status::maneuver(World& w) {
    const int leg=w.heading.leg;
    const auto& p=w.actor(playerSlot);
    for (int i=0;i<3;++i) {
#ifdef SHOP_TEAM
        if (!(owners&(1<<i))) continue;
#endif
        if (!engaged(i)) continue;
        auto& a=w.actor(i);
        auto& t=tactics[i];
        auto& g=enemies[i];
        t.moving=t.underCover=false;
        bool reloading=false;
        a.velocityX=WorldX{};
        if (leg==2 && (room::bank || (i<2 && reserve[i].deployed))) {
            // The defender slides along the rear face of the kiosk or
            // rack. Reload in cover, step out on the exposed side, then
            // yield the aisle laterally if the runner closes the gap.
            const auto& b=room::panels()[room::bank ? 1+i*2 : i ? 6 : 1];
            const int dz=a.z.raw()-p.z.raw(), x=a.x.raw(), px=p.x.raw();
            int goal=(b.x0+b.x1)/2;
            if (__builtin_abs(dz)<6*256) {
                const int side=x<px ? -1 : 1;
                goal=clamp(px+side*spacing,radius-room::half,room::half-radius);
            } else if (dz<=13*256 && dz>=-10*256 && g.untilShot<=ready) {
                goal=(px<b.x0 || b.x1==room::half) ? b.x0-2*256 : b.x1+2*256;
            }
            t.moving=goal!=x;
            a.x=WorldX::fromRaw(x+clamp(goal-x,-pace,pace));
            // Duck on reload only when lowering the head buys protection
            // from a standing shot. A high section can already hide it.
            if (g.untilShot>ready && dz<=13*256 && p.z.raw()<b.z0 &&
                a.x.raw()>=b.x0+radius && a.x.raw()<=b.x1-radius) {
                const auto muzzle=room::contact(2,px,p.y.raw()+muzzleHeight,p.z.raw());
                auto head=room::contact(2,a.x.raw(),a.y.raw()+room::guardHead,a.z.raw());
                if (!room::screened(muzzle,head)) {
                    head.y-=rise*duckStep;
                    reloading=room::screened(muzzle,head);
                }
            }
        } else if (t.vault) {
            vault(a,t);
        } else if (leg!=a.sector) {
            // Three independent columns fit both apertures.
            const int lane=i==1 ? 352 : i==2 ? -352 : 0;
            const auto goal=exitRoute(a,leg,lane);
            // The Arcade has a single short approach. Send one pursuer
            // through and hold the others on opposite sides of the arch.
            // If the point man falls, the next live guard takes his place.
            const bool reserve=i && (enemies[0].health || (i==2 && enemies[1].health));
            if (leg==2 && !i && a.sector==1) {
                step(a,t,{0,farRail(1)});
            } else if (!leg && a.sector==1 && reserve) {
                step(a,t,{i==1 ? 4*256 : -4*256,i==1 ? nearRail(1) : farRail(1)+4*256});
            } else {
                step(a,t,goal);
                if (a.x.raw()==goal.x && a.z.raw()==goal.z &&
                    (a.sector!=2 || goal.z==room::shutter.z) &&
                    (a.sector!=1 || !leg || goal.x==room::center-room::north))
                    cross(a,leg);
            }
        } else {
            const bool watch=leg==2 && i==1 && p.z.raw()>=room::panels()[0].z0-radius;
            auto goal=watch ? Goal{-6*256,room::panels()[0].z0-radius} :
                                    station(i,leg,a,p,t,alerted);
            // At a shared row, hold the approach side of the defender
            // instead of walking through him to reach the firing lane.
            if (leg==2) for (int j=0;j<i;++j) {
                const auto& other=w.actor(j);
                if (!enemies[j].health || other.sector!=leg || other.z.raw()!=goal.z) continue;
                const int ox=other.x.raw();
                if (a.x.raw()<ox) {
                    if (goal.x>ox-spacing) goal.x=ox-spacing;
                } else if (goal.x<ox+spacing) goal.x=ox+spacing;
                goal.x=clamp(goal.x,radius-room::half,room::half-radius);
            }
            const bool covering=i==2 && !t.bursts && g.untilShot>68 && leg==1 && p.z.raw()<secondExit;
            if (!covering && g.untilShot>windup && (!t.bursts || g.untilShot<=ready)) step(a,t,goal);
        }
        const bool low=reloading || (t.underCover && g.untilShot>windup+rise && g.untilShot<=ready);
        if (low && t.duck<rise) ++t.duck;
        if (!low && t.duck) --t.duck;
        w.spritePlan.guardDrop[i]=t.duck*duckStep;
        a.facing=Angle{uint16_t(a.z<p.z ? 0 : 32768)};
    }
}
} // namespace shop
#ifdef SHOP_TEAM
#include "Kane.inl"
#endif
#endif
#endif
