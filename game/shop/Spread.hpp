#pragma once
#include <stdint.h>

namespace shop {
// A separate deterministic stream per discharge. The grip moves the
// entire pattern. Each pellet then gets its own angle around that bore.
struct Spread {
    uint32_t seed;
    explicit Spread(unsigned shot) : seed((shot+1)*0x9e3779b9u) {}
    unsigned sample() {
        seed=1664525u*seed+1013904223u;
        return seed>>24;
    }
    int error(int width) {
        const int a=sample();
        return (a+int(sample())-255)*width/256;
    }
    static constexpr int radius=15;
    struct Offset { int x,y; };
    Offset pellet(int i,int phase) {
        // One inner pellet, eight staggered sectors at varied radii.
        // One unit of slope is 1/1024, about 0.035 inches per yard.
        constexpr int8_t wave[]={0,24,45,59,64,59,45,24,0,-24,-45,-59,-64,-59,-45,-24};
        const int angle=phase+2*i+(sample()&1);
        const int r=i ? 5+(sample()*(radius-4)>>8) : sample()>>6;
        return {wave[angle&15]*r/64,wave[(angle+4)&15]*r/64};
    }
};
}
