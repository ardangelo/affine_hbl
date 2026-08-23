#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

template <size_t result_bits> uint32_t _udiv(uint32_t a, uint32_t b);

inline uint32_t udiv(uint32_t a, uint32_t b) {
    if (a == 0) return 0;
    return b == 0 ? std::numeric_limits<uint32_t>::max() : _udiv<32>(a, b);
}

inline int32_t sdiv(int32_t a, int32_t b) {
    if (a == 0) return 0;
    if (b == 0) return a < 0 ? std::numeric_limits<int32_t>::min()
                              : std::numeric_limits<int32_t>::max();
    if (a == std::numeric_limits<int32_t>::min() && b == -1)
        return std::numeric_limits<int32_t>::max();
    const bool negative = (a < 0) != (b < 0);
    const uint32_t ua = a < 0 ? uint32_t(-(a + 1)) + 1u : uint32_t(a);
    const uint32_t ub = b < 0 ? uint32_t(-(b + 1)) + 1u : uint32_t(b);
    const uint32_t q = _udiv<32>(ua, ub);
    if (!negative && q > uint32_t(std::numeric_limits<int32_t>::max()))
        return std::numeric_limits<int32_t>::max();
    if (negative && q >= 0x80000000u)
        return std::numeric_limits<int32_t>::min();
    return negative ? -int32_t(q) : int32_t(q);
}

template <size_t result_bits> uint32_t _usqrt(uint32_t x);
inline uint32_t usqrt(uint32_t x) { return x == 0 ? 0 : _usqrt<16>(x); }

template <size_t BitDiff> uint32_t _fracudiv(uint32_t a, uint32_t b);
inline uint32_t fracudiv32(uint32_t a, uint32_t b) {
    return a == 0 ? 0 : b == 0 ? std::numeric_limits<uint32_t>::max() : _fracudiv<0>(a, b);
}
inline uint32_t fracudiv24(uint32_t a, uint32_t b) {
    return a == 0 ? 0 : b == 0 ? std::numeric_limits<uint32_t>::max() : _fracudiv<8>(a, b);
}

// Signed Q16/Q16 ratio returned as Q16, with exact truncation and saturation.
int32_t fixedRatioQ16(int32_t numQ16, int32_t denQ16);
int64_t multiplyWide(int32_t left, int32_t right);
