#include <cstdint>
#include <cstddef>
#include "division.hpp"

#ifdef DIVISION_TRACE
#include "system/System.hpp"
extern "C" { EWRAM_DATA DivisionTrace divisionTrace{}; }
#endif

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

#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
    // One camera distance per contact. Keep the 16 steps in a loop.
#pragma GCC unroll 1
#endif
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

namespace {
#ifndef SYS_GBA
uint64_t magnitude64(int64_t value)
{
	return value < 0 ? uint64_t(-(value + 1)) + 1u : uint64_t(value);
}
unsigned bitLength64(uint64_t value)
{
	unsigned bits = 0;
	if (value >> 32) { value >>= 32; bits += 32; }
	if (value >= (1u << 16)) { value >>= 16; bits += 16; }
	if (value >= (1u << 8)) { value >>= 8; bits += 8; }
	if (value >= (1u << 4)) { value >>= 4; bits += 4; }
	if (value >= (1u << 2)) { value >>= 2; bits += 2; }
	if (value >= (1u << 1)) bits += 1;
	return bits + unsigned(value != 0);
}
int64_t shiftTowardZero64(int64_t value, unsigned shift)
{
	const uint64_t shifted = magnitude64(value) >> shift;
	return value < 0 ? -int64_t(shifted) : int64_t(shifted);
}
unsigned bitLength(uint32_t value)
{
	unsigned bits = 0;
	if (value >= (1u << 16)) { value >>= 16; bits += 16; }
	if (value >= (1u << 8)) { value >>= 8; bits += 8; }
	if (value >= (1u << 4)) { value >>= 4; bits += 4; }
	if (value >= (1u << 2)) { value >>= 2; bits += 2; }
	if (value >= (1u << 1)) bits += 1;
	return bits + 1;
}

uint32_t restoringRatio(uint32_t numerator, uint32_t denominator)
{
	uint64_t remainder = uint64_t(numerator) << 16;
	int bit = int(bitLength(numerator)) + 16 - int(bitLength(denominator));
	if (bit > 31) bit = 31;
	uint32_t quotient = 0;
	for (; bit >= 0; --bit) {
		const uint64_t shifted = uint64_t(denominator) << bit;
		if (remainder >= shifted) {
			remainder -= shifted;
			quotient |= uint32_t(1) << bit;
		}
	}
	return quotient;
}

struct LinearSeed { uint16_t intercept; int16_t slope; };
constexpr LinearSeed linearSeeds[] = {
	{63577, -3854}, {59941, -3427}, {56698, -3067}, {53789, -2760},
	{51163, -2495}, {48782, -2270}, {46613, -2073}, {44628, -1898},
	{42806, -1748}, {41126, -1612}, {39574, -1493}, {38134, -1386},
	{36796, -1290}, {35548, -1205}, {34382, -1127}, {33290, -1057},
};
static_assert(sizeof(linearSeeds) == 64);
uint32_t reciprocalRatio(uint32_t numerator, uint32_t denominator)
{
	const unsigned normalization = 32 - bitLength(denominator);
	const uint32_t mantissa = denominator << normalization;
	const auto seed = linearSeeds[(mantissa >> 27) - 16];
	const int32_t local = int32_t((mantissa & 0x07ffffffu) >> 19) - 128;
	const int32_t interpolation = int32_t(seed.slope) * local;
	const int32_t adjustment = interpolation < 0
		? -int32_t((uint32_t(-interpolation) + 128) >> 8)
		: int32_t((uint32_t(interpolation) + 128) >> 8);
	uint32_t reciprocal = uint32_t(int32_t(seed.intercept) + adjustment) << 15;
	const int64_t error = int64_t(1u << 31)
		- int64_t((uint64_t(mantissa) * reciprocal) >> 31);
	reciprocal = uint32_t(int64_t(reciprocal)
		+ ((int64_t(reciprocal) * error) >> 31));

	const unsigned shift = 46 - normalization;
	const uint64_t estimate = (uint64_t(numerator) * reciprocal) >> shift;
	uint32_t quotient = estimate > UINT32_MAX ? UINT32_MAX : uint32_t(estimate);
	const uint64_t dividend = uint64_t(numerator) << 16;
	uint64_t product = uint64_t(quotient) * denominator;
	for (unsigned correction = 0; correction < 2; ++correction) {
		if (product > dividend) {
#ifdef DIVISION_TRACE
			++divisionTrace.correctionDown;
#endif
			--quotient;
			product -= denominator;
		} else if (dividend - product >= denominator) {
#ifdef DIVISION_TRACE
			++divisionTrace.correctionUp;
#endif
			++quotient;
			product += denominator;
		} else {
			return quotient;
		}
	}
	if (product <= dividend && dividend - product < denominator) return quotient;
#ifdef DIVISION_TRACE
	++divisionTrace.restoringFallbacks;
#endif
	return restoringRatio(numerator, denominator);
}
#endif
}

#ifndef SYS_GBA
extern "C" int32_t fixedRatioQ16(int32_t numQ16, int32_t denQ16)
{
#ifdef DIVISION_TRACE
	++divisionTrace.fixedCalls;
#endif
	if (numQ16 == 0) return 0;
	if (denQ16 == 0) return numQ16 < 0 ? INT32_MIN : INT32_MAX;

	const bool negative = (numQ16 < 0) != (denQ16 < 0);
	const uint32_t numerator = numQ16 < 0
		? uint32_t(-(numQ16 + 1)) + 1u : uint32_t(numQ16);
	const uint32_t denominator = denQ16 < 0
		? uint32_t(-(denQ16 + 1)) + 1u : uint32_t(denQ16);
	if ((uint64_t(numerator) << 16) >= (uint64_t(denominator) << 32))
		return negative ? INT32_MIN : INT32_MAX;
	const uint32_t quotient = reciprocalRatio(numerator, denominator);

	if ((!negative && quotient > uint32_t(INT32_MAX)) ||
	    (negative && quotient >= 0x80000000u))
		return negative ? INT32_MIN : INT32_MAX;
	return negative ? -int32_t(quotient) : int32_t(quotient);
}
#endif

#ifndef SYS_GBA
extern "C" int32_t normalizedRatioQ16(int64_t numerator, int64_t denominator)
{
#ifdef DIVISION_TRACE
	++divisionTrace.normalizedCalls;
#endif
	if (denominator == 0)
		return numerator == 0 ? 0 : numerator < 0 ? INT32_MIN : INT32_MAX;
	const uint64_t numeratorMagnitude = magnitude64(numerator);
	const uint64_t denominatorMagnitude = magnitude64(denominator);
	const uint64_t largest = numeratorMagnitude > denominatorMagnitude
		? numeratorMagnitude : denominatorMagnitude;
	const unsigned bits = bitLength64(largest);
	if (bits > 30) {
		const unsigned shift = bits - 30;
		numerator = shiftTowardZero64(numerator, shift);
		denominator = shiftTowardZero64(denominator, shift);
	}
	return fixedRatioQ16(int32_t(numerator), int32_t(denominator));
}
#endif

#ifndef SYS_GBA
extern "C" int32_t compareScaled64(
		int64_t value, int32_t factor, uint64_t divisor)
{
	const __int128 scaled = __int128(factor) * divisor;
	return __int128(value) < scaled ? -1 : __int128(value) > scaled ? 1 : 0;
}
#endif
#ifndef SYS_GBA
extern "C" uint32_t divideSpan16(uint32_t numerator, uint16_t span)
{
#ifdef DIVISION_TRACE
	++divisionTrace.spanCalls;
#endif
	return numerator / span;
}
#endif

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
