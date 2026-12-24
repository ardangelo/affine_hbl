#pragma once

#include <cstdint>
#include <cstddef>

// Decode trusted generated graphics directly to halfword-addressable memory.
// A back-reference may overlap the output, so read and write in forward order.
template<size_t N>
inline void unpackTiles(volatile uint16_t* output, const uint16_t (&stream)[N]) {
    const auto* src = stream;
    while (src < stream + N) {
        unsigned command = *src++;
        if (command & 0x8000) {
            unsigned count = ((command >> 10) & 31) + 3;
            const auto* from = output - ((command & 1023) + 1);
            do { *output++ = *from++; } while (--count);
        } else if (command & 0x4000) {
            unsigned count = command & 16383;
            const auto value = *src++;
            do { *output++ = value; } while (--count);
        } else {
            do { *output++ = *src++; } while (--command);
        }
    }
}
