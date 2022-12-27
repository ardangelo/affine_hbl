#pragma once

#include "Fp.hpp"

#if defined(SYS_GBA)

extern "C" {

int32_t _tan_approx_npi4_pi4(uint32_t x);
int32_t _sec_approx_npi4_pi4(uint32_t x);
uint32_t _cordic_atan2(int32_t x, int32_t y);

} // extern "C"

#else

static inline int32_t _tan_approx_npi4_pi4(uint32_t x)
{
	return int32_t(round(::tan(float(x) / 0x80000 * M_PI)));
}

static inline int32_t _sec_approx_npi4_pi4(uint32_t x)
{
	return int32_t(round((1 << 16) / ::cos(float(x))));
}

static inline uint32_t _cordic_atan2(int32_t x, int32_t y)
{
	auto rads = ::atan2(float(y) / (1 << 16), float(x) / (1 << 16));
	return uint32_t(round(rads / (2 * M_PI) * 0x10000));
}

#endif

static inline Fp<16> tan_approx_npi4_pi4(Angle a)
{
	return Fp<16>::from_int32_t(_tan_approx_npi4_pi4(a.as_uint16_t()) >> 2);
}

static inline Fp<16> sec_approx_npi4_pi4(Angle a)
{
	return Fp<16>::from_int32_t(_sec_approx_npi4_pi4(a.as_uint16_t()) >> 2);
}

static inline Angle cordic_atan2(Fp<16> x, Fp<16> y)
{
	auto xfp = x.as<int32_t>();
	auto yfp = y.as<int32_t>();

	return Angle::from_uint16_t(_cordic_atan2(xfp, yfp));
}
