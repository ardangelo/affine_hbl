#pragma once
#include "Encounter.hpp"

#ifdef SHOP_ELBOW
namespace shop::pressure {
namespace room=turns::elbow;
constexpr int missTicks=14, hitTicks=22, immunityTicks=90;
constexpr int hearing=14*256, memoryTicks=60;

inline void interrupt(Status& s,int i,int duration) {
    auto& t=s.tactics[i];
    t.pressure=duration;
    t.immunity=immunityTicks;
    // Break a committed aim. A longer reload retains its remaining time.
    auto& delay=s.enemies[i].untilShot;
    if (delay<27) delay=27;
}

// A wound interrupts even a guard who has learned to ignore misses.
// The next hit is lethal, so a stream of rounds cannot keep him staggered.
inline void hit(Status& s,int i) {
    interrupt(s,i,hitTicks);
}

// Sample the actual bullet at the guard's depth on its longer axis.
// Keep distances multiplied by span to avoid a divide. Only the part
// strictly between the muzzle and the first body or wall can pass a guard.
inline bool passes(room::Contact from,room::Contact end,int x,int z,int feet,int head) {
    const int dx=end.x-from.x,dz=end.z-from.z;
    const bool across=__builtin_abs(dx)>__builtin_abs(dz);
    const int run=across ? dx : dz;
    const int span=__builtin_abs(run);
    const int depth=(across ? x : z)*(run<0 ? -1 : 1);
    if (depth<=0 || depth>=span) return false;
    const int side=across ? z : x, drift=across ? dz : dx;
    constexpr int margin=3*movement.body.radius;
    if (__builtin_abs(side)>span+margin ||
        __builtin_abs(side*span-drift*depth)>margin*span) return false;
    const int y=(end.y-from.y)*depth;
    return y>=(feet-from.y)*span && y<=(head+movement.body.radius-from.y)*span;
}

inline void shot(Status& s,World& w,room::Contact from,room::Contact end,int direct) {
    for (int i=0;i<Status::slots;++i) {
        const auto& a=w.actor(i);
        if (!s.enemies[i].health || !a.active || a.sector!=w.heading.leg) continue;
        auto& t=s.tactics[i];
        auto base=room::contact(a.sector,a.x.raw(),a.y.raw(),a.z.raw());
        const int x=base.x-from.x,z=base.z-from.z;
        const int head=base.y+room::guardHead-w.spritePlan.guardDrop[i];
        bool close=false;
        if (i!=direct && !t.immunity && passes(from,end,x,z,base.y,head)) {
            // A shot down the opposite side of a divider can still pass
            // the depth test. Check exposure only for a close candidate.
            base.y=head-192;
            if (!room::screened(from,base)) {
                interrupt(s,i,missTicks);
                close=true;
            }
        }
        // Hearing alone can prompt a search but never cancels a shot.
        if (i==direct || close || __builtin_abs(x)+__builtin_abs(z)<=hearing) {
            t.lastX=a.x.raw()-x;
            t.lastZ=a.z.raw()-z;
            t.memory=memoryTicks;
        }
    }
}
}
#endif
