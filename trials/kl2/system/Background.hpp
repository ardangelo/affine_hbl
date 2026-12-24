#pragma once
#include "system/BackgroundTiles.hpp"
#include "system/Optimize.hpp"

namespace shop {
// Visible scanout contends with random VRAM reads. Mirror the occupied
// prefix of each immutable character block once, before the first flip.
// The four-room trial can only afford to mirror the tilemap. Its sampler
// reads immutable character bytes directly and budgets for the extra time.
struct Layout {
    unsigned start[5]{};
    constexpr Layout() {
        using generated::assets::tiles;
        for (unsigned i = 0; i < 4; ++i) {
            unsigned n = 16384;
            while (n && (i*16384+n > sizeof(tiles) || !tiles[i*16384+n-1])) --n;
            start[i+1] = start[i] + ((n+63)&~63u);
        }
    }
};
constexpr Layout layout{};
// Trailing all-zero tile rows only address the transparent tile.
constexpr unsigned mapRows() {
    using namespace generated::assets;
    unsigned rows = affineMapSize;
    if constexpr (KL2_CHAIN) {
        unsigned n = sizeof(tilemap);
        while (n && !tilemap[n-1]) --n;
        rows = (n + affineMapSize - 1) / affineMapSize;
    }
    return rows;
}
#ifdef SYS_GBA
EWRAM_BSS alignas(4) static uint8_t mirror[KL2_CHAIN ? 1 : layout.start[4]];
EWRAM_BSS alignas(4) static uint8_t cells[mapRows() * generated::assets::affineMapSize];
GBA_COLD_CODE void initialize() {
    const auto saved = GBA::dispControl.read();
    GBA::dispControl.writeRaw(saved | (1<<7));
    const auto copy = [](uint8_t* out, const volatile uint16_t* in, unsigned n) {
        for (unsigned i = 0; i < n/4; ++i)
            reinterpret_cast<uint32_t*>(out)[i] = reinterpret_cast<const volatile uint32_t*>(in)[i];
    };
    if constexpr (!KL2_CHAIN) for (int i = 0; i < 4; ++i)
        copy(mirror + layout.start[i], GBA::charBase0() + i*8192, layout.start[i+1]-layout.start[i]);
    copy(cells, GBA::screenBase30(), sizeof(cells));
    GBA::dispControl.writeRaw(saved);
}
#else
void initialize() {}
constexpr auto& cells = generated::assets::tilemap;
#endif

inline auto blockPixels(unsigned block) {
#if defined(SYS_GBA) && KL2_CHAIN
    return reinterpret_cast<const volatile uint8_t*>(GBA::charBase0() + block*8192);
#elif defined(SYS_GBA)
    return mirror + layout.start[block];
#else
    return generated::assets::tiles + block*16384;
#endif
}
}
