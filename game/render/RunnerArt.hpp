#pragma once
#include "game/generated/runner_art.gen.hpp"
#include "system/Optimize.hpp"
#include "Sprites.hpp"
#include "math/division.hpp"

namespace runner64 {
// The projected hit expressed in the unrotated, unmirrored 64px aim
// cell, relative to its center in Q8. turn is the residual tangent in Q8.
struct Sight {
    int x,y;
    int turn{};
    static constexpr int u(int uv) { return ((uv&255)*2-63)*128; }
    static constexpr int v(int uv) { return ((uv>>8)*2-63)*128; }
    unsigned closest(unsigned eye) const {
        // Bisectors for nine elevation keys at 11 degree intervals.
        // Compare slopes directly, including vertical and level rays.
        const int dx=x-u(eye), up=(v(eye)-y)*256;
        if (dx<=0) return 8;
        if (up<dx*204) return up<dx*76 ? unsigned(up>=dx*25) : 2+unsigned(up>=dx*133);
        if (up<dx*453) return 4+unsigned(up>=dx*300);
        return up<dx*765 ? 6 : 7+unsigned(up>=dx*1945);
    }
    void align(unsigned eye,unsigned grip) {
        // The OBJ transform maps screen pixels back into the source.
        // Turn the target into the eye/grip line. The common scale
        // factor cancels, leaving a cross product and a dot product.
        const int gx=u(grip), gy=v(grip);
        const int dx=(gx-u(eye))>>8, dy=(gy-v(eye))>>8;
        const int dot=dx*x+dy*y;
        if (dot<=256) return;
        const int error=dy*(x-gx)-dx*(y-gy);
        const int angle=(fixedRatioQ16(error,dot)+128)>>8;
        turn=angle<-48 ? -48 : angle>48 ? 48 : angle;
    }
};

GBA_COLD_CODE GBA_OPTIMIZE("Os")
static unsigned aimPose(unsigned base,const SpritePlan& plan,uint16_t* gripUV,Sight* sight) {
    constexpr unsigned count=5*2*9+1;
    static_assert(sizeof(aimed)/sizeof(aimed[0])==3*(count+1));
    static_assert(sizeof(sockets)/sizeof(sockets[0])==3*count);
    static_assert(sizeof(eyes)==sizeof(sockets));
    const unsigned pose=plan.coverPose;
    const bool rail=pose>=25 && pose<=30;
    const unsigned side=pose && plan.mirrorAim() ? pose-(rail ? 3 : 12) : pose;
    const bool close=base==14 || base==15;
    const unsigned view=close ? 0 : rail ? 2 : side==2 || side==3 ? 3 : side==9 || side==10 ? 4 : 1;
    const unsigned kit=plan.weapon-1;
    const unsigned first=18*view+9*plan.actionBeat;
    const unsigned slot=kit*count+first;
    const unsigned angle=sight ? sight->closest(eyes[slot+4]) : 4;
    const unsigned index=!close && side==25 ? count-1 : first+angle;
    const auto* bank=aimed+kit*(count+1);
    const unsigned cell=kit*count+index;
    if (gripUV) *gripUV=sockets[cell];
    if (sight) sight->align(eyes[cell],sockets[cell]);
    return (bank[0]<<16) | bank[1+index];
}

// The OAM marker contains only the original patch or aim crop (0..18).
// Keep the larger upper/lower combination out of the hardware tile field.
inline unsigned select(unsigned base, const SpritePlan& plan,uint16_t* gripUV=nullptr,Sight* sight=nullptr) {
    const unsigned beat=plan.actionBeat;
    if (plan.raise && plan.weapon && beat<2) return aimPose(base,plan,gripUV,sight);
    if (plan.coverPose) {
        // Each weapon has a part-bank base, 62 full poses, five left
        // shoulder poses and three left standing reloads.
        constexpr unsigned stride=1+62+5+3;
        static_assert(sizeof(cover)/sizeof(cover[0])==4*stride);
        const auto* bank=cover+plan.weapon*stride;
        unsigned pose=plan.coverPose;
        // Right-facing rail poses reuse the standard shoulder crops
        // and standing reloads. Their reflections follow the full poses.
        const bool close=base>=14 && base<=16;
        const bool load=base==13 && beat>=2;
        if (pose<25 || pose>30 || (!close && !load))
            return (bank[0]<<16) | bank[pose];
        if (pose>=28) {
            const unsigned crop=base==16 && beat>=3 ? beat : base-14;
            return (bank[0]<<16) | bank[close ? 63+crop : 68+beat-2];
        }
    }
    if (base<7) {
        const unsigned step=base ? (base>=5 ? 5 : 1)+plan.gait : 0;
        return (4*plan.runnerView+plan.weapon) | (legs[9*plan.runnerView+step]<<8);
    }
    // 0 idle, 1 firing, 2..4 reaching, lifting and inserting.
    if (base==16 && beat>=3) base=19+(beat-3);
    if (base==13 && beat) base=20+beat;
    return actions[18*plan.weapon+base-7];
}

// Expand two independent sparse maps once. The inactive-bank cache and
// the screen-space repair pass both see the exact same 64 tile offsets.
struct Pose {
    uint16_t tile[64];
    explicit Pose(unsigned pair) {
        const unsigned bank=pair>>16;
        for (unsigned half=0;half<2;++half,pair>>=8) {
            const unsigned part=bank+(pair&255), start=starts[part];
            const auto* src=entries+start;
            for (int y=0;y<4;++y) {
                unsigned mask=masks[part*4+y];
                for (int x=0;x<8;++x,mask>>=1)
                    tile[half*32+8*y+x]=(mask&1) ? *src++ : 0;
            }
        }
    }
};

// Decode four pixels per store, directly to the back OBJ bank when uncut.
#ifdef SYS_GBA
TURN_CODE __attribute__((noinline))
#endif
GBA_OPTIMIZE("Os") static void unpack(unsigned offset,volatile uint16_t* dest) {
    if (offset&32768) {
        const auto* src=direct+16*(offset&32767);
        for (unsigned i=0;i<16;++i) dest[i]=src[i];
        return;
    }
    const auto* src=stream+4*offset;
    unsigned mask=src[0] | (src[1]<<8);
    src+=2;
    for (unsigned i=0;i<16;++i,mask>>=1) {
        unsigned word=0;
        if (mask&1) {
            const unsigned code=*src++;
            if (code<192) word=groups[code];
            else {
                const unsigned hi=code==255 ? *src++ : prefixes[code-192];
                word=(hi<<8)|*src++;
            }
        }
        dest[i]=word;
    }
}
}
