#pragma once
#include <stdint.h>

namespace turns {
constexpr int columnOffset(int x) { return (x>>3)*64+(x&7)*2; }
__attribute__((always_inline)) constexpr int lowerOffset(int x) { return 1920-((x>>5)&1)*224-(x>>6)*256; }
__attribute__((always_inline)) constexpr int bandOffset(int y,int lower) {
    return (y>=64 ? lower : (y>>5)*960)+((y>>3)&3)*16;
}

// Match the three bands of four transposed OBJ squares, including
// the interleaved short bottom squares and the cropped right edge.
constexpr bool validPacking() {
    bool used[304*8]{};
    for (unsigned i=0;i<120;++i) {
        for (unsigned y=0;y<80;y+=8) {
            const unsigned j=i>>5;
            const unsigned tile=y<64 ? (y>>5)*120+j*32 : 240+(j/2)*32+(j&1)*4;
            const unsigned at=columnOffset(i)+bandOffset(y,lowerOffset(i));
            if (at!=tile*8+columnOffset(i&31)+((y>>3)&3)*16) return false;
            if (at+1>=304*8 || used[at] || used[at+1]) return false;
            used[at]=used[at+1]=true;
        }
    }
    return true;
}
static_assert(validPacking());

__attribute__((always_inline)) inline void packColumn(const uint32_t* src,uint32_t* dst,int lower) {
    // Write both halves of a colour ray together, then let the
    // profile writer adjust just the pixels crossed by a plane.
#ifdef SYS_GBA
#define STORE_TWO_ROWS \
        "ldmia %[src]!,{r4-r7}\n" \
        "stmia %[dst]!,{r4-r5}\n" \
        "stmia %[dst],{r4-r5}\n" \
        "add ip,%[dst],#56\n" \
        "stmia ip!,{r6-r7}\n" \
        "stmia ip,{r6-r7}\n"
    asm volatile(
        STORE_TWO_ROWS "add %[dst],%[dst],#120\n"
        STORE_TWO_ROWS "add %[dst],%[dst],%[pitch]\n"
        STORE_TWO_ROWS "add %[dst],%[dst],#120\n"
        STORE_TWO_ROWS "add %[dst],%[dst],%[lower]\n"
        STORE_TWO_ROWS
        : [src] "+&r"(src), [dst] "+&r"(dst)
        : [lower] "r"(4*(lower-960)-136), [pitch] "r"(4*960-136)
        : "r4","r5","r6","r7","ip","cc","memory");
#undef STORE_TWO_ROWS
#else
    for (int j=0;j<10;++j) {
        const int index=(j>=8 ? lower : (j>>2)*960)+(j&3)*16;
        dst[index]=src[2*j];
        dst[index+1]=src[2*j+1];
        dst[index+2]=src[2*j];
        dst[index+3]=src[2*j+1];
    }
#endif
}
}
