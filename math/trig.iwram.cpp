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

static uint32_t _cos(uint32_t const* values, uint16_t a);
static uint32_t _sin(uint32_t const* values, uint16_t a);

// Output 0.32
static uint32_t _cos(uint32_t const* values, uint16_t a)
{
	if (a >= 0x2000) {
		return _sin(values, 0x4000 - a);
	}

	return {};
}

static uint32_t _sin(uint32_t const* values, uint16_t a)
{
	if (a >= 0x2000) {
		return _cos(values, 0x4000 - a);
	}

	auto casa = values[a >> TrigLowerBits];
	auto ca = int32_t(casa >> 16);
	auto sa = int32_t(casa & 0xffff);
	auto n = a & TrigLowerMask;
	auto nrad = n * uint32_t(round(2 * M_PI * (1 << 16)));
	auto nrad2 = (nrad >> 16) * (nrad >> 16);
	auto nrad3 = (nrad2 >> 16) * (nrad >> 16);
	auto sinn = uint32_t(nrad - nrad3 / 6) >> 16;
	auto cosn = uint32_t(0xffffffff - nrad2 / 2) >> 16;

	return sa * cosn + ca * sinn;
}

Fp<16> fp_sin(uint32_t const* cos_sin_values, Angle a)
{
	if (!a) {
		return Fp<16>::from_int32_t(0);

	} else if (a < pi2) {
		return Fp<16>::from_int32_t(
			_sin(cos_sin_values, a.as_uint16_t()) >> 16);
	} else if (a < pi) {
		a = pi - a;
		return Fp<16>::from_int32_t(
			_sin(cos_sin_values, a.as_uint16_t()) >> 16);
	} else if (a < threepi2) {
		a = a - pi;
		return -Fp<16>::from_int32_t(
			_sin(cos_sin_values, a.as_uint16_t()) >> 16);
	} else {
		a = -a;
		return -Fp<16>::from_int32_t(
			_sin(cos_sin_values, a.as_uint16_t()) >> 16);
	}
}

Fp<16> fp_cos(uint16_t const* cos_sin_values, Angle a)
{
	return {};
}

Fp<16> fp_tan(uint16_t const* tan_values, Angle a)
{
	return {};
}
