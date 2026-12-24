#pragma once

// The two renderer phases run consecutively. The multiboot linker
// places their code at the same IWRAM address with separate EWRAM
// load images. Interrupts, simulation and shared routines stay resident.
namespace renderCode {
#ifdef SYS_GBA
extern "C" {
extern unsigned __iwram_overlay_start[];
extern const unsigned __load_start_iwram0[], __load_stop_iwram0[];
extern const unsigned __load_start_iwram1[], __load_stop_iwram1[];
}

__attribute__((noipa, optimize("Os"))) inline void load(const unsigned* first,
                                                        const unsigned* end) {
    static const unsigned* current;
    if (current == first) return;
    current = first;
    auto* dst = __iwram_overlay_start;
    unsigned count = (unsigned(end) - unsigned(first)) / 4;
    while (count >= 8) {
        asm volatile("ldmia %0!, {r3-r10}\n\tstmia %1!, {r3-r10}"
                     : "+r"(first), "+r"(dst)
                     :
                     : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "memory");
        count -= 8;
    }
    while (count--)
        *dst++ = *first++;
}
inline void geometry() { load(__load_start_iwram0, __load_stop_iwram0); }
inline void actors() { load(__load_start_iwram1, __load_stop_iwram1); }
#else
inline void geometry() {}
inline void actors() {}
#endif
} // namespace renderCode
