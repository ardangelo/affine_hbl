#pragma once
#include "ActorTiles.hpp"
#include "game/generated/runner_art.gen.hpp"
// The first eight Runner patches are animation-only. Inspection spawns
// cover (tile 400), outside both banks. No display page reads the bank
// being updated. The regular OAM publication selects the completed pose.
#if defined(SYS_GBA) && defined(RENDER_BENCHMARK)
extern "C" {
EWRAM_BSS volatile uint16_t runnerUpload[3];
}
#endif
inline unsigned streamRunner(ObjFrame& frame, unsigned pose) {
    using namespace runner64;
    constexpr unsigned first=256;
    static_assert(first+128<=generated::assets::shadowTile);
#ifdef SYS_GBA
    (void)frame;
    static uint8_t cached[2];
    static unsigned front;
#ifdef RENDER_BENCHMARK
    const unsigned start=sys.timer2Data.read();
    unsigned written=0;
#endif
    if (cached[front]!=pose+1) {
        front^=1;
        const int previous=cached[front]-1;
        auto* dst=GBA::objVram()+(first+64*front)*16;
        for (unsigned i=0;i<64;++i) {
            const unsigned id=ids[pose][i];
            if (previous>=0 && id==ids[previous][i]) continue;
            const auto* src=tiles[id];
#pragma GCC unroll 16
            for (int j=0;j<16;++j) dst[i*16+j]=src[j];
#ifdef RENDER_BENCHMARK
            written+=32;
#endif
        }
        cached[front]=pose+1;
    }
#ifdef RENDER_BENCHMARK
    runnerUpload[0]=written;
    runnerUpload[1]=sys.timer2Data.read()-start;
    runnerUpload[2]=pose;
#endif
    return first+64*front;
#else
    // Desktop pages retain their own immutable snapshot, including
    // when the next paint uses a different pose.
    frame.portal.firstTile=first;
    frame.portal.view=PortalFrame::Runner;
    for (unsigned i=0;i<64;++i) {
        const auto* tile=tiles[ids[pose][i]];
        for (int j=0;j<8;++j) frame.portal.words[i*8+j]=tile[2*j] | (unsigned(tile[2*j+1])<<16);
    }
    return first;
#endif
}
