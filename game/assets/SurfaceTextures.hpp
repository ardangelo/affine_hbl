#pragma once
#include <cstdint>

namespace textures {
// 64x64 transposed elevations followed by the B jamb and row-major
// portal materials. Low nibbles store the ordinary index. B and C
// elevations carry the joined-strip index above it. The top-down B
// jamb is only drawn in joined strips and stores that index directly.
constexpr unsigned jamb = 8 * 4096, spillway = jamb + 8192, throne = spillway + 3 * 4096;
constexpr unsigned bytes = throne + 3 * 8192;
void load();
extern uint16_t storage[bytes / 2];
inline const uint8_t* pixels() { return reinterpret_cast<const uint8_t*>(storage); }
}
