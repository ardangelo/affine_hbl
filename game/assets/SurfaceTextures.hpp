#pragma once
#include <cstdint>
#include "game/generated/profile.gen.hpp"

#ifdef SHOP_LONGPLAY
#include "system/BackgroundTiles.hpp"
#endif
namespace textures {
// Two transposed elevations per sector, then generated portal copies.
constexpr unsigned bytes = generated::profile::textureBytes;
void load();
void ensureRow(unsigned room, const uint8_t* row);
#ifdef SHOP_GAME
extern uint16_t columns[];
inline const uint8_t* column(unsigned offset) {
#ifdef SHOP_LONGPLAY
    return wallStripe(offset);
#else
    return reinterpret_cast<const uint8_t*>(columns) + offset;
#endif
}
#endif
extern uint16_t storage[bytes / 2];
inline const uint8_t* pixels() { return reinterpret_cast<const uint8_t*>(storage); }
inline const uint8_t* elevation(unsigned room, unsigned side) {
    return pixels() + (generated::profile::elevations[room][side] >> 1) * 4096;
}
inline unsigned shift(unsigned room, unsigned side) {
    return (generated::profile::elevations[room][side] & 1) * 4;
}
} // namespace textures
