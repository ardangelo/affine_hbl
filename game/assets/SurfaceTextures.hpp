#pragma once
#include <cstdint>
#include "game/generated/profile.gen.hpp"

namespace textures {
// Two transposed elevations per sector, then generated portal copies.
constexpr unsigned bytes = generated::profile::textureBytes;
void load();
extern uint16_t storage[bytes / 2];
inline const uint8_t* pixels() { return reinterpret_cast<const uint8_t*>(storage); }
}
