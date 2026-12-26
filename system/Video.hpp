#pragma once
#include <cstdint>

struct ObjFrame;
namespace video {
void publishColors(const ObjFrame&);
void initialize();
uint32_t waitForPublication(unsigned period);
void publish();
} // namespace video
