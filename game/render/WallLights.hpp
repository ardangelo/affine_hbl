#pragma once
#include "RoomLighting.hpp"

// Baked irradiance at quarter-unit intervals along each wall, independent
// of view bearing. Entries are Q2 light levels, like the actor field.
namespace turns::elbow::light {
struct WallLights {
    uint8_t side[2][512]{};
    uint8_t face[7][2][128]{};
    static constexpr int distance(int x) { return x<0 ? -x : x; }
    static constexpr int positive(int n) { return n>0 ? n : 0; }
    static constexpr int trim(int n) { return n<58 ? 58 : n>124 ? 124 : n; }
    // The first three entries follow Bank. Roof and laundry have only side strips.
    static constexpr int roof=3, laundry=4;
    constexpr explicit WallLights(int area) {
        const auto& boxes=area==Street ? level::cameraPath::street :
                          area==Hall ? level::cameraPath::market : partitions;
        // A bright lip at a free edge, self-shadow at the closed end.
        for (int i=0;area<=Street && i<7;++i) {
            const auto& b=boxes[i];
            for (int back=0;back<2;++back) {
                const int z=(back ? b.z1 : b.z0)>>8;
                const int base=area ? aisles[area==Street].levels[z&127] : ambient[2];
                const int light=base+(back ? 10 : 26);
                const int edge=b.x0+b.x1<0 ? b.x1 : b.x0;
                for (int k=0;k<128;++k) {
                    const int x=(k-64)*64+32;
                    const int shadow=positive(46-((half-distance(x))*5>>6));
                    const int rim=positive(30-(distance(x-edge)>>3));
                    face[i][back][k]=trim(light+rim-shadow-(distance(x-edge)>>7));
                }
            }
        }
        // Alternating pools along the walk, biased toward the sunward
        // elevation. At a partition the projecting corner shades its return.
        for (int right=0;right<2;++right) {
            for (int k=0;k<512;++k) {
                const int z=k*64+32;
                const int period=area>Street ? 44 : 64;
                const int phase=(k+(right ? 7 : 0)+area*3)%period;
                const int d=distance(phase-period/2);
                const int spot=positive(56-d*3);
                const int base=area==roof ? ambient[0] : area==laundry ? ambient[1] :
                    area ? aisles[area==Street].levels[k>>2] : ambient[2];
                int n=base+spot-(right ? 34 : 11);
                if (area<=Street) {
                    for (const auto& b:boxes) {
                        if ((b.x0+b.x1>0)!=bool(right)) continue;
                        if (z>=b.z0 && z<b.z1)
                            n-=positive(28-((z-b.z0)>>4));
                        else if (z>=b.z1) n-=positive(48-((z-b.z1)>>4));
                        else n-=positive(20-((b.z0-z)>>4));
                    }
                } else {
                    const int end=area==roof ? endWall : east-wall;
                    n-=positive(44-(distance(z-end)>>4));
                }
                side[right][k]=trim(n);
            }
        }
    }
};
#ifdef SHOP_LONGPLAY
// Average four quarter-unit samples into each world-space light. Keep
// both orientations of every partition, including the return faces.
struct PoolStrip {
    uint8_t side[2][128]{};
    constexpr explicit PoolStrip(int area) {
        WallLights source(area);
        for (int f=0;f<2;++f) for (int k=0;k<128;++k) {
            const auto* s=source.side[f]+4*k;
            side[f][k]=(s[0]+s[1]+s[2]+s[3]+2)/4;
        }
    }
};
struct Facets {
    // Rays cannot hit a partition outside the 24-unit aisle. Keep
    // one guard sample on either side for reciprocal rounding.
    uint8_t face[7][2][26]{};
    constexpr explicit Facets(int area) {
        WallLights source(area);
        for (int i=0;i<7;++i) for (int f=0;f<2;++f) for (int k=0;k<26;++k) {
            const auto* s=source.face[i][f]+4*(k+3);
            face[i][f][k]=(s[0]+s[1]+s[2]+s[3]+2)/4;
        }
    }
};
inline constexpr PoolStrip walls[]={PoolStrip(Stock)};
inline constexpr Facets facets[]={Facets(Stock),Facets(Hall),Facets(Street)};
#else
inline constexpr WallLights walls[]={WallLights(Stock),WallLights(Hall),WallLights(Street),
                                    WallLights(WallLights::roof),WallLights(WallLights::laundry)};
#endif
}
