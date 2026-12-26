#pragma once
#include "game/shop/Encounter.hpp"

namespace shop {
// Optional B + Start patrol. The Gallery guards patrol until they engage.
// World::Tick advances them and reverses at lane ends.
inline void startPatrol(World& world) {
    for (unsigned i=1; i<3; ++i) {
        auto& guard=world.actor(i);
        guard.velocityX=WorldX::fromRaw(i==1 ? -32 : 32);
        guard.patrolHalfQ8=4*256;
    }
}
}
