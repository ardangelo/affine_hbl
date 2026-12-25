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
inline unsigned streamRunner(ObjFrame& frame, unsigned pose, unsigned rows) {
    using namespace runner64;
    constexpr unsigned first=256;
    static_assert(first+128<=generated::assets::shadowTile);
#ifdef SYS_GBA
    (void)frame;
    static uint8_t cached[2];
    static uint8_t visible[2];
    static unsigned front;
#ifdef RENDER_BENCHMARK
    const unsigned start=sys.timer2Data.read();
    unsigned written=0;
#endif
    if (cached[front]!=pose+1 || visible[front]!=rows) {
        front^=1;
        const int previous=cached[front]-1;
        const unsigned oldRows=previous<0 ? 64 : visible[front];
        auto* dst=GBA::objVram()+(first+64*front)*16;
        // Each row of eight tiles covers eight source rows, so the
        // tile index at the start of a row equals its source Y.
        const unsigned common=(rows<oldRows ? rows : oldRows)&~7u;
        for (unsigned i=0;i<common;++i) {
            const unsigned id=ids[pose][i];
            if (previous>=0 && id==ids[previous][i]) continue;
            const auto* src=tiles[id];
#pragma GCC unroll 16
            for (int j=0;j<16;++j) dst[i*16+j]=src[j];
#ifdef RENDER_BENCHMARK
            written+=32;
#endif
        }
        // Only visit the rows crossed by the clip. Initialize the whole
        // bank on first use, including the transparent region.
        constexpr unsigned blank=[] {
            for (unsigned i=0;i<sizeof(tiles)/sizeof(tiles[0]);++i) {
                unsigned ink=0;
                for (auto word:tiles[i]) ink|=word;
                if (!ink) return i;
            }
            return ~0u;
        }();
        const unsigned end=rows>oldRows ? rows : oldRows;
        for (unsigned top=common;top<end;top+=8) {
            const unsigned count=rows<=top ? 0 : rows>=top+8 ? 16 : 2*(rows-top);
            for (unsigned i=top;i<top+8;++i) {
                const unsigned id=ids[pose][i];
                if (previous>=0 && id==blank && ids[previous][i]==blank) continue;
                const auto* src=tiles[id];
                for (unsigned j=0;j<count;++j) dst[i*16+j]=src[j];
                for (unsigned j=count;j<16;++j) dst[i*16+j]=0;
#ifdef RENDER_BENCHMARK
                written+=32;
#endif
            }
        }
        cached[front]=pose+1;
        visible[front]=rows;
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
        for (unsigned j=0;j<8;++j)
            frame.portal.words[i*8+j]=(i&~7u)+j<rows ? tile[2*j] | (unsigned(tile[2*j+1])<<16) : 0;
    }
    return first;
#endif
}
