#pragma once

#include <cstdint>
#include <cstddef>

#include <limits>

template <size_t result_bits> uint32_t _udiv(uint32_t a, uint32_t b);

static inline uint32_t udiv(uint32_t a, uint32_t b)
{
	return (a == 0) ? 0
		: (b == 0) ? std::numeric_limits<uint32_t>::max() : _udiv<32>(a, b);
}

static inline int32_t sdiv(int32_t a, int32_t b)
{
	if (a == 0) { return 0; }
	if (b == 0) { return (a > 0)
		? std::numeric_limits<int32_t>::max()
		: std::numeric_limits<int32_t>::min();
	}

	auto sign = (b < 0) ? (1 << 31) : 0;
	if (b < 0) { b = -b; }
	if (a < 0) {
		sign = ~sign;
		a = -a;
	}
	auto quotient = _udiv<31>(a, b);
	if (sign & (1 << 31)) {
		quotient = -quotient;
	}
	return quotient;
}

template <size_t result_bits> uint32_t _usqrt(uint32_t x);

static inline uint32_t usqrt(uint32_t x)
{
	return (x == 0) ? 0 : _usqrt<16>(x);
}

template <size_t BitDiff> uint32_t _fracudiv(uint32_t a, uint32_t b);

// Divide a:16.16 / b:16.16 where a < b to produce 0.32
static inline uint32_t fracudiv32(uint32_t a, uint32_t b)
{
	return (a == 0) ? 0
		: (b == 0) ? std::numeric_limits<uint32_t>::max() : _fracudiv<0>(a, b);
}

// Divide a:16.16 / b:16.8 where a < b to produce 0.24
static inline uint32_t fracudiv24(uint32_t a, uint32_t b)
{
	return (a == 0) ? 0
		: (b == 0) ? std::numeric_limits<uint32_t>::max() : _fracudiv<8>(a, b);
}
