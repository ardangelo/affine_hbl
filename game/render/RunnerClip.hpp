#pragma once
#include "Elbow.hpp"
#include "RunnerArt.hpp"
#include "system/ActorTiles.hpp"
#include "system/Optimize.hpp"

// Project runs of identical scenery spans onto the 64x64 source.
// Clear split texels in the affine pass. Recover their visible pixels
// separately on the screen grid, keeping the occluded pixels clear.
struct RunnerClip {
    uint8_t top[64], bottom[64];
    bool clear;
#ifdef SHOP_TEAM
    const uint8_t* silhouette = nullptr;
#endif
};
#if defined(SYS_GBA) && !defined(SHOP_LONGPLAY)
__attribute__((target("thumb")))
#endif
RUNNER_CODE GBA_OPTIMIZE("Os") __attribute__((noinline))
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
            // A negative horizontal OBJ scale visits source columns in reverse.
            const int l=32+(((2*i-x)*a)>>8);
            const int r=32+(((2*j-1-x)*a)>>8);
            const int start=a<0 ? r : l;
            const int stop=1+(a<0 ? l : r);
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

// Walk inward from each edge only until the affine sprite takes over.
// Scan left to right so each tile row needs just one live destination.
#if defined(SYS_GBA) && defined(SHOP_TEAM) && !defined(SHOP_LONGPLAY)
RUNNER_CODE GBA_OPTIMIZE("O2") __attribute__((noinline,target("arm")))
#else
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
RUNNER_CODE GBA_OPTIMIZE("Os") __attribute__((noinline))
#endif
static void repairRunner(ObjFrame& page,const runner64::Pose& map,const RunnerClip& clip,
                         int x,int y,int a,int d,int step,unsigned reserved) {
    // High byte holds the tile column plus one. Low byte indexes the
    // shared fragment stream. Allocate only for nontransparent ink.
    static_assert(FragmentWords/8<=256);
    uint16_t slots[160/8]{};
    auto* words=actorFragments(page);
    unsigned lastTile=~0u;
    uint16_t source[16];
    // Reject a whole source strip when all its nonempty tiles are inside
    // the aperture. At a rail, usually only the hand or foot needs repair.
    unsigned clipped=0;
#ifdef SHOP_TEAM
    if (clip.silhouette) clipped=255;
    else
#endif
    for (unsigned col=0;col<8;++col) {
        unsigned lo=0, hi=64;
        for (unsigned i=8*col;i<8*col+8;++i) {
            if (clip.top[i]>lo) lo=clip.top[i];
            if (clip.bottom[i]<hi) hi=clip.bottom[i];
        }
        for (unsigned row=0;row<64;row+=8) {
            if ((row<lo || row+8>hi) && map.key(row+col)) {
                clipped|=1u<<col;
                break;
            }
        }
    }
    if (!clipped) return;
#if defined(SYS_GBA) && defined(SHOP_TEAM) && !defined(SHOP_LONGPLAY)
    // Skip transparent padding above and below the 64-texel cell.
    // Round inward on the same sample grid as the clipping walk.
    const int reach=d>128 ? int(udiv(8192,d)) : 64;
    const int height=d>128 ? reach+(reach*d<8192) : 64;
#endif
    for (int sx=x<64 ? 0 : x-64; sx<x+64 && sx<240; sx+=step) {
        const int u=32+(((sx-x)*a)>>8);
        if (unsigned(u)>=64 || !(clipped & (1u<<(u/8)))) continue;
#ifdef SHOP_TEAM
        if (clip.silhouette && !clip.top[u] && clip.bottom[u]>=clip.silhouette[u]) continue;
#endif
        const auto span=turns::elbow::runner[sx/2];
        int first=2*span.top, end=2*span.bottom;
        if (first<y-64) first=y-64;
        if (end>y+64) end=y+64;
#if defined(SYS_GBA) && defined(SHOP_TEAM) && !defined(SHOP_LONGPLAY)
        if (first<y-reach) first=y-reach+((first-y+reach)&(step-1));
        if (end>y+height) end=y+height+((end-y-height)&(step-1));
#endif
        if (first>=end) continue;
        for (int edge=0;edge<2;++edge) {
            if (edge ? clip.bottom[u]==64 : !clip.top[u]) continue;
            for (int sy=edge ? end-step : first; sy>=first && sy<end; sy+=edge ? -step : step) {
                const int v=32+(((sy-y)*d)>>8);
                if (edge ? v<clip.bottom[u] : v>=clip.top[u]) break;
                if (unsigned(v)>=64) continue;
                const auto tile=map.key((v/8)*8+u/8);
                if (!tile) continue;
                if (tile!=lastTile) {
                    runner64::unpack(tile,source);
                    lastTile=tile;
                }
                unsigned ink=(source[(v&7)*2+((u&7)>>2)]>>((u&3)*4))&15;
                if (!ink) continue;
                const unsigned tag=(sx/8+1)<<8;
                auto& slot=slots[sy/8];
                if (slot<tag) {
                    const unsigned offset=page.fragmentWords;
                    // If a full OBJ row, tile stream or HUD reservation
                    // prevents repair, the conservative mask still holds.
                    if (!reserveRunnerEdge(page,sx&~7,sy&~7,reserved)) return;
                    slot=tag+offset/8;
                    for (int k=0;k<8;++k) words[offset+k]=0;
                }
                auto* row=words+8*(slot&255)+(sy&7);
                ink<<=(sx&7)*4;
                if (step==2) {
                    ink|=ink<<4;
                    row[1]|=ink;
                }
                *row|=ink;
            }
        }
    }
}
