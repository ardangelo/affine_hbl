#pragma once
#include "system/BackgroundTiles.hpp"
#include "system/RenderCode.hpp"
#include "system/Optimize.hpp"

namespace turns {
#ifdef TURN_CACHE_PADDING
constexpr bool cached = true;
#else
constexpr bool cached = false;
#endif
// The uncached sampler mirrors both tile and map data during setup.
// Cached turns budget for reading both directly from immutable VRAM.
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
    if constexpr (cached) {
        unsigned n = sizeof(tilemap);
        while (n && !tilemap[n-1]) --n;
        rows = (n + affineMapSize - 1) / affineMapSize;
    }
    return rows;
}
#if defined(SYS_GBA) && defined(TURN_CACHE_PADDING)
inline auto cellData() { return reinterpret_cast<const volatile uint8_t*>(GBA::screenBase30()); }
void initialize() {}
#elif defined(SYS_GBA)
EWRAM_BSS alignas(4) static uint8_t mirror[layout.start[4]];
EWRAM_BSS alignas(4) static uint8_t cells[mapRows() * generated::assets::affineMapSize];
inline auto cellData() { return cells; }
GBA_COLD_CODE void initialize() {
    const auto saved = GBA::dispControl.read();
    GBA::dispControl.writeRaw(saved | (1<<7));
    const auto copy = [](uint8_t* out, const volatile uint16_t* in, unsigned n) {
        for (unsigned i = 0; i < n/4; ++i)
            reinterpret_cast<uint32_t*>(out)[i] = reinterpret_cast<const volatile uint32_t*>(in)[i];
    };
    for (int i = 0; i < 4; ++i)
        copy(mirror + layout.start[i], GBA::charBase0() + i*8192, layout.start[i+1]-layout.start[i]);
    copy(cells, GBA::screenBase30(), sizeof(cells));
    GBA::dispControl.writeRaw(saved);
}
#else
void initialize() {}
inline auto cellData() { return generated::assets::tilemap; }
#endif

inline auto blockPixels(unsigned block) {
#if defined(SYS_GBA) && defined(TURN_CACHE_PADDING)
    return reinterpret_cast<const volatile uint8_t*>(GBA::charBase0() + block*8192);
#elif defined(SYS_GBA)
    return mirror + layout.start[block];
#else
    return generated::assets::tiles + block*16384;
#endif
}
// The turn sampler borrows the same execution address as geometry and actors.
// Load from resident code only. All calls inside this phase stay in the
// same overlay or use resident helpers, including during interrupts.
#if defined(TURN_CACHE_PADDING) && defined(SYS_GBA)
extern "C" const unsigned __load_start_iwram2[], __load_stop_iwram2[];
#define TURN_CODE __attribute__((section(".iwram2")))
inline void loadTurn() { renderCode::load(__load_start_iwram2, __load_stop_iwram2); }
#else
#define TURN_CODE
inline void loadTurn() {}
#endif

} // namespace turns
