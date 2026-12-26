#pragma once
#include "game/generated/demo_assets.gen.hpp"
#include "game/shop/Folded.hpp"

namespace turns::elbow::light {
using namespace generated::assets::rooms;
// Light units in Q2, depth in Q8, distance gain in Q7.
inline int fade(int d) {
    const unsigned i=unsigned(d+64)>>7;
    return gain[i<64 ? i : 64];
}
inline const uint8_t* ramp(int level,int attenuation) {
    return ink+grade[(level*attenuation+64)>>7];
}
inline int roomAt(int x,int z) { return x<wall ? 0 : z<north ? 1 : 2; }
inline int local(int room,int x,int z) {
    if (inMarket) {
        // Strips of overhead light alternate with the shadowed stalls.
        const int aisleZ=z-north+shutter.z;
        const int bulb=(aisleZ>>10)&3;
        return (aisleZ<60*256 ? 90 : aisleZ<90*256 ? 104 : aisleZ<101*256 ? 116 : 108)
               - 6*__builtin_abs(bulb-2);
    }
    const int a=(__builtin_abs(x-wall)+128)>>8, u=(__builtin_abs(z-center)+128)>>8;
    if (u<8 && a<(room ? 8 : 2) && room!=2)
        return archLight[(room*2+a)*8+u];
    const int b=(__builtin_abs(z-north)+128)>>8, v=(__builtin_abs(x-shutterCenter)+128)>>8;
    if (v<8 && b<(room==2 ? 8 : 2) && room)
        return doorLight[((room-1)*2+b)*8+v];
    return ambient[room];
}
inline int actor(int x,int z,int d) {
    const int q=(local(roomAt(x,z),x,z)*fade(d)+64)>>7;
    return 11+(q>56)+(q>72)+(q>90)+(q>104);
}
}
