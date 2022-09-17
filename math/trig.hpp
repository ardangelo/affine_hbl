#pragma once

#ifdef ENABLE_FLOAT
static inline Angle float_atan2(coord_fp y, coord_fp x)
{
	if (x == 0) { return (y > 0) ? pi2 : threepi2; }
	return Angle::from_float(float(atan2(y.to_float(), x.to_float())));
}
#endif

// Input 0 <= u:0.11 < 1, output BAM 0.16
static inline uint32_t fast_atanu(uint32_t u)
{
	static constexpr auto a = uint32_t(round(M_PI/4 * (1 << 21))); // 0.21
	static constexpr auto b = uint32_t(round(  .273 * (1 << 10))); // 0.10
	static constexpr auto rad_to_bam
		= uint32_t(round(float(1 << 16) / (2 * M_PI))); // 0.16

	auto t1 = a * u; // 0.21 * .11 = 0.32
	auto t2 = b * u; // 0.10 * .11 = 0.21
	auto t3 = t2 * ((1 << 11) - u); // 0.21 * 0.11 = .32
	auto rad = (t1 + t3) >> 16; // 0.16
	return (rad * rad_to_bam) >> 16; // 0.16
}

static inline Angle fast_atan(Fpu<11> u)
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

static inline Angle fast_atan2(coord_fp y, coord_fp x)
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
