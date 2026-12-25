// Compile separately from the ARM video driver. The hot path lives in
// resident IWRAM, and row decoding runs from the multiboot image.
#include "system/System.hpp"
#include "Player.hpp"
