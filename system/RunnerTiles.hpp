#pragma once
#include "ActorTiles.hpp"
#include "game/render/RunnerClip.hpp"
#include "game/generated/runner_art.gen.hpp"
// The first eight Runner patches are animation-only. Inspection spawns
// cover (tile 400), outside both banks. No display page reads the bank
// being updated. The regular OAM publication selects the completed pose.
#if defined(SYS_GBA) && defined(RENDER_BENCHMARK)
#include "System.hpp"
extern "C" {
EWRAM_BSS volatile uint16_t runnerUpload[3];
}
#endif
RUNNER_CODE GBA_OPTIMIZE("Os") __attribute__((noinline))
static unsigned streamRunner(ObjFrame& frame, [[maybe_unused]] unsigned pose, const runner64::Pose& map, const RunnerClip& clip) {
    using namespace runner64;
    constexpr unsigned first=RunnerTile;
    static_assert(first+128<=generated::assets::shadowTile);
#ifdef SYS_GBA
    (void)frame;
    // The compact dictionary has fewer than 65535 tiles, including the
    // direct support region. Zero is reserved for an invalid cache line.
#ifdef RUNNER_DUAL_ART
    static_assert(sizeof(runner64::direct)/32+sizeof(runner64::tileOffsets)/2<=65535);
#endif
    static EWRAM_BSS uint16_t cached[2][64];
    static EWRAM_BSS unsigned front;
#ifdef RENDER_BENCHMARK
    const unsigned start=sys.timer2Data.read();
    unsigned written=0;
#endif
    front^=1;
    auto* dst=GBA::objVram()+(first+64*front)*16;
#else
    frame.portal.firstTile=first;
    frame.portal.view=PortalFrame::Runner;
#endif
    constexpr unsigned blank=0;
#ifdef SYS_GBA
    // A full shoulder change touches much of the sprite in a single tic.
    // Visit contiguous cache entries while the clip mask is empty.
    if (clip.clear) {
        for (unsigned i=0;i<64;++i) {
            const unsigned key=map.key(i);
            if (cached[front][i]==key+1) continue;
            cached[front][i]=key+1;
            unpack(key,dst+i*16);
#ifdef RENDER_BENCHMARK
            written+=32;
#endif
        }
    } else
#endif
    for (unsigned col=0; col<8; ++col) {
        const auto* top=clip.top+8*col;
        const auto* bottom=clip.bottom+8*col;
        // Each nibble switches on at its top and off at its bottom.
        // Most strips have one flat edge, needing only a row test.
        uint32_t change[65];
        unsigned lo=0,hi=64;
        bool mixed=false;
        if (!clip.clear) {
            lo=top[0];
            hi=bottom[0];
            for (int k=1;k<8;++k)
                if (top[k]!=lo || bottom[k]!=hi) { mixed=true; break; }
            if (mixed) {
                for (auto& v:change) v=0;
                for (int k=0;k<8;++k) if (top[k]<bottom[k]) {
                    const unsigned bit=15u<<(4*k);
                    change[top[k]]|=bit;
                    change[bottom[k]]|=bit;
                }
            }
        }
        unsigned bits=0;
        for (unsigned row=0;row<64;row+=8) {
            const unsigned i=row+col;
#if defined(SHOP_CARTRIDGE) && defined(RUNNER_DUAL_ART)
            // A mixed strip can still contain eight wholly visible or
            // invisible rows. Reuse their native tile IDs in both banks.
            unsigned uniform=mixed ? (bits^change[row]) : 0;
            if (mixed) {
                unsigned delta=0;
#pragma GCC unroll 7
                for (int j=1;j<8;++j) delta|=change[row+j];
                if (delta) uniform=1;
            }
            const bool hidden=mixed ? !uniform : (row>=hi || row+8<=lo);
            const unsigned id=hidden ? blank : map.key(i);
            const bool partial=id!=blank && (mixed ? uniform!=~0u : row<lo || row+8>hi);
            if (mixed && !partial) {
                if (uniform!=1) bits=uniform;
                else for (unsigned j=0;j<8;++j) bits^=change[row+j];
            }
#else
            const bool hidden=!mixed && (row>=hi || row+8<=lo);
            const unsigned id=hidden ? blank : map.key(i);
            const bool partial=id!=blank && (mixed || row<lo || row+8>hi);
            // Blank tiles still advance the mask for the next tile.
            if (mixed && !partial)
                for (unsigned j=0;j<8;++j) bits^=change[row+j];
#endif
#ifdef SYS_GBA
            // A partial tile has no reusable dictionary ID.
            if (!partial && cached[front][i]==id+1) continue;
            cached[front][i]=partial ? 0 : id+1;
#ifdef RENDER_BENCHMARK
            written+=32;
#endif
            if (!partial) {
                unpack(id,dst+i*16);
                continue;
            }
#endif
            uint16_t src[16];
            unpack(id,src);
            for (unsigned j=0;j<8;++j) {
                unsigned mask=~0u;
                if (partial) mask=mixed ? (bits^=change[row+j]) :
                    (row+j>=lo && row+j<hi ? ~0u : 0);
#ifdef SYS_GBA
                dst[i*16+2*j]=src[2*j]&mask;
                dst[i*16+2*j+1]=src[2*j+1]&(mask>>16);
#else
                frame.portal.words[i*8+j]=(src[2*j] | (unsigned(src[2*j+1])<<16))&mask;
#endif
            }
        }
    }
#ifdef SYS_GBA
#ifdef RENDER_BENCHMARK
    runnerUpload[0]=written;
    runnerUpload[1]=sys.timer2Data.read()-start;
    // Record the selected upper map for full bodies. Split unarmed
    // cartridge poses still use both bytes of the local half pair.
#ifdef RUNNER_DUAL_ART
    runnerUpload[2]=(pose>>16)>=bodyBase[0] ? pose>>16 : pose;
#elif defined(SHOP_LONGPLAY)
    runnerUpload[2]=(pose>>16)+(pose&255);
#else
    runnerUpload[2]=pose;
#endif
#endif
    return first+64*front;
#else
    return first;
#endif
}
