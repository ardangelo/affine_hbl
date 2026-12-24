#pragma once
#include <cstdint>

namespace textures {
// 64x64 transposed elevations followed by the B jamb and row-major
// portal materials. Each source texel holds a four-bit palette index.
constexpr unsigned jamb = 8 * 4096, spillway = jamb + 8192, throne = spillway + 3 * 4096;
constexpr unsigned bytes = throne + 3 * 8192;
extern uint16_t storage[bytes / 2];
inline const uint8_t* pixels() { return reinterpret_cast<const uint8_t*>(storage); }
}
