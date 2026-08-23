#pragma once

#include <cstdint>
#include <limits>
#include <type_traits>

namespace fixed {

template<class T>
struct Checked {
    T value;
    bool ok;
};

constexpr int32_t saturatingAdd(int32_t a, int32_t b) {
    if (b > 0 && a > std::numeric_limits<int32_t>::max() - b)
        return std::numeric_limits<int32_t>::max();
    if (b < 0 && a < std::numeric_limits<int32_t>::min() - b)
        return std::numeric_limits<int32_t>::min();
    return int32_t(a + b);
}

constexpr int32_t saturatingSub(int32_t a, int32_t b) {
    if (b < 0 && a > std::numeric_limits<int32_t>::max() + b)
        return std::numeric_limits<int32_t>::max();
    if (b > 0 && a < std::numeric_limits<int32_t>::min() + b)
        return std::numeric_limits<int32_t>::min();
    return int32_t(a - b);
}

constexpr int32_t clampI64(int64_t value) {
    return value > std::numeric_limits<int32_t>::max()
        ? std::numeric_limits<int32_t>::max()
        : value < std::numeric_limits<int32_t>::min()
            ? std::numeric_limits<int32_t>::min() : int32_t(value);
}

constexpr int64_t roundShiftAway(int64_t value, unsigned bits) {
    if (!bits) return value;
    const uint64_t magnitude = value < 0 ? uint64_t(-(value + 1)) + 1u : uint64_t(value);
    const uint64_t rounded = (magnitude + (uint64_t(1) << (bits - 1))) >> bits;
    return value < 0 ? -int64_t(rounded) : int64_t(rounded);
}

constexpr int32_t divideSaturating(int32_t numerator, int32_t denominator) {
    if (denominator == 0) {
        if (numerator == 0) return 0;
        return numerator < 0 ? std::numeric_limits<int32_t>::min()
                             : std::numeric_limits<int32_t>::max();
    }
    if (numerator == std::numeric_limits<int32_t>::min() && denominator == -1)
        return std::numeric_limits<int32_t>::max();
    return numerator / denominator;
}

constexpr Checked<int32_t> divideChecked(int32_t numerator, int32_t denominator) {
    if (denominator == 0 ||
        (numerator == std::numeric_limits<int32_t>::min() && denominator == -1))
        return {divideSaturating(numerator, denominator), false};
    return {numerator / denominator, true};
}

template<class Rep, unsigned FractionBits, class Unit>
class Fixed {
    static_assert(std::is_same<Rep, int32_t>::value, "renderer fixed values use signed 32-bit storage");
    static_assert(FractionBits < 31, "fractional width must leave a sign bit");
    Rep value_{};

    explicit constexpr Fixed(Rep raw, int) : value_(raw) {}

public:
    using rep_type = Rep;
    using unit_type = Unit;
    static constexpr unsigned fraction_bits = FractionBits;

    constexpr Fixed() = default;
    static constexpr Fixed fromRaw(Rep raw) { return Fixed(raw, 0); }
    static constexpr Fixed fromInteger(int32_t integer) {
        constexpr int64_t scale = int64_t(1) << FractionBits;
        return fromRaw(clampI64(int64_t(integer) * scale));
    }
    constexpr Rep raw() const { return value_; }

    template<unsigned NewBits>
    constexpr Fixed<Rep, NewBits, Unit> rescale() const {
        if constexpr (NewBits == FractionBits) {
            return Fixed<Rep, NewBits, Unit>::fromRaw(value_);
        } else if constexpr (NewBits > FractionBits) {
            constexpr unsigned shift = NewBits - FractionBits;
            return Fixed<Rep, NewBits, Unit>::fromRaw(clampI64(int64_t(value_) << shift));
        } else {
            return Fixed<Rep, NewBits, Unit>::fromRaw(
                clampI64(roundShiftAway(value_, FractionBits - NewBits)));
        }
    }

