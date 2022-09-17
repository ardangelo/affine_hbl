#include <cstdint>
#include <cstddef>

#include <array>

#include "math/math.hpp"

#define _USE_MATH_DEFINES
#include <cmath>

using atan_slope_fp = Fp<11>;
using trig_mul_fp = Fp<8>;

template <typename Func, uint16_t Max>
struct LUT
{
using Val = decltype(Func::run(0));
static constexpr auto generate_vals() {
	auto result = std::array<Val, Max + 1>{};
	for (uint16_t i = 0; i <= Max; i++) {
		result[i] = Func::run(i);
	}
	return result;
}
static constexpr auto vals = generate_vals();
static constexpr Val at(size_t i) { return vals[i]; }
static constexpr Val const* begin() { return vals.begin(); }
};

constexpr static auto to_float(uint16_t a) {
	return (float(a) / 0x10000) * 2 * M_PI;
}

uint16_t _atan2(uint16_t const* atan_vals, int32_t y, int32_t x);
int32_t _inv_cos(int32_t const* inv_cos_vals, uint16_t a);
int32_t _cos_mul(uint8_t const* cos_vals, uint16_t a, int32_t x);
int32_t _tan_mul(uint8_t const* tan_vals, uint16_t a, int32_t x);

static inline Angle atan2(uint16_t const* atan_vals, coord_fp y, coord_fp x)
{
	return Angle::from_uint16_t(_atan2(atan_vals,
		y.as<int32_t>(), x.as<int32_t>()));
}

static inline Fp<16> inv_cos(int32_t const* inv_cos_vals, Angle a)
{
	return Fp<16>::from_int32_t(_inv_cos(inv_cos_vals, a.as_uint16_t()));
}

static inline trig_mul_fp cos_mul(uint8_t const* cos_vals, Angle a, coord_fp x)
{
	return trig_mul_fp::from_int32_t(_cos_mul(cos_vals, a.as_uint16_t(),
		x.as<int32_t>()));
}

static inline trig_mul_fp tan_mul(uint8_t const* tan_vals, Angle a, coord_fp x)
{
	return trig_mul_fp::from_int32_t(_tan_mul(tan_vals, a.as_uint16_t(),
		x.as<int32_t>()));
}

static inline trig_mul_fp sin_mul(uint8_t const* cos_vals, Angle a, coord_fp x)
{
	return cos_mul(cos_vals, a - pi2, x);
}

struct GenAtan {
constexpr static auto run(uint32_t y_x) {
	auto bam = atan(float(y_x) / (1 << atan_slope_fp::N)) * 0x10000 / (2 * M_PI);
	return uint16_t(round(bam));
}};
using AtanLut = LUT<GenAtan, 1 << atan_slope_fp::N>;

struct GenInvCosLut {
static constexpr auto run(uint16_t x) {
	return int32_t(float(1 << 16) / cos(to_float(x)));
}};
using InvCosLut = LUT<GenInvCosLut, 0x3fff>;
