#pragma once

constexpr static auto bam_to_float(uint16_t a)
{
	return (float(a) / 0x10000) * 2 * M_PI;
}

#ifdef ENABLE_FLOAT
static inline Angle float_atan2(coord_fp y, coord_fp x)
{
	if (x == 0) { return (y > 0) ? pi2 : threepi2; }
	return Angle::from_float(float(atan2(y.to_float(), x.to_float())));
}
#endif

Angle fast_atan2(coord_fp y, coord_fp x);

static constexpr auto TrigLowerBits = 8;
static constexpr auto TrigLowerMask = (1 << TrigLowerBits) - 1;
static constexpr auto Uint16Max = std::numeric_limits<uint16_t>::max();

// Input is BAM shifted right by TrigLowerBits
// Output 0.16 fixed point
struct GenCosSin {
static constexpr uint32_t run(uint16_t a) {
	auto radf = (float(a << TrigLowerBits) + 0.5) / (1 << 16) * 2 * M_PI;

	auto cos_radf = round(cos(radf) * (1 << 16));
	auto cos_rad = (cos_radf > Uint16Max) ? Uint16Max : uint16_t(cos_radf);

	auto sin_radf = round(sin(radf) * (1 << 16));
	auto sin_rad = (sin_radf > Uint16Max) ? Uint16Max : uint16_t(sin_radf);

	return (uint32_t(cos_rad) << 16) | uint32_t(sin_rad);
}
};
using CosSinLut = LUT<GenCosSin, (0x1fff >> TrigLowerBits)>;

Fp<16> fp_sin(uint32_t const* cos_sin_values, Angle a);
Fp<16> fp_cos(uint32_t const* cos_sin_values, Angle a);
Fp<16> fp_tan(uint32_t const* tan_values, Angle a);
