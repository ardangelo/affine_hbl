#include <cstdint>
#include <cstddef>

#include <array>

#include "math/math.hpp"

#include "triglut/Triglut.hpp"

uint16_t _atan2(uint16_t const* atan_vals, int32_t y, int32_t x)
{
	static_assert(coord_fp::N + 3 - (coord_fp::N - 8) == atan_slope_fp::N);

	if (x == 0) { return (y > 0) ? 0x4000 : 0xc000; }

	auto x_pos = (x > 0);
	auto y_pos = (y > 0);
	auto x_gte_y = (abs(x) >= abs(y));

	if (x_gte_y) {
		y <<= 3; x >>= 8;
			 if ( x_pos &&  y_pos) { return          atan_vals[ y /  x]; }
		else if (!x_pos &&  y_pos) { return 0x8000 - atan_vals[ y / -x]; }
		else if (!x_pos && !y_pos) { return 0x8000 + atan_vals[ y /  x]; }
		else if ( x_pos && !y_pos) { return        - atan_vals[-y /  x]; }
	} else {
		x <<= 3; y >>= 8;
			 if ( x_pos &&  y_pos) { return 0x4000 - atan_vals[ x /  y]; }
		else if (!x_pos &&  y_pos) { return 0x4000 + atan_vals[-x /  y]; }
		else if (!x_pos && !y_pos) { return 0xc000 - atan_vals[ x /  y]; }
		else if ( x_pos && !y_pos) { return 0xc000 + atan_vals[ x / -y]; }
	}

	return 0;
}

int32_t _inv_cos(int32_t const* inv_cos_vals, uint16_t a)
{
	if (a == 0x4000) { return std::numeric_limits<int32_t>::max(); }
	if (a == 0xc000) { return std::numeric_limits<int32_t>::min(); }

	if (a < 0x4000) {
		return inv_cos_vals[a];
	} else if (a < 0x8000) {
		return -inv_cos_vals[0x8000 - a];
	} else if (a < 0xc000) {
		return -inv_cos_vals[a - 0x8000];
	} else {
		return inv_cos_vals[uint16_t(~a)];
	}
}

static int32_t py_cos_mul(uint8_t const* cos_vals, uint16_t a, int32_t x);
int32_t _cos_mul(uint8_t const* cos_vals, uint16_t a, int32_t x)
{
	if (a <= 0x4000) {
		return int32_t(py_cos_mul(cos_vals, a, x));
	} else if (a <= 0x8000) {
		return -int32_t(py_cos_mul(cos_vals, 0x8000 - a, x));
	} else if (a <= 0xc000) {
		return -int32_t(py_cos_mul(cos_vals, a - 0x8000, x));
	} else {
		return int32_t(py_cos_mul(cos_vals, -a, x));
	}
}

static int32_t py_tan_mul(uint8_t const* tan_vals, uint16_t a, int32_t x);
int32_t _tan_mul(uint8_t const* tan_vals, uint16_t a, int32_t x)
{
	if (a == 0x4000) { return std::numeric_limits<int32_t>::max(); }
	if (a == 0xc000) { return std::numeric_limits<int32_t>::min(); }

	if (a < 0x4000) {
		return int32_t(py_tan_mul(tan_vals, a, x));
	} else if (a < 0x8000) {
		return -int32_t(py_tan_mul(tan_vals, 0x8000 - a, x));
	} else if (a < 0xc000) {
		return int32_t(py_tan_mul(tan_vals, a - 0x8000, x));
	} else {
		return -int32_t(py_tan_mul(tan_vals, -a, x));
	}
}
