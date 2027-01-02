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

__attribute__((noipa, optimize("Os"))) inline void copy(const unsigned* first,
                                                        const unsigned* end, unsigned* dst) {
    // Allow HBlank transfers to preempt the code copy. A long DMA3
    // burst during visible scanlines disrupts affine rows on NO$GBA.
    // Compare addresses against the last full burst. The linker gives
    // word-aligned EWRAM images, with no padding available at the end.
#if defined(SHOP_CARTRIDGE) && defined(SHOP_GAME) && !defined(SHOP_EXPOSURE)
    // Reduce taken branches on the large overlays, keeping the same
    // maximum interrupt latency and retaining the short final burst.
    const unsigned blockEnd = unsigned(end) - 40 * sizeof(unsigned);
    if (unsigned(first) <= blockEnd) {
        asm volatile("1:\n\t"
                     "ldmia %0!, {r2-r11}\n\t"
                     "stmia %1!, {r2-r11}\n\t"
                     "ldmia %0!, {r2-r11}\n\t"
                     "stmia %1!, {r2-r11}\n\t"
                     "ldmia %0!, {r2-r11}\n\t"
                     "stmia %1!, {r2-r11}\n\t"
                     "ldmia %0!, {r2-r11}\n\t"
                     "stmia %1!, {r2-r11}\n\t"
                     "cmp %0, %2\n\t"
                     "bls 1b"
                     : "+&r"(first), "+&r"(dst)
                     : "r"(blockEnd)
                     : "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "cc", "memory");
    }
#endif
    const unsigned lastBurst = unsigned(end) - 10 * sizeof(unsigned);
    if (unsigned(first) <= lastBurst) {
        asm volatile("1:\n\t"
                     "ldmia %0!, {r2-r11}\n\t"
                     "stmia %1!, {r2-r11}\n\t"
                     "cmp %0, %2\n\t"
                     "bls 1b"
                     : "+&r"(first), "+&r"(dst)
                     : "r"(lastBurst)
                     : "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "cc", "memory");
    }
    while (first != end)
        *dst++ = *first++;
}
inline const unsigned* current;
__attribute__((noipa, optimize("Os"))) inline void load(const unsigned* first,
                                                        const unsigned* end) {
    if (current == first) return;
    current = first;
    copy(first, end, __iwram_overlay_start);
}
#if defined(SHOP_CARTRIDGE) && defined(SHOP_GAME)
extern "C" unsigned __play_actors[], __contacts_start[];
extern "C" const unsigned __load_play_actors[], __load_contacts[];
extern "C" const unsigned __load_start_iwram9[], __load_stop_iwram9[];
// The inspection projection and gameplay helpers share the prefix.
// Solo skips the partner and still loads the contact code and stubs.
inline void playActors(bool partner) {
    const auto* first = partner ? __load_start_iwram9 : __load_contacts;
    if (current == first) return;
    current = first;
    copy(first, __load_stop_iwram9, partner ? __iwram_overlay_start : __contacts_start);
    copy(__load_play_actors, __load_stop_iwram1, __play_actors);
}
#endif
inline void geometry() { load(__load_start_iwram0, __load_stop_iwram0); }
inline void actors() { load(__load_start_iwram1, __load_stop_iwram1); }
#else
inline void geometry() {}
inline void actors() {}
#endif
} // namespace renderCode
