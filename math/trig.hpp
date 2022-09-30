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

struct SinCosLut
{
// Input is BAM shifted right by TrigLowerBits
// Output 0.16 fixed point
struct GenSin {
static constexpr uint16_t run(uint16_t a) {
	return uint16_t(sin(bam_to_float(a << TrigLowerBits)) * (1 << 16) + 0.5);
}
};
struct GenCos {
static constexpr uint16_t run(uint16_t a) {
	return uint16_t(cos(bam_to_float(a << TrigLowerBits)) * (1 << 16));
}
};
struct GenCombined {
static constexpr uint16_t run(uint16_t a) {
	auto rad = (float(a << TrigLowerBits) + 0.5) / 0x10000 * 2 * M_PI;
	auto cos_rad = uint16_t(std::min(
		round(cos(rad) * (1 << 16)),
		(1 << 16) - 1));
	auto sin_rad = uint16_t(std::min(
		round(sin(rad) * (1 << 16)),
		(1 << 16) - 1));
	return uint32_t((cos_rad << 16) | sin_rad);
}
};
using SinLut = LUT<GenSin, (0x3fff >> TrigLowerBits)>;
using CosLut = LUT<GenCos, (0x3fff >> TrigLowerBits)>;
using CombinedLut = LUT<GenCombined, (0x1fff >> TrigLowerBits)>;

SinLut sinLut;
CosLut cosLut;
CombinedLut combinedLut;
uint16_t const* sin_values;
uint16_t const* cos_values;

SinCosLut()
	: sinLut{}, cosLut{}, combinedLut{}
	, sin_values{sinLut.begin()}, cos_values{cosLut.begin()}
{}
};

Fp<16> fp_sin(SinCosLut const& sinCosLut, Angle a);
Fp<16> fp_cos(SinCosLut const& sinCosLut, Angle a);
Fp<16> fp_tan(uint16_t const* tan_values, Angle a);
