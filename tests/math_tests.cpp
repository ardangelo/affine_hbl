#include <cstdio>
#include <cassert>

#include <rapidcheck.h>

#include "math/math.hpp"

int main(int argc, char** argv)
{
	rc::check("unsigned integer division",
		[]() {
			const auto a = *rc::gen::arbitrary<uint32_t>();
			const auto b = *rc::gen::inRange(uint32_t{1},
				std::numeric_limits<uint32_t>::max());

			auto result = udiv(a, b);
			auto calculated = a / b;
			RC_ASSERT(result == calculated);
		});

	rc::check("signed integer division",
		[]() {
			const auto a = *rc::gen::inRange(0, std::numeric_limits<int32_t>::max());
			const auto b = *rc::gen::inRange(1, std::numeric_limits<int32_t>::max());

			auto check = [](int32_t a, int32_t b) {
				auto result = sdiv(a, b);
				auto calculated = a / b;
				RC_ASSERT(result == calculated);
			};
			check( a,  b);
			check(-a,  b);
			check( a, -b);
			check(-a, -b);
		});

	rc::check("square root",
		[]() {
			const auto x = *rc::gen::arbitrary<uint32_t>();
			auto result = usqrt(x);
			auto calculated = uint32_t(sqrt(x));
			RC_ASSERT(result == calculated);
		});

	rc::check("unsigned 16.16/16.16 -> 0.32 fractional division",
		[]() {
			// a < b
			const auto a = *rc::gen::inRange(uint32_t{1},
				std::numeric_limits<uint32_t>::max());
			const auto b = *rc::gen::inRange(a + 1,
				std::numeric_limits<uint32_t>::max());

			auto result = fracudiv32(a, b);
			auto calculated = (uint64_t{a} << 32) / b;
			if (calculated > std::numeric_limits<uint32_t>::max()) {
				RC_ASSERT(result == std::numeric_limits<uint32_t>::max());
			} else {
				RC_ASSERT(result == calculated);
			}
		});

	rc::check("unsigned 16.16/16.8 -> 0.24 fractional division",
		[]() {
			// a < b
			const auto a = *rc::gen::inRange(uint32_t{1 << 8},
				std::numeric_limits<uint32_t>::max());
			const auto b = *rc::gen::inRange((a >> 8) + 1, uint32_t{1 << 24});

			auto result = fracudiv24(a, b);
			auto calculated = (uint64_t{a} << 24) / (b << 8);
			RC_ASSERT(result == calculated);
		});

	return 0;
}