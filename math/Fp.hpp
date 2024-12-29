#pragma once

#include <cstddef>
#include <type_traits>
#include <limits>

namespace _fp
{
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

	constexpr explicit _Fp(_fp::Raw, T x_) : x{x_} {}

	template <typename From,
		typename = typename
			std::enable_if<std::is_arithmetic<From>::value, From>::type>
	constexpr _Fp(From x_) : x{T(x_ * (1 << N) + 0.5)} {}

public: // interface
	static constexpr auto max() {
		return _Fp{_fp::Raw{}, std::numeric_limits<T>::max()};
	}
	static constexpr auto min() {
		return  _Fp{_fp::Raw{}, std::numeric_limits<T>::min()};
	}

	constexpr _Fp() : x{0x0} {}

	static constexpr _Fp from_int32_t(int32_t x) {
		return _Fp{_fp::Raw{}, x};
	}

	static constexpr _Fp from_uint32_t(uint32_t x) {
		return _Fp{_fp::Raw{}, x};
	}

	template <typename To>
	constexpr To as() const {
		return To(x);
	}

	template <size_t M>
	constexpr auto shift_to() const {
		if constexpr (N == M) { return _Fp{_fp::Raw{}, x}; }

		return _Fp<T, M>{_fp::Raw{}, (N <= M)
			? (x << (M - N))
			: (x >> (N - M))
		};
	}

	constexpr auto floor() const { return _Fp<T, 0>{_fp::Raw{}, x >> N}; }
	constexpr auto ceil() const {
		return _Fp<T, 0>{_fp::Raw{}, (x + (1 << N) - 1) >> N};
	}
	constexpr auto round() const {
		return _Fp<T, 0>{_fp::Raw{}, (x + (1 << (N - 1))) >> N};
	}
	constexpr auto abs() const {
		return _Fp<uint32_t, N>{_fp::Raw{}, (x > 0)
			? uint32_t(x)
			: uint32_t(-x)};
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
	constexpr auto operator<= (_Fp rhs) const { return x <= rhs.x; }
	constexpr auto operator>= (_Fp rhs) const { return x >= rhs.x; }
	constexpr auto operator== (_Fp rhs) const { return x == rhs.x; }
	constexpr auto operator!= (_Fp rhs) const { return x != rhs.x; }

	constexpr auto operator- () const {
		return _Fp{_fp::Raw{}, -x};
	}

	constexpr auto operator+ (_Fp rhs) const {
		return _Fp{_fp::Raw{}, x + rhs.x};
	}
	constexpr auto operator- (_Fp rhs) const {
		return _Fp{_fp::Raw{}, x - rhs.x};
	}

	template <size_t M>
	constexpr auto operator* (_Fp<T, M> rhs) const {
		static_assert(N + M <= 32, "Multiply overflow");
		return _Fp<T, N + M>{_fp::Raw{}, x * rhs.x};
	}

	template <size_t M>
	constexpr auto operator/ (_Fp<T, M> rhs) const {
		static_assert(N >= M, "Division underflow");
		return _Fp<T, N - M>{_fp::Raw{}, (rhs.x)
			? sdiv(x, rhs.x)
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
