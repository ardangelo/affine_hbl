#pragma once
#include <cstdint>

namespace video {
void initialize();
uint32_t waitForPublication(unsigned period);
void publish();
} // namespace video
