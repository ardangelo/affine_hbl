#pragma once
#include "Elbow.hpp"
#include "system/Optimize.hpp"

// Project runs of identical scenery spans onto the 64x64 source.
// Cover a shared source texel if any of its destination pixels are
// blocked. This keeps a magnified edge from bleeding across the jamb.
struct RunnerClip {
    uint8_t top[64], bottom[64];
    bool clear;
};
TURN_CODE GBA_OPTIMIZE("Os") __attribute__((noinline))
static void projectClip(RunnerClip& clip,int x,int y,int a,int d) {
    auto& clear=clip.clear;
    auto& top=clip.top;
    auto& bottom=clip.bottom;
    const auto* spans=turns::elbow::runner;
    clear=true;
    const int end=x+64<240 ? (x+65)/2 : 120;
    for (int i=x>64 ? (x-64)/2 : 0;i<end;) {
        const auto span=spans[i];
        int j=i+1;
        while (j<end && spans[j].top==span.top && spans[j].bottom==span.bottom) ++j;
        if (span.top || span.bottom!=80) {
            if (clear) {
                clear=false;
                for (int k=0;k<64;++k) { top[k]=0; bottom[k]=64; }
            }
            const int start=32+(((2*i-x)*a)>>8);
            const int stop=33+(((2*j-1-x)*a)>>8);
            const int first=span.top ? 33+(((2*span.top-1-y)*d)>>8) : 0;
            const int last=span.bottom==80 ? 64 : 32+(((2*span.bottom-y)*d)>>8);
            for (int k=start<0 ? 0 : start;k<stop && k<64;++k) {
                if (first>top[k]) top[k]=first>64 ? 64 : first;
                if (last<bottom[k]) bottom[k]=last<0 ? 0 : last;
            }
        }
        i=j;
    }
}
