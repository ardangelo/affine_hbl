#pragma once
#include "RoomLighting.hpp"

// Baked irradiance at quarter-unit intervals along each wall, independent
// of view bearing. Entries are Q2 light levels, like the actor field.
namespace turns::elbow::light {
struct WallLights {
    uint8_t side[2][512]{};
    static constexpr int distance(int x) { return x<0 ? -x : x; }
    static constexpr int positive(int n) { return n>0 ? n : 0; }
    static constexpr int trim(int n) { return n<58 ? 58 : n>124 ? 124 : n; }
    constexpr WallLights() {
        // Shadow intervals in the repeating 128-unit wall strip. Each
        // interval belongs to one winding and is independent of collision.
        // The endpoints are in half units.
        struct Shade { int side, begin, end; };
        constexpr Shade shadows[]={{0,102,110},{0,122,134},{1,148,161},{0,170,176},
                                   {0,180,200},{1,208,214},{0,222,228}};
        for (int right=0;right<2;++right) {
            for (int k=0;k<512;++k) {
                const int z=k*64+32;
                const int phase=(k+(right ? 7 : 0))%64;
                int n=ambient[2]+positive(56-distance(phase-32)*3)-(right ? 34 : 11);
                for (auto shade:shadows) {
                    if (right!=shade.side) continue;
                    const int start=shade.begin*128;
                    const int end=shade.end*128;
                    if (z>=start && z<end) n-=positive(28-((z-start)>>4));
                    else if (z>=end) n-=positive(48-((z-end)>>4));
                    else n-=positive(20-((start-z)>>4));
                }
                side[right][k]=trim(n);
            }
        }
    }
};
#ifdef SHOP_LONGPLAY
// Average four quarter-unit samples into each world-space light.
struct PoolStrip {
    uint8_t side[2][128]{};
    constexpr PoolStrip() {
        WallLights source;
        for (int f=0;f<2;++f) for (int k=0;k<128;++k) {
            const auto* s=source.side[f]+4*k;
            side[f][k]=(s[0]+s[1]+s[2]+s[3]+2)/4;
        }
    }
};
inline constexpr PoolStrip walls[1]{};
#else
inline constexpr WallLights walls[1]{};
#endif
}
