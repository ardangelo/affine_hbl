#include <cstdint>
#include <cstddef>

template <size_t result_bits>
uint32_t _udiv(uint32_t a, uint32_t b)
{
	auto quotient = uint32_t{0};
	auto remainder = a;
	auto N = result_bits;

	do {
		N--;
		if ((remainder >> N) >= b) {
			remainder -= (b << N);
			quotient += (1 << N);

		}
	} while (N);

	return quotient;
}
template uint32_t _udiv<31>(uint32_t, uint32_t);
template uint32_t _udiv<32>(uint32_t, uint32_t);

template <size_t result_bits>
uint32_t _usqrt(uint32_t x)
{
	auto root = 0;
	auto remainder = x;
	auto N = result_bits;

	do {
		N--;
		auto t = uint32_t(2 * root + (1 << N));
		if ((remainder >> N) >= t) {
			remainder -= (t << N);
			root += (1 << N);
		}
	} while (N);

	return root;
}
template uint32_t _usqrt<16>(uint32_t);

// Divide 16.16 by 16.(16 - N) to produce 0.(32 - N), where a <= b
template <size_t BitDiff>
uint32_t _fracudiv(uint32_t a, uint32_t b)
{
	auto quotient = uint32_t{0};
	b <<= BitDiff;
	auto N = 32 - BitDiff;

	auto remainder = uint64_t{a} << N;

	do {
		N--;
		if ((remainder >> N) >= b) {
			remainder -= uint64_t{b} << N;
			quotient += (1 << N);
		}
	} while (N);

	return quotient;
}
template uint32_t _fracudiv<0>(uint32_t, uint32_t);
template uint32_t _fracudiv<8>(uint32_t, uint32_t);

int32_t fixedRatioQ16(int32_t numQ16, int32_t denQ16)
{
	if (numQ16 == 0) return 0;
	if (denQ16 == 0) return numQ16 < 0 ? INT32_MIN : INT32_MAX;

	const bool negative = (numQ16 < 0) != (denQ16 < 0);
	const uint32_t numerator = numQ16 < 0
		? uint32_t(-(numQ16 + 1)) + 1u : uint32_t(numQ16);
	const uint32_t denominator = denQ16 < 0
		? uint32_t(-(denQ16 + 1)) + 1u : uint32_t(denQ16);

	uint64_t remainder = 0;
	uint32_t quotient = 0;
	bool overflow = false;
	for (int bit = 47; bit >= 0; --bit) {
		remainder = (remainder << 1)
			| (bit >= 16 ? ((numerator >> (bit - 16)) & 1u) : 0u);
		if (remainder >= denominator) {
			remainder -= denominator;
			if (bit >= 32) overflow = true;
			else quotient |= uint32_t(1) << bit;
		}
	}

	if (overflow || (!negative && quotient > uint32_t(INT32_MAX)))
		return negative ? INT32_MIN : INT32_MAX;
	if (negative && quotient >= 0x80000000u) return INT32_MIN;
	return negative ? -int32_t(quotient) : int32_t(quotient);
}

int64_t multiplyWide(int32_t left, int32_t right)
{
#ifdef SYS_GBA
	uint32_t low;
	int32_t high;
	asm volatile("smull %0, %1, %2, %3"
		: "=&r"(low), "=&r"(high) : "r"(left), "r"(right));
	return int64_t((uint64_t(uint32_t(high)) << 32) | low);
#else
	return int64_t(left) * right;
#endif
}
