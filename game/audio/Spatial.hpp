#pragma once
#include "game/render/Elbow.hpp"

namespace audio {
namespace room = turns::elbow;
using room::Point;

// Q8 horizontal range. Keep ten times the weighted distance throughout
// so that the 70/30 split needs neither division nor a reciprocal.
constexpr int distance(Point a,Point b) {
    const int x=__builtin_abs(a.x-b.x), z=__builtin_abs(a.z-b.z);
    return x>z ? x+(z>>1) : z+(x>>1);
}
constexpr int blend(int player,int camera) { return 7*player+3*camera; }
constexpr int lateral(const room::View& eye,Point source) {
    return (eye.cosine*(source.x-eye.x)-eye.sine*(source.z-eye.z))>>12;
}
// Each byte is 0xLR in eighths. The 13-bit shift below spans 3.2
// world units because the weighted Q8 distance still has a factor of ten.
struct Levels {
    // Signed offsets wrap into this table. The playable folded level fits
    // within 64 units of every actor along the camera's right axis.
    uint8_t pair[7][128]{};
    constexpr Levels() {
        constexpr unsigned near[]={0x81,0x83,0x84,0x75,0x66,0x57,0x48,0x38,0x18};
        for (int d=0;d<7;++d) {
            const int scale=d ? 7-d : 6;
            for (int x=-64;x<64;++x) {
                const int i=x<=-4 ? 0 : x>=4 ? 8 : x+4;
                const unsigned l=((near[i]>>4)*scale+3)/6;
                const unsigned r=((near[i]&15)*scale+3)/6;
                pair[d][x&127]=uint8_t((l<<4)|r);
            }
        }
    }
};
inline constexpr Levels levels{};
constexpr unsigned gain(int side,unsigned range) {
    const unsigned column=((side+128)>>8)&127;
    const unsigned row=range>>13;
    return levels.pair[row<6 ? row : 6][column];
}
__attribute__((always_inline)) constexpr unsigned effect(const room::View& eye,Point player,Point source) {
    const int range=blend(distance(player,source),distance({eye.x,eye.z},source));
    return gain(lateral(eye,source),range);
}

// Terminal column 280 and row 78 in the blue shelf panel.
constexpr Point shelf{room::shutterCenter-room::half+280*16,room::stockEnd};
constexpr int shelfY=room::ceilingY-(78*2048+51)/102;
constexpr Point door{room::shutterCenter,room::north};
__attribute__((always_inline)) constexpr int path(Point p,int height) {
    return p.z<room::north ? distance(p,door)+shelf.z-door.z+2*256 :
                             distance(p,shelf)+(__builtin_abs(height-shelfY)>>2);
}
// Pack both gain nibbles once per band.
// Each entry corresponds to 1/10 of a world unit (range is Q8 x 10).
struct Gains {
    uint8_t levels[420]{};
    constexpr Gains() {
        for (int i=0;i<420;++i) levels[i]=(1+(i<360)+(i<200)+(i<140)+(i<90))*17;
    }
};
inline constexpr Gains table{};
constexpr unsigned radioAt(const room::View& eye,int range) {
    if (range>=420*256) return 0;
    const unsigned gain=table.levels[range>>8];
    const bool outside=eye.z<room::north;
    const int side=lateral(eye,outside ? door : shelf);
    const int width=__builtin_abs(side);
    const unsigned pan=outside ? (gain>0x11 && width>768) :
        (gain>0x22 && width>384)+(gain>0x33 && width>672);
    return gain - (side<0 ? pan : pan*16);
}
constexpr unsigned radio(const room::View& eye,Point player,int head) {
    return radioAt(eye,blend(path(player,head),path({eye.x,eye.z},eye.y)));
}
}
