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
