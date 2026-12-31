#pragma once
#include "Encounter.hpp"

#ifdef SHOP_ELBOW
#include "Spread.hpp"
#include "Tactics.hpp"

namespace shop::accuracy {
// Work in the guard's chart before locking the exposed chest, head or
// shoulder. No per-frame random state is shared between posts or views.
inline void spread(turns::elbow::Contact& point,const Mobj& guard,int post,int ticks,
                   const Status::Tactic& tactic,int health,bool sprinting) {
    const int dx=__builtin_abs(point.x-guard.x.raw());
    const int dz=__builtin_abs(point.z-guard.z.raw());
    const bool across=dx>dz;
    const int range=(across ? dx : dz)+(((across ? dz : dx)*106)>>8);

    // Chances in 256 for an exposed sample at 4–8 m (640 Q8 units/m).
    // A sprint breaks the benefit of sustained fire.
    int chance=sprinting ? 56 : tactic.bursts ? 160 : 108;
    chance+=role(post)==Role::Support ? 12 : role(post)==Role::Aggressor ? -12 : 0;
    if (range<4*640) chance+=64;
    if (range>8*640) chance-=32;
    if (health==1) chance-=28;
    if (tactic.immunity) chance-=32;
    if (chance<12) chance=12;

    Spread random(unsigned(ticks) ^ (unsigned(tactic.bursts)<<16) ^ (unsigned(post)<<24));
    const bool left=random.sample()&1;
    const int width=random.sample();
    if (int(random.sample())<chance) return;

    // Shift along the transverse axis, clearing the body allowance even
    // when the visible shoulder is on the opposite side. A player can
    // still move into this ray. Reflect at the signed aim storage limit.
    int& side=across ? point.z : point.x;
    const int error=(across ? 512 : 320)+movement.body.radius+1+((range*width)>>12);
    const int offset=left ? -error : error;
    if (side+offset<INT16_MIN || side+offset>INT16_MAX) side-=offset;
    else side+=offset;
}
} // namespace shop::accuracy
#endif
