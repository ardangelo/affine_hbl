#pragma once

#define _USE_MATH_DEFINES
#include <cmath>
#include <cstdint>

#include <limits>

using Color = uint16_t;

// Coordinates
using coord_fp = float;

// Angles
using angle_fp = float;

// Screen height
using h_fp = int32_t;

// Scale factor
using scale_fp = float;

// Scale factor step
using dscale_fp = float;

// Texture coordinate
using tex_fp = int32_t;

struct Line
{
	float y1;
	float dy_dx;

	constexpr Line() : y1{}, dy_dx{} {}

	constexpr Line(float y1_, float dy_dx_)
		: y1{y1_}
		, dy_dx{dy_dx_}
	{}

	constexpr float at_dx(float dx) const { return dy_dx * dx + y1; }
};

struct Angle
{
	uint16_t a;

	static constexpr uint16_t from_float(float f) {
		while (f >= 2 * M_PI) { f -= 2 * M_PI; }
		while (f < 0) { f += 2 * M_PI; }
		return round(float(0x10000) * (f / (2 * M_PI)));
	}

	constexpr float to_float() const {
		return float(a) / float(0x10000) * 2 * M_PI;
	}

	constexpr Angle() : a{0x0} {}

	constexpr explicit Angle(float f)
		: a{from_float(f)}
	{}

	struct Raw{};
	constexpr explicit Angle(Raw, uint16_t a_)
		: a{a_}
	{}

	constexpr auto& operator= (float f)
	{
		a = from_float(f);
		return *this;
	}

	constexpr auto& operator+= (Angle rhs) {
		a = (uint16_t)(a + rhs.a);
		return *this;
	}

	constexpr auto operator+ (Angle rhs) const { return Angle{ Raw{}, (uint16_t)(a + rhs.a) }; }
	constexpr auto operator- (Angle rhs) const { return Angle{ Raw{}, (uint16_t)(a - rhs.a) }; }
	constexpr auto operator< (Angle rhs) const { return a < rhs.a; }
	constexpr auto operator> (Angle rhs) const { return a > rhs.a; }
	constexpr auto operator== (Angle rhs) const { return a == rhs.a; }
};

static constexpr auto pi2 = Angle{float(M_PI / 2)};
static constexpr auto pi = Angle{float(M_PI)};
static constexpr auto threepi2 = Angle{float(3 * M_PI / 2)};

static constexpr Angle safe_atan2(float y, float x)
{
	if (x == 0) {
		return (y > 0) ? pi2 : threepi2;
	}
	return Angle{(float)atan2(y, x)};
}

static constexpr float _sin(Angle a)
{
	return ::sin(a.to_float());
}

static constexpr float _cos(Angle a)
{
	return ::cos(a.to_float());
}

static constexpr float _tan(Angle a)
{
	return ::tan(a.to_float());
}

static constexpr float div_cos(float f, Angle a)
{
	return (a == pi2)
		? std::numeric_limits<float>::max()
		: f / _cos(a);
}
