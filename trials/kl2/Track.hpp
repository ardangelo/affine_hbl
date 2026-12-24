#pragma once
#include "turn_config.hpp"
#include "game/render/TurnTrack.hpp"

namespace shop {
using namespace turns;
#if KL2_CHAIN
#include "route.hpp"
#else
constexpr int entryStep = 12, exitStep = entryStep+steps, end = exitStep+16;
constexpr int incomingZ = 6*256, exitZ = 20*256;
constexpr int entryZ = incomingZ - reach, outgoingZ = exitZ - reach;
inline constexpr Elbow elbows[] = {{entryStep,entryZ,exitZ,false}};
constexpr int sourceZ(int position, bool outgoing) {
    return elbows[0].source(position,outgoing);
}
#endif
constexpr int count = sizeof(elbows)/sizeof(elbows[0]);
}
