#include "math.hpp"

// Input 0 <= u:0.11 < 1, output BAM 0.16
static Angle fast_atan(Fpu<11> u)
{
	static constexpr auto a = Fpu<21>{M_PI/4};
	static constexpr auto b = Fpu<10>{.273};
	static constexpr auto rad_to_bam = Fpu<16>{1.0 / (2 * M_PI)};

	auto t1 = a * u;
	auto t2 = b * u;
	auto t3 = t2 * (Fpu<11>{1} - u);
	auto rad = (t1 + t3).shift_to<16>();
	return Angle::from_uint16_t((rad * rad_to_bam).shift_to<16>().as<uint16_t>());
}

Angle fast_atan2(coord_fp y, coord_fp x)
{
	if (x == 0) { return (y > 0) ? pi2 : threepi2; }

	auto x_pos = (x > 0);
	auto y_pos = (y > 0);
	auto ux = x.abs();
	auto uy = y.abs();
	auto x_gte_y = (ux >= uy);

	if (x_gte_y) {
		auto slope = uy.shift_to<19>() / ux.shift_to<8>();
		auto atan_slope = fast_atan(slope);
			 if ( x_pos &&  y_pos) { return      atan_slope; }
		else if (!x_pos &&  y_pos) { return pi - atan_slope; }
		else if (!x_pos && !y_pos) { return pi + atan_slope; }
		else if ( x_pos && !y_pos) { return    - atan_slope; }
	} else {
		auto slope = ux.shift_to<19>() / uy.shift_to<8>();
		auto atan_slope = fast_atan(slope);
			 if ( x_pos &&  y_pos) { return      pi2 - atan_slope; }
		else if (!x_pos &&  y_pos) { return      pi2 + atan_slope; }
		else if (!x_pos && !y_pos) { return threepi2 - atan_slope; }
		else if ( x_pos && !y_pos) { return threepi2 + atan_slope; }
	}

	return {};
}

struct CosSinApprox
{
	uint32_t sin_a, cos_a;
	uint32_t sin_n, cos_n;
};

// Where x = a + n,
// Look up sin / cos for coarse angle `a`
// Estimate sin / cos for offset `n`
static auto _cos_sin(uint32_t const* values, uint32_t x)
{
	// Look up packed .16, .16 for approximate angle (x >> TrigLowerBits)
	auto cos_a_sin_a = values[x >> TrigLowerBits];

	// Split packed into cos(a) / sin(a) values
	auto cos_a = uint32_t(cos_a_sin_a >> 16);
	auto sin_a = uint32_t(cos_a_sin_a & 0xffff);

	// Get radians for offset n = a - (a >> TrigLowerBits)
	auto n = x & TrigLowerMask;
	auto nrad = n * uint32_t(round(2 * M_PI * (1 << 16)));

	// Calculate n^2, n^3
	auto nrad2 = (nrad >> 16) * (nrad >> 16);
	auto nrad3 = (nrad2 >> 16) * (nrad >> 16);

	// Approximate sin(n) = n - n^3 / 6
	auto sin_n = uint32_t(nrad - nrad3 / 6) >> 16;

	// Approximate cos(n) = 1 - n^2 / 2
	auto cos_n = uint32_t(0xffffffff - nrad2 / 2) >> 16;

	return CosSinApprox
		{ .sin_a = sin_a, .cos_a = cos_a
		, .sin_n = sin_n, .cos_n = cos_n
	};
}

// Output 0.32
static uint32_t _cos(uint32_t const* values, uint32_t x)
{
	// cos(x) = cos(a) * cos(n) - sin(a) * sin(n)
	// for x = a + n
	auto&& [sin_a, cos_a, sin_n, cos_n] = _cos_sin(values, x);
	return cos_a * cos_n - sin_a * sin_n;
}

static uint32_t _sin(uint32_t const* values, uint32_t x)
{
	// sin(x) = sin(a) * cos(n) + cos(a) * sin(n)
	// for x = a + n
	auto&& [sin_a, cos_a, sin_n, cos_n] = _cos_sin(values, x);
	return sin_a * cos_n + cos_a * sin_n;
}

Fp<16> fp_sin(uint32_t const* cos_sin_values, Angle a)
{
	auto x = uint32_t(a.as_uint16_t());

	// Reduce to [0, pi)
	auto sign = (x < 0x8000) ? 1 : -1;
	x &= 0x7fff;

	// Reduce to [0, pi/2)
	x = (x < 0x4000) ? x : 0x7fff - x;

	// Reduce to [0, pi/4)
	auto sin_x = (x < 0x2000)
		? _sin(cos_sin_values, x)
		: _cos(cos_sin_values, 0x3fff - x);

	// Correct sign
	return Fp<16>::from_int32_t(sign * int32_t(sin_x >> 16));
}

Fp<16> fp_cos(uint32_t const* cos_sin_values, Angle a)
{
	auto x = uint32_t(a.as_uint16_t());

	// Reduce to [0, pi)
	x = (x < 0x8000) ? x : 0xffff - x;

	// Reduce to [0, pi/2)
	auto sign = (x < 0x4000) ? 1 : -1;
	x = (x < 0x4000) ? x : 0x7fff - x;

	// Reduce to [0, pi/4)
	auto cos_x = (x < 0x2000)
		? _cos(cos_sin_values, x)
		: _sin(cos_sin_values, 0x3fff - x);

	// Correct sign
	return Fp<16>::from_int32_t(sign * int32_t(cos_x >> 16));
}

Fp<16> fp_tan(uint16_t const* tan_values, Angle a)
{
	return {};
}
