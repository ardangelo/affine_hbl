#pragma once

#include <cstdint>
#include <limits>

#include "Angle.hpp"
#include "division.hpp"

#if defined(SYS_GBA)
extern "C" {
int32_t tan_approx(uint32_t angle);
int32_t sec_approx(uint32_t angle);
uint32_t _cordic_atan2(int32_t x, int32_t y);
}
#else
#if !defined(SYS_SDL)
#define SYS_SDL 1
#endif
#include <cmath>

inline int32_t tan_approx(uint32_t angle) {
    constexpr double tau = 6.283185307179586476925286766559;
    const double radians = double(uint16_t(angle)) * tau / 65536.0;
    const double scaled = std::tan(radians) * 262144.0;
    if (scaled >= double(std::numeric_limits<int32_t>::max())) return INT32_MAX;
    if (scaled <= double(std::numeric_limits<int32_t>::min())) return INT32_MIN;
    return int32_t(std::lround(scaled));
}
inline int32_t sec_approx(uint32_t angle) {
    constexpr double tau = 6.283185307179586476925286766559;
    const double radians = double(uint16_t(angle)) * tau / 65536.0;
    const double scaled = 262144.0 / std::cos(radians);
    if (scaled >= double(std::numeric_limits<int32_t>::max())) return INT32_MAX;
    return int32_t(std::lround(scaled));
}
inline uint32_t _cordic_atan2(int32_t x, int32_t y) {
    if (x == 0 && y == 0) return 0;
    constexpr double tau = 6.283185307179586476925286766559;
    double turns = std::atan2(double(y), double(x)) / tau;
    if (turns < 0.0) turns += 1.0;
    return uint16_t(std::lround(turns * 65536.0));
}
#endif

inline int32_t tanKernel(SignedAngle angle) {
    int32_t raw = angle.raw();
    if (raw <= -signedAngle45.raw())
        return raw == -signedAngle45.raw() ? -262144 : INT32_MIN;
    if (raw >= signedAngle45.raw())
        return raw == signedAngle45.raw() ? 262144 : INT32_MAX;
    return tan_approx(uint16_t(raw));
}

inline int32_t secKernel(SignedAngle angle) {
    int32_t raw = angle.raw();
    if (raw <= -signedAngle45.raw() || raw >= signedAngle45.raw())
        return (raw == -signedAngle45.raw() || raw == signedAngle45.raw())
            ? 370728 : INT32_MAX;
    return sec_approx(uint16_t(raw));
}

inline Angle cordicAtan2(int32_t y, int32_t x) {
    if (x == 0 && y == 0) return Angle{};
    return Angle{uint16_t(_cordic_atan2(x, y))};
}

inline int32_t tanReduced(Angle angle) {
    if (angle.raw() == 0x4000) return INT32_MAX;
    if (angle.raw() == 0xc000) return INT32_MIN;
    const int32_t reduced = int32_t((uint32_t(angle.raw()) + 0x4000u) & 0x7fffu) - 0x4000;
    const int32_t magnitude = reduced < 0 ? -reduced : reduced;
    if (magnitude <= signedAngle45.raw()) return tanKernel(SignedAngle{int16_t(reduced)});
    const int32_t complement = angle90.raw() - magnitude;
    const int32_t small = tanKernel(SignedAngle{int16_t(complement)});
    const int32_t reciprocalQ16 = fixedRatioQ16(1 << 16, small >> 2);
    if (reciprocalQ16 > (INT32_MAX >> 2)) return reduced < 0 ? INT32_MIN : INT32_MAX;
    const int32_t result = reciprocalQ16 << 2;
    return reduced < 0 ? -result : result;
}

void runTrigSelfTest();
#ifdef SELF_TEST
extern "C" uint16_t trigSelfTestFailures;
#endif
