#pragma once

// The two renderer phases run consecutively. The multiboot linker
// places their code at the same IWRAM address with separate EWRAM
// load images. Interrupts, simulation and shared routines stay resident.
#ifdef SHOP_LONGPLAY
#include "GBA.hpp"
#endif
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
#ifdef SHOP_LONGPLAY
    // No window stream in this view. DMA0..2 retain priority over the
    // short DMA3 code copy. Isolate its setup from VBlank rearming.
    const auto irq=GBA::irqMaster.read();
    GBA::irqMaster.writeRaw(0);
    GBA::dma3Control.writeRaw(0);
    GBA::dma3Source.writeRaw(uintptr_t(first));
    GBA::dma3Destination.writeRaw(uintptr_t(dst));
    GBA::dma3Control.writeRaw(tonc::DMA_NOW_32 | ((uintptr_t(end)-uintptr_t(first))>>2));
    asm volatile("nop; nop" ::: "memory");
    GBA::irqMaster.writeRaw(irq);
#else
    // Compare addresses against the last full burst. The linker gives
    // word-aligned EWRAM images, with no padding available at the end.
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
#endif
}
inline void geometry() { load(__load_start_iwram0, __load_stop_iwram0); }
inline void actors() { load(__load_start_iwram1, __load_stop_iwram1); }
#else
inline void geometry() {}
inline void actors() {}
#endif
} // namespace renderCode
