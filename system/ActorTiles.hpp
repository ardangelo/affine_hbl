#pragma once
#include "game/generated/demo_assets.gen.hpp"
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
