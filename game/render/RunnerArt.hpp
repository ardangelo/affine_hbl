#pragma once
#include "game/generated/runner_art.gen.hpp"
#include "system/Optimize.hpp"
#include "Sprites.hpp"

namespace runner64 {
// The OAM marker contains only the original patch or aim crop (0..18).
// Keep the larger upper/lower combination out of the hardware tile field.
inline unsigned select(unsigned base, const SpritePlan& plan) {
    if (base<7) {
        const unsigned step=base ? (base>=5 ? 5 : 1)+plan.gait : 0;
        return (4*plan.runnerView+plan.weapon) | (legs[9*plan.runnerView+step]<<8);
    }
    // 0 idle, 1 firing, 2..4 reaching, lifting and inserting.
    const unsigned beat=plan.actionBeat;
    if (base==16 && beat>=3) base=19+(beat-3);
    if (base==13 && beat) base=20+beat;
    return actions[18*plan.weapon+base-7];
}

// Expand two independent sparse maps once. The inactive-bank cache and
// the screen-space repair pass both see the exact same 64 tile offsets.
struct Pose {
    uint16_t tile[64];
    explicit Pose(unsigned pair) {
        for (unsigned half=0;half<2;++half,pair>>=8) {
            const unsigned part=pair&255, start=starts[part];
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
    const auto* src=stream+offset;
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
