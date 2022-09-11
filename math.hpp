#pragma once

#define _USE_MATH_DEFINES
#include <cmath>
#include <cstdint>

#include <type_traits>
#include <limits>

#ifndef M_PI
static constexpr auto M_PI = ::acos(-1);
#endif

namespace {
struct Raw{};
}

// Fixed-point with N fractional bits
template <typename T, size_t N_>
struct _Fp
{
	static constexpr auto N = N_;
	T x;

#ifdef ENABLE_FLOAT
	constexpr float to_float() const {
		return float(x) / (1 << N);
	}
#endif

	constexpr explicit _Fp(Raw, T x_) : x{x_} {}

	template <typename From,
		typename = typename
			std::enable_if<std::is_arithmetic<From>::value, From>::type>
	constexpr _Fp(From x_) : x{T(x_ * (1 << N))} {}

public: // interface
	static constexpr auto max = _Fp{Raw{}, std::numeric_limits<T>::max()};

	constexpr _Fp() : x{0x0} {}

	template <typename To>
	constexpr To as() const {
		return To(x);
	}

	template <size_t M>
	constexpr auto shift_to() const {
		if constexpr (N == M) { return _Fp{Raw{}, x}; }

		return _Fp<T, M>{Raw{}, (N <= M)
			? (x << (M - N))
			: (x >> (N - M))
		};
	}

	constexpr auto floor() const { return _Fp<T, 0>{Raw{}, x >> N}; }
	constexpr auto ceil() const {
		return _Fp<T, 0>{Raw{}, (x + (1 << N) - 1) >> N};
	}
	constexpr auto round() const {
		return _Fp<T, 0>{Raw{}, (x + (1 << (N - 1))) >> N};
	}

	constexpr auto operator< (int32_t rhs) const { return x < (rhs << N); }
	constexpr auto operator> (int32_t rhs) const { return x > (rhs << N); }
	constexpr auto operator== (int32_t rhs) const { return x == (rhs << N); }
	constexpr auto operator!= (int32_t rhs) const { return x != (rhs << N); }

	constexpr auto& operator= (int32_t rhs) {
		x = rhs << N;
		return *this;
	}

	constexpr auto operator< (_Fp rhs) const { return x < rhs.x; }
	constexpr auto operator> (_Fp rhs) const { return x > rhs.x; }
	constexpr auto operator== (_Fp rhs) const { return x == rhs.x; }
	constexpr auto operator!= (_Fp rhs) const { return x != rhs.x; }

	constexpr auto operator+ (_Fp rhs) const {
		return _Fp{Raw{}, x + rhs.x};
	}
	constexpr auto operator- (_Fp rhs) const {
		return _Fp{Raw{}, x - rhs.x};
	}

	template <size_t M>
	constexpr auto operator* (_Fp<T, M> rhs) const {
		static_assert(N + M <= 32, "Multiply overflow");
		return _Fp<T, N + M>{Raw{}, x * rhs.x};
	}

	template <size_t M>
	constexpr auto operator/ (_Fp<T, M> rhs) const {
		static_assert(N >= M, "Division underflow");
		return _Fp<T, N - M>{Raw{}, (rhs.x)
			? (x / rhs.x)
			: (std::numeric_limits<T>::max())
		};
	}

	constexpr auto& operator= (_Fp rhs) {
		x = rhs.x;
		return *this;
	}

	constexpr auto& operator+= (_Fp rhs) {
		x += rhs.x;
		return *this;
	}
	constexpr auto& operator-= (_Fp rhs) {
		x -= rhs.x;
		return *this;
	}
};

template <size_t N>
using Fp = _Fp<int32_t, N>;

template <size_t N>
using Fpu = _Fp<uint32_t, N>;

// Fixed-point defines

// Math
using trig_fp = Fp<8>;

// System
using P_fp = Fp<8>;
using dx_fp = Fp<8>;

// World
using coord_fp = Fp<8>;
using h_fp = Fp<0>;
using D_fp = Fp<0>;

struct Angle
{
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

	constexpr trig_fp cos() const
	{
		return ::cos(to_float());
	}

	constexpr trig_fp sin() const
	{
		return Angle{Raw{}, uint16_t(a + 0x4000)}.cos();
	}

	constexpr trig_fp tan() const
	{
		return trig_fp{::tan(to_float())};
	}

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

inline static constexpr auto pi2 = Angle::from_uint16_t(0x4000);
inline static constexpr auto pi = Angle::from_uint16_t(0x8000);
inline static constexpr auto threepi2 = Angle::from_uint16_t(0xc000);

static constexpr Angle safe_atan2(float y, float x)
{
	if (x == 0) { return (y > 0) ? pi2 : threepi2; }
	return Angle::from_float(float(atan2(y, x)));
}


template <size_t N, typename FixedPt>
constexpr auto safe_div_cos(FixedPt f, Angle a)
{
	auto cos_a = a.cos();
	static_assert(FixedPt::N - decltype(cos_a)::N == N,
		"Result does not have the desired fractional bits");
	return (a == pi2)
		? decltype(f / cos_a)::max
		: f / cos_a;
}
