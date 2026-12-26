#pragma once
#include "game/generated/runner_art.gen.hpp"
#include "system/Optimize.hpp"
#include "Sprites.hpp"

namespace runner64 {
// aim_layout() stores both stances of each weapon in separate part banks.
// Reverse yaw before mirroring so moving right still moves the muzzle right.
GBA_COLD_CODE GBA_OPTIMIZE("Os")
static unsigned aimPose(unsigned base,const SpritePlan& plan,uint16_t* muzzleUV) {
    constexpr unsigned count=2*21+4*2*9+1;
    static_assert(sizeof(aimed)/sizeof(aimed[0])==6*(count+1));
    static_assert(sizeof(sockets)/sizeof(sockets[0])==3*count);
    const unsigned pose=plan.coverPose;
    const bool rail=pose>=25 && pose<=30;
    const bool left=rail ? pose>=28 : pose>=13 && pose<=24;
    const unsigned side=left ? pose-(rail ? 3 : 12) : pose;
    const int yaw=left ? -plan.yaw : plan.yaw;
    const int pitch=plan.pitch;
    const unsigned row=plan.raise<=4 || pitch<-170 ? 0 : pitch>170 ? 2 : 1;
    unsigned index;
    if (base==14 || base==15) {
        // The inward arc is longer. Four samples turn the gun across
        // the body, two more open up the profile on the near side.
        const unsigned column=yaw<-896 ? 0 : yaw<-640 ? 1 : yaw<-384 ? 2 :
                              yaw<-192 ? 3 : yaw>768 ? 6 : yaw>256 ? 5 : 4;
        index=21*plan.actionBeat + 7*row + column;
    } else if (side==25) {
        index=count-1;
    } else {
        // Standing, rail, lean and ground each have two 3x3 grids.
        const unsigned view=rail ? 1 : side==2 || side==3 ? 2 : side==9 || side==10 ? 3 : 0;
        const unsigned column=yaw<-427 ? 0 : yaw>427 ? 2 : 1;
        index=42 + 18*view + 9*plan.actionBeat + 3*row + column;
    }
    const unsigned kit=plan.weapon-1;
    const auto* bank=aimed+(2*kit+left)*(count+1);
    if (muzzleUV) *muzzleUV=sockets[kit*count+index]^(left ? 63 : 0);
    return (bank[0]<<16) | bank[1+index];
}

// The OAM marker contains only the original patch or aim crop (0..18).
// Keep the larger upper/lower combination out of the hardware tile field.
inline unsigned select(unsigned base, const SpritePlan& plan,uint16_t* muzzleUV=nullptr) {
    const unsigned beat=plan.actionBeat;
    if (plan.raise && plan.weapon && beat<2) return aimPose(base,plan,muzzleUV);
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
inline void unpack(unsigned offset,volatile uint16_t* dest) {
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
