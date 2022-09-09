#pragma once

#define _USE_MATH_DEFINES
#include <cmath>
#include <cstdint>

#include <limits>

#ifndef M_PI
static constexpr auto M_PI = ::acos(-1);
#endif

using Color = uint16_t;

// Coordinates
using coord_fp = float;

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
private: // members
	uint16_t a;

private: // internal helpers

	// Construct angle from uint16_t
	struct Raw{};
	constexpr explicit Angle(Raw, uint16_t a_)
		: a{a_}
	{}

	// Convert float radians to uint16_t
	static constexpr uint16_t from_float(float f)
	{
		while (f >= 2 * M_PI) { f -= 2 * M_PI; }
		while (f < 0) { f += 2 * M_PI; }
		return round(float(0x10000) * (f / (2 * M_PI)));
	}

	constexpr float to_float() const
	{
		return float(a) / float(0x10000) * 2 * M_PI;
	}

public: // interface

	constexpr Angle() : a{0x0} {}
	constexpr explicit Angle(float f) : a{from_float(f)} {}

	constexpr uint16_t to_uint16_t() const { return a; }

	constexpr float sin() const { return ::sin(to_float()); }
	constexpr float cos() const { return ::cos(to_float()); }
	constexpr float tan() const { return ::tan(to_float()); }

	constexpr auto& operator= (float f)
	{
		a = from_float(f);
		return *this;
	}

	constexpr auto& operator+= (Angle rhs) {
		a = (uint16_t)(a + rhs.a);
		return *this;
	}
	constexpr auto& operator-= (Angle rhs) {
		a = (uint16_t)(a - rhs.a);
		return *this;
	}

	constexpr auto operator+ (Angle rhs) const
	{
		return Angle{ Raw{}, (uint16_t)(a + rhs.a) };
	}
	constexpr auto operator- (Angle rhs) const
	{
		return Angle{ Raw{}, (uint16_t)(a - rhs.a) };
	}
	constexpr auto operator<  (Angle rhs) const { return a < rhs.a;  }
	constexpr auto operator>  (Angle rhs) const { return a > rhs.a;  }
	constexpr auto operator== (Angle rhs) const { return a == rhs.a; }
	constexpr auto operator!= (Angle rhs) const { return a != rhs.a; }
};

inline static constexpr auto pi2 = Angle{float(M_PI / 2)};
inline static constexpr auto pi = Angle{float(M_PI)};
inline static constexpr auto threepi2 = Angle{float(3 * M_PI / 2)};

static constexpr Angle safe_atan2(float y, float x)
{
	if (x == 0) { return (y > 0) ? pi2 : threepi2; }
	return Angle{(float)atan2(y, x)};
}


constexpr float safe_div_cos(float f, Angle a)
{
	return (a == pi2)
		? std::numeric_limits<float>::max()
		: f / a.cos();
}
