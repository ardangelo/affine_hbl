#pragma once
#include "game/generated/demo_assets.gen.hpp"
#ifdef SYS_GBA
#include "system/GBA.hpp"
#endif

#ifdef SHOP_LONGPLAY
// Immutable after boot. Writes always use the halfword tile decoder.
inline const uint8_t* wallStripe(unsigned offset) {
#ifdef SYS_GBA
    const auto* tiles=const_cast<const uint16_t*>(GBA::charBase0());
    return reinterpret_cast<const uint8_t*>(tiles)+offset;
#else
    return generated::assets::tiles+offset;
#endif
}
#endif

// The first three character blocks and their tilemap are immutable after
// startup. A portal upload only touches the fourth block's writable cells.
inline unsigned backgroundTile(unsigned cell) {
#ifdef SYS_GBA
    const auto bits = GBA::screenBase30()[cell / 2];
    return (bits >> ((cell & 1) * 8)) & 255;
#else
    return generated::assets::tilemap[cell];
#endif
}

inline void readTileRow(uint8_t* out, unsigned address) {
#ifdef SYS_GBA
    const auto* src = GBA::charBase0() + address / 2;
    auto* dst = reinterpret_cast<uint16_t*>(out);
    for (unsigned i = 0; i < 4; ++i) dst[i] = src[i] & 0x0f0f;
#else
    for (unsigned i = 0; i < 8; ++i) out[i] = generated::assets::tiles[address + i] & 15;
#endif
}
