#pragma once
#include <cstdint>
#include "turn_config.hpp"

namespace shop {
constexpr int steps = 16;

// Integrate 64*sin(pi/2*smoothstep(t/16)) in Q8. The complementary
// coordinate follows by symmetry. Holds and reversals never accumulate error.
inline constexpr int16_t bend[] = {
    0, 0, 3, 10, 22, 41, 68, 102, 144, 192, 246, 304, 365, 428, 492, 556, 620
};
static_assert(sizeof(bend)/sizeof(bend[0]) == steps+1);
constexpr int reach = bend[steps];
struct Offset { int right, forward; };
constexpr Offset turnEye(int step) {
    return {bend[step], -bend[steps-step]};
}

struct Elbow {
    int start, inZ, outZ;
    bool left;
    constexpr int stop() const { return start + steps; }
    constexpr int source(int position, bool outgoing) const {
        if (position < start) return inZ + (position-start)*64;
        if (position > stop()) return outZ + (position-stop())*64;
        return outgoing ? outZ : inZ;
    }
};

#if KL2_CHAIN
#include "route.hpp"
#else
constexpr int entryStep = 12, exitStep = entryStep+steps, end = exitStep+16;
constexpr int incomingZ = 6*256, exitZ = 20*256;
constexpr int entryZ = incomingZ - reach, outgoingZ = exitZ - reach;
constexpr Elbow elbows[] = {{entryStep,entryZ,exitZ,false}};
constexpr int sourceZ(int position, bool outgoing) {
    return elbows[0].source(position,outgoing);
}
#endif
constexpr int count = sizeof(elbows)/sizeof(elbows[0]);
constexpr bool continuous() {
    for (int i=1; i<count; ++i)
        if (elbows[i].start <= elbows[i-1].stop() ||
            elbows[i-1].source(elbows[i].start,true) != elbows[i].inZ) return false;
    return true;
}
static_assert(continuous());
}
