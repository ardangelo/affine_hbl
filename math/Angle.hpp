#pragma once

#define _USE_MATH_DEFINES
#include <cmath>

#ifndef M_PI
static constexpr auto M_PI = ::acos(-1);
#endif

// Angle implementation

struct Angle
{
private: // types
	struct Raw{};

private: // members
	uint16_t a;

private: // helpers
	constexpr Angle(Raw, uint16_t a_) : a{a_} {}

public: // interface

#ifdef ENABLE_FLOAT
	// Convert float radians to uint16_t
	static constexpr Angle from_float(float f)
	{
		while (f >= 2 * M_PI) { f -= 2 * M_PI; }
		while (f < 0) { f += 2 * M_PI; }
		return Angle{Raw{}, uint16_t(round(float(0x10000) * (f / (2 * M_PI)))) };
	}

	constexpr float to_float() const
	{
		return float(a) / float(0x10000) * 2 * M_PI;
	}
#endif

	constexpr Angle() : a{0x0} {}

	static constexpr Angle from_uint16_t(uint16_t a) { return Angle{Raw{}, a}; }
	constexpr uint16_t as_uint16_t() const { return a; }

	constexpr auto operator! () const { return a == 0; }

	constexpr auto& operator= (Angle rhs)
	{
		a = rhs.a;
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

	constexpr auto operator- () const
	{
		return Angle{Raw{}, (uint16_t)(-a) };
	}

	constexpr auto operator+ (Angle rhs) const
	{
		return Angle{Raw{}, (uint16_t)(a + rhs.a) };
	}
	constexpr auto operator- (Angle rhs) const
	{
		return Angle{Raw{}, (uint16_t)(a - rhs.a) };
	}
	constexpr auto operator<  (Angle rhs) const { return a < rhs.a;  }
	constexpr auto operator>  (Angle rhs) const { return a > rhs.a;  }
	constexpr auto operator<= (Angle rhs) const { return a <= rhs.a;  }
	constexpr auto operator== (Angle rhs) const { return a == rhs.a; }
	constexpr auto operator!= (Angle rhs) const { return a != rhs.a; }
};

inline static constexpr auto pi4 = Angle::from_uint16_t(0x2000);
inline static constexpr auto pi2 = Angle::from_uint16_t(0x4000);
inline static constexpr auto pi = Angle::from_uint16_t(0x8000);
inline static constexpr auto threepi2 = Angle::from_uint16_t(0xc000);
