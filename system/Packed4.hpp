#pragma once
#include <stdint.h>

#ifdef SYS_GBA
namespace turns {
__attribute__((always_inline)) inline void packColumn(const uint32_t* src,uint32_t* dst,bool pair) {
    // Pack sixteen byte-sized ink indices into two tile rows.
    // Every other pair advances to the next 32x32 object bank.
    // Keep every instruction visible to GCC's literal pool placement.
    // An assembler .irp understates the length of the enclosing raster.
    unsigned n=5;
    asm volatile(
        "cmp %[pair],#0\n"
        "1:\n"
        "ldmia %[src]!,{r4-r7}\n"
        "orr r4,r4,r4,lsr #4\n"
        "and r4,r4,%[mask]\n"
        "orr r4,r4,r4,lsr #8\n"
        "mov r4,r4,lsl #16\n"
        "orr r5,r5,r5,lsr #4\n"
        "and r5,r5,%[mask]\n"
        "orr r5,r5,r5,lsr #8\n"
        "mov r5,r5,lsl #16\n"
        "orr r6,r6,r6,lsr #4\n"
        "and r6,r6,%[mask]\n"
        "orr r6,r6,r6,lsr #8\n"
        "mov r6,r6,lsl #16\n"
        "orr r7,r7,r7,lsr #4\n"
        "and r7,r7,%[mask]\n"
        "orr r7,r7,r7,lsr #8\n"
        "mov r7,r7,lsl #16\n"
        "orr r5,r5,r4,lsr #16\n"
        "orr r7,r7,r6,lsr #16\n"
        "str r5,[%[dst]]\n"
        "strne r5,[%[dst],#4]\n"
        "str r7,[%[dst],#32]\n"
        "strne r7,[%[dst],#36]\n"
        "add %[dst],%[dst],#64\n"
        "subs %[n],%[n],#2\n"
        "ble 2f\n"
        "cmp %[pair],#0\n"
        "ldmia %[src]!,{r4-r7}\n"
        "orr r4,r4,r4,lsr #4\n"
        "and r4,r4,%[mask]\n"
        "orr r4,r4,r4,lsr #8\n"
        "mov r4,r4,lsl #16\n"
        "orr r5,r5,r5,lsr #4\n"
        "and r5,r5,%[mask]\n"
        "orr r5,r5,r5,lsr #8\n"
        "mov r5,r5,lsl #16\n"
        "orr r6,r6,r6,lsr #4\n"
        "and r6,r6,%[mask]\n"
        "orr r6,r6,r6,lsr #8\n"
        "mov r6,r6,lsl #16\n"
        "orr r7,r7,r7,lsr #4\n"
        "and r7,r7,%[mask]\n"
        "orr r7,r7,r7,lsr #8\n"
        "mov r7,r7,lsl #16\n"
        "orr r5,r5,r4,lsr #16\n"
        "orr r7,r7,r6,lsr #16\n"
        "str r5,[%[dst]]\n"
        "strne r5,[%[dst],#4]\n"
        "str r7,[%[dst],#32]\n"
        "strne r7,[%[dst],#36]\n"
        "add %[dst],%[dst],#1984\n"
        "b 1b\n"
        "2:\n"
        : [src] "+&r"(src), [dst] "+&r"(dst), [n] "+&r"(n)
        : [pair] "r"(unsigned(pair)), [mask] "r"(0x00ff00ffu)
        : "r4","r5","r6","r7","cc","memory");
}
}
#endif
