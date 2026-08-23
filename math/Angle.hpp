#pragma once

#include <cstdint>

struct SignedAngle;

struct Angle {
    uint16_t value{};

    constexpr explicit Angle(uint16_t raw = 0) : value(raw) {}
    constexpr uint16_t raw() const { return value; }
    constexpr Angle& operator+=(Angle rhs) { value = uint16_t(value + rhs.value); return *this; }
    constexpr Angle& operator-=(Angle rhs) { value = uint16_t(value - rhs.value); return *this; }
    friend constexpr Angle operator+(Angle lhs, Angle rhs) { return lhs += rhs; }
    friend constexpr Angle operator-(Angle lhs, Angle rhs) { return lhs -= rhs; }
    friend constexpr Angle operator-(Angle angle) { return Angle{uint16_t(-angle.value)}; }
    friend constexpr bool operator==(Angle a, Angle b) { return a.value == b.value; }
    friend constexpr bool operator!=(Angle a, Angle b) { return !(a == b); }
};

struct SignedAngle {
    int16_t value{};

    constexpr explicit SignedAngle(int16_t raw = 0) : value(raw) {}
    constexpr int16_t raw() const { return value; }
    constexpr Angle cyclic() const { return Angle{uint16_t(value)}; }
    friend constexpr SignedAngle operator+(SignedAngle a, SignedAngle b) {
        return SignedAngle{int16_t(uint16_t(a.value) + uint16_t(b.value))};
    }
    friend constexpr SignedAngle operator-(SignedAngle a, SignedAngle b) {
        return SignedAngle{int16_t(uint16_t(a.value) - uint16_t(b.value))};
    }
    friend constexpr SignedAngle operator-(SignedAngle a) {
        return SignedAngle{int16_t(uint16_t(-uint16_t(a.value)))};
    }
    friend constexpr bool operator==(SignedAngle a, SignedAngle b) { return a.value == b.value; }
    friend constexpr bool operator!=(SignedAngle a, SignedAngle b) { return !(a == b); }
    friend constexpr bool operator<(SignedAngle a, SignedAngle b) { return a.value < b.value; }
    friend constexpr bool operator>(SignedAngle a, SignedAngle b) { return b < a; }
};

inline constexpr Angle angle30{0x1555};
inline constexpr Angle angle45{0x2000};
inline constexpr Angle angle60{0x2aab};
inline constexpr Angle angle90{0x4000};
inline constexpr Angle angle180{0x8000};
inline constexpr SignedAngle signedAngle30{0x1555};
inline constexpr SignedAngle signedAngle45{0x2000};

constexpr SignedAngle clampPitch(SignedAngle pitch) {
    return pitch.raw() < -signedAngle30.raw() ? SignedAngle{-signedAngle30.raw()}
         : pitch.raw() > signedAngle30.raw() ? signedAngle30 : pitch;
}

constexpr Angle clampVerticalFov(Angle fov) {
    return fov.raw() < angle30.raw() ? angle30
         : fov.raw() > angle90.raw() ? angle90 : fov;
}
