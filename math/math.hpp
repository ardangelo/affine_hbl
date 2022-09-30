#pragma once

#include <cstdint>
#include <cstddef>

#include <array>

namespace {
struct Raw{};
}

template <typename Func, size_t Max>
struct LUT
{
using Val = decltype(Func::run(0));
static constexpr auto generate_vals() {
	auto result = std::array<Val, Max + 1>{};
	for (size_t i = 0; i <= Max; i++) {
		result[i] = Func::run(i);
	}
	return result;
}
static constexpr auto vals = generate_vals();
static constexpr Val at(size_t i) { return vals[i]; }
static constexpr Val const* begin() { return vals.begin(); }
};

#include "Angle.hpp"
#include "division.hpp"
#include "Fp.hpp"
#include "trig.hpp"