    friend constexpr Fixed operator+(Fixed a, Fixed b) {
        return fromRaw(saturatingAdd(a.value_, b.value_));
    }
    friend constexpr Fixed operator-(Fixed a, Fixed b) {
        return fromRaw(saturatingSub(a.value_, b.value_));
    }
    constexpr Fixed& operator+=(Fixed rhs) { return *this = *this + rhs; }
    constexpr Fixed& operator-=(Fixed rhs) { return *this = *this - rhs; }
    friend constexpr Fixed operator-(Fixed value) {
        return fromRaw(value.value_ == std::numeric_limits<Rep>::min()
            ? std::numeric_limits<Rep>::max() : -value.value_);
    }
    friend constexpr bool operator==(Fixed a, Fixed b) { return a.value_ == b.value_; }
    friend constexpr bool operator!=(Fixed a, Fixed b) { return !(a == b); }
    friend constexpr bool operator<(Fixed a, Fixed b) { return a.value_ < b.value_; }
    friend constexpr bool operator<=(Fixed a, Fixed b) { return a.value_ <= b.value_; }
    friend constexpr bool operator>(Fixed a, Fixed b) { return b < a; }
    friend constexpr bool operator>=(Fixed a, Fixed b) { return b <= a; }
};

template<class Result, class A, class B>
constexpr Result multiply(A a, B b) {
    static_assert(std::is_same<typename A::rep_type, int32_t>::value, "signed input required");
    static_assert(std::is_same<typename B::rep_type, int32_t>::value, "signed input required");
    constexpr unsigned inputBits = A::fraction_bits + B::fraction_bits;
    constexpr unsigned outputBits = Result::fraction_bits;
    const int64_t product = int64_t(a.raw()) * int64_t(b.raw());
    if constexpr (inputBits > outputBits)
        return Result::fromRaw(clampI64(roundShiftAway(product, inputBits - outputBits)));
    else
        return Result::fromRaw(clampI64(product << (outputBits - inputBits)));
}

template<class Result, class A, class B>
constexpr Checked<Result> divide(A numerator, B denominator) {
    constexpr int shift = int(Result::fraction_bits) + int(B::fraction_bits)
                        - int(A::fraction_bits);
    if (denominator.raw() == 0)
        return {Result::fromRaw(divideSaturating(numerator.raw(), 0)), false};
    int64_t scaled = numerator.raw();
    if constexpr (shift >= 0) scaled <<= shift;
    else scaled = roundShiftAway(scaled, unsigned(-shift));
    if (scaled > std::numeric_limits<int32_t>::max() ||
        scaled < std::numeric_limits<int32_t>::min())
        return {Result::fromRaw(scaled < 0 ? std::numeric_limits<int32_t>::min()
                                          : std::numeric_limits<int32_t>::max()), false};
    auto result = divideChecked(int32_t(scaled), denominator.raw());
    return {Result::fromRaw(result.value), result.ok};
}

} // namespace fixed

struct MapCoordTag {};
struct WorldXTag {};
struct RayComponentTag {};
struct RayDistanceTag {};
struct TextureCoordTag {};
struct RayScaleTag {};

using MapCoord = fixed::Fixed<int32_t, 8, MapCoordTag>;
using WorldX = fixed::Fixed<int32_t, 8, WorldXTag>;
using RayComponent = fixed::Fixed<int32_t, 8, RayComponentTag>;
using RayDistance = fixed::Fixed<int32_t, 8, RayDistanceTag>;
using TextureCoord = fixed::Fixed<int32_t, 8, TextureCoordTag>;
using RayScale = fixed::Fixed<int32_t, 16, RayScaleTag>;
using AffineParam = int16_t;

class AffineReference {
    int32_t value_{};
    explicit constexpr AffineReference(int32_t value) : value_(value) {}
public:
    static constexpr fixed::Checked<AffineReference> fromRaw(int32_t value) {
        return {AffineReference(value), value >= -0x08000000 && value <= 0x07ffffff};
    }
    constexpr int32_t raw() const { return value_; }
};
