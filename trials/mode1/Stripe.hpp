// Q26 accumulator. Enter the first unrolled group partway through so
// a short lintel pays no scalar tail loop. count is strictly positive.
TURN_CODE __attribute__((noinline)) void stripe(uint8_t* dst, const uint8_t* src,
                                               unsigned v,unsigned dv,int count) {
#ifdef FLOOR
    asm volatile("" : : "r"(src),"r"(dst),"r"(v),"r"(dv),"r"(count) : "memory");
#elif defined(BASELINE)
    while (count>=8) {
#pragma GCC unroll 8
        for (int j=0;j<8;++j,v+=dv) dst[j*8]=src[v>>26];
        dst+=64;
        count-=8;
    }
    for (int j=0;j<count;++j,v+=dv) dst[j*8]=src[v>>26];
#else
    unsigned skip=(-count)&15;
    count+=skip;
    asm volatile(
        "add pc, pc, %[skip], lsl #2\n\t"
        "nop\n\t"
        "1:\n\t"
        ".rept 16\n\t"
        "ldrb ip, [%[src], %[v], lsr #26]\n\t"
        "add %[v], %[v], %[dv]\n\t"
        "strb ip, [%[dst]], #8\n\t"
        ".endr\n\t"
        "subs %[count], %[count], #16\n\t"
        "bgt 1b"
        : [dst] "+&r"(dst), [v] "+&r"(v), [count] "+&r"(count)
        : [src] "r"(src), [dv] "r"(dv), [skip] "r"(3*skip)
        : "ip","cc","memory");
#endif
}
