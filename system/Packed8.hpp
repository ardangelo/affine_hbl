#pragma once
#include <stdint.h>

namespace turns {
// The left two tile columns of each bottom square share an array
// with the next square. All offsets are in 32-bit words.
constexpr int columnOffset(int x) { return (x>>3)*64+(x&7)*2; }
constexpr int lowerOffset(int x) { return 1920-((x>>5)&1)*224-(x>>6)*256; }
__attribute__((always_inline)) constexpr int bandOffset(int y,int lower) {
    return (y>=64 ? lower : (y>>5)*960)+((y>>3)&3)*16;
}
__attribute__((always_inline)) inline void packColumn(const uint32_t* src,uint32_t* dst,int lower,bool pair) {
    // Each eight-byte row is already in OBJ 8bpp order. Peripheral
    // columns duplicate the same sample at the adjacent tile row.
#ifdef SYS_GBA
    // Five groups of sixteen samples. The second half of each
    // 32-row band advances another 3,584 bytes to the next band.
    unsigned n=5;
    asm volatile(
        "1:\n"
        "cmp %[pair],#0\n"
        "ldmia %[src]!,{r4-r7}\n"
        "stmia %[dst]!,{r4-r5}\n"
        "stmneia %[dst],{r4-r5}\n"
        "add ip,%[dst],#56\n"
        "stmia ip!,{r6-r7}\n"
        "stmneia ip,{r6-r7}\n"
        "add %[dst],%[dst],#120\n"
        "tst %[n],#1\n"
        "addeq %[dst],%[dst],#3584\n"
        "cmp %[n],#2\n"
        "addeq %[dst],%[dst],%[lower],lsl #2\n"
        "subs %[n],%[n],#1\n"
        "bne 1b\n"
        : [src] "+&r"(src), [dst] "+&r"(dst), [n] "+&r"(n)
        : [pair] "r"(unsigned(pair)), [lower] "r"(lower-1920)
        : "r4","r5","r6","r7","ip","cc","memory");
#else
    for (int j=0;j<10;++j) {
        const int index=bandOffset(j*8,lower);
        dst[index]=src[2*j];
        dst[index+1]=src[2*j+1];
        if (pair) {
            dst[index+2]=src[2*j];
            dst[index+3]=src[2*j+1];
        }
    }
#endif
}
}
