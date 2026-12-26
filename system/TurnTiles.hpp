#pragma once
#include <stdint.h>

#ifdef SYS_GBA
namespace turns {
__attribute__((always_inline)) inline void packColumn(const uint32_t* src,uint32_t* dst,bool pair) {
    // Pack sixteen byte-sized ink indices into two tile rows.
    // Every other pair advances to the next 32x32 object bank.
    unsigned n=5;
    asm volatile(
        "1:\n"
        "ldmia %[src]!,{r4-r7}\n"
        ".irp reg,r4,r5,r6,r7\n"
        "orr \\reg,\\reg,\\reg,lsr #4\n"
        "and \\reg,\\reg,%[mask]\n"
        "orr \\reg,\\reg,\\reg,lsr #8\n"
        "mov \\reg,\\reg,lsl #16\n"
        ".endr\n"
        "orr r5,r5,r4,lsr #16\n"
        "orr r7,r7,r6,lsr #16\n"
        "cmp %[pair],#0\n"
        "str r5,[%[dst]]\n"
        "strne r5,[%[dst],#4]\n"
        "str r7,[%[dst],#32]\n"
        "strne r7,[%[dst],#36]\n"
        "sub %[n],%[n],#1\n"
        "tst %[n],#1\n"
        "addeq %[dst],%[dst],#64\n"
        "addne %[dst],%[dst],#1984\n"
        "cmp %[n],#0\n"
        "bne 1b"
        : [src] "+&r"(src), [dst] "+&r"(dst), [n] "+&r"(n)
        : [pair] "r"(unsigned(pair)), [mask] "r"(0x00ff00ffu)
        : "r4","r5","r6","r7","cc","memory");
}
}
#endif
