#pragma once

#include <cstdint>

namespace {
struct Raw{};
}

#include "Fp.hpp"
#include "Angle.hpp"
#include "division.hpp"

static constexpr Angle safe_atan2(float y, float x)
{
	if (x == 0) { return (y > 0) ? pi2 : threepi2; }
	return Angle::from_float(float(atan2(y, x)));
}
