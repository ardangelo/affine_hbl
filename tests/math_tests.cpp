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

	rc::check("fast atan2",
		[]() {
			auto x = coord_fp::from_int32_t(*rc::gen::arbitrary<int32_t>());
			auto y = coord_fp::from_int32_t(*rc::gen::arbitrary<int32_t>());

			auto result = fast_atan2(y, x);
			auto calculated = float_atan2(y, x);
			auto error = (result < calculated)
				? (calculated - result)
				: (result - calculated);

			static constexpr auto max_error = Angle::from_float(.0038);

			if (error > max_error) {
				printf("x %.02f y %.02f, 0x%04x actual 0x%04x\n",
					x.to_float(), y.to_float(),
					result.as_uint16_t(), calculated.as_uint16_t());
			}
		});

	auto cosSinLut = CosSinLut{};

	fprintf(stderr, "- sine\n");
	for (uint32_t i = 0; i < 0x10000; i++) {
		auto a = Angle::from_uint16_t(i);

		auto result = fp_sin(cosSinLut.begin(), a);
		auto calculated = Fp<16>{sin(bam_to_float(a.as_uint16_t()))};

		auto error = abs(result.as<int32_t>() - calculated.as<int32_t>());
		if (error > 8) {
			fprintf(stderr, "FAILED sine 0x%x: lut %d calc %d\n",
				i, result.as<int32_t>(), calculated.as<int32_t>());
			exit(-1);
		}
	}
	fprintf(stderr, "OK, passed all tests\n");

	fprintf(stderr, "- cosine\n");
	for (uint32_t i = 0; i < 0x10000; i++) {
		auto a = Angle::from_uint16_t(i);

		auto result = fp_cos(cosSinLut.begin(), a);
		auto calculated = Fp<16>{cos(bam_to_float(a.as_uint16_t()))};

		auto error = abs(result.as<int32_t>() - calculated.as<int32_t>());
		if (error > 8) {
			fprintf(stderr, "FAILED cosine 0x%x: lut %d calc %d\n",
				i, result.as<int32_t>(), calculated.as<int32_t>());
			exit(-1);
		}
	}
	fprintf(stderr, "OK, passed all tests\n");

	fprintf(stderr, "- tangent\n");
	auto tanLut = TanLut{};
	for (uint32_t i = 0; i < 0x10000; i += 0x100) {
		auto a = Angle::from_uint16_t(i);

		auto result = fp_tan(tanLut.begin(), a);
		auto calculated = Fp<16>{tan(bam_to_float(a.as_uint16_t()))};
		auto error = abs(result.as<int32_t>() - calculated.as<int32_t>());

		auto sign_mismatch =
			((calculated > Fp<16>::max) && (result != Fp<16>::max))
		 || ((calculated < Fp<16>::min) && (result != Fp<16>::min));

		auto large_error =
			(calculated <= Fp<16>::max)
		 && (calculated >= Fp<16>::min)
		 && (error > 1);

		if (sign_mismatch || large_error) {
			fprintf(stderr, "FAILED tangent 0x%x: lut %d calc %d max %d\n",
				i, result.as<int32_t>(), calculated.as<int32_t>());
			exit(-1);
		}
	}
	fprintf(stderr, "OK, passed all tests\n");

	return 0;
}