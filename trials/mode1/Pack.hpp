// Eight rays share a tile column in IWRAM stack space. Consecutive
// tile rows are adjacent in the column-major BG0 character layout.
TURN_CODE __attribute__((noinline)) GBA_OPTIMIZE("O3")
void pack(volatile uint16_t* out,const uint32_t* pixels) {
#ifdef BASELINE
    for (int y=0;y<160;++y) {
#pragma GCC unroll 2
        for (int x=0;x<2;++x) {
            unsigned a=*pixels++;
            a=(a|(a>>4))&0x00ff00ff;
            *out++=uint16_t(a|(a>>8));
        }
    }
#else
    // Bytes are in ray order 0,2,1,3. One shift folds the odd pixels
    // into the free high nibbles of the even pair. STRH discards the rest.
    unsigned count=40;
    asm volatile(
        "1:\n\t"
        "ldmia %[src]!, {r3-r10}\n\t"
        ".irp reg,r3,r4,r5,r6,r7,r8,r9,r10\n\t"
        "orr \\reg, \\reg, \\reg, lsr #12\n\t"
        "strh \\reg, [%[dst]], #2\n\t"
        ".endr\n\t"
        "subs %[count], %[count], #1\n\t"
        "bne 1b"
        : [src] "+r"(pixels), [dst] "+r"(out), [count] "+r"(count)
        :
        : "r3","r4","r5","r6","r7","r8","r9","r10","cc","memory");
#endif
}
#ifdef BASELINE
constexpr int lane(int i) { return i&7; }
#else
constexpr int lane(int i) { return (i&4) | ((i&1)<<1) | ((i&2)>>1); }
#endif

TURN_CODE __attribute__((noinline)) void clear(uint32_t* dst) {
#ifdef BASELINE
    __builtin_memset(dst,0,1280);
#else
    unsigned count=40;
    asm volatile(
        ".irp reg,r3,r4,r5,r6,r7,r8,r9,r10\n\t"
        "mov \\reg,#0\n\t"
        ".endr\n\t"
        "1:\n\t"
        "stmia %[dst]!, {r3-r10}\n\t"
        "subs %[count], %[count], #1\n\t"
        "bne 1b"
        : [dst] "+r"(dst), [count] "+r"(count)
        :
        : "r3","r4","r5","r6","r7","r8","r9","r10","cc","memory");
#endif
}
