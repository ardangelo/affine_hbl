#pragma once
#include "game/generated/runner_art.gen.hpp"
#include "system/Optimize.hpp"

namespace runner64 {
inline constexpr unsigned poseCount=sizeof(starts)/sizeof(starts[0]);

// Expand only the current sparse map. Offsets double as VRAM cache keys.
struct Pose {
    uint16_t tile[64];
    explicit Pose(unsigned index) {
        const auto* src=entries+starts[index];
        for (int y=0;y<8;++y) {
            unsigned mask=masks[index*8+y];
            for (int x=0;x<8;++x,mask>>=1)
                tile[8*y+x]=(mask&1) ? *src++ : 0;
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
