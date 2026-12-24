#pragma once
#include "game/render/Buffers.hpp"
#ifdef SYS_GBA
#include "system/GBA.hpp"
#endif

// Read only the immutable prefix. Never read the pending DMA page.
inline const volatile uint16_t* residentActorTiles() {
#ifdef SYS_GBA
    return GBA::objVram();
#else
    return generated::assets::objTiles;
#endif
}

inline uint32_t* actorFragments(ObjFrame& page) {
#ifdef SYS_GBA
    (void)page;
    return frames::storage.live.fragments;
#else
    return page.words + page.wallWordCount;
#endif
}
