#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <type_traits>

#include "math/Fp.hpp"
#include "math/Angle.hpp"
#include "math/division.hpp"
#include "math/trig.hpp"

namespace {
struct ATag {};
struct BTag {};
using A8 = fixed::Fixed<int32_t, 8, ATag>;
using B8 = fixed::Fixed<int32_t, 8, BTag>;
using A16 = fixed::Fixed<int32_t, 16, ATag>;
}
int32_t referenceRatioQ16(int32_t numerator, int32_t denominator) {
    if (numerator == 0) return 0;
    if (denominator == 0) return numerator < 0 ? INT32_MIN : INT32_MAX;
    const bool negative = (numerator < 0) != (denominator < 0);
    const uint64_t magnitude = uint64_t(numerator < 0
        ? uint32_t(-(numerator + 1)) + 1u : uint32_t(numerator)) << 16;
    const uint32_t divisor = denominator < 0
        ? uint32_t(-(denominator + 1)) + 1u : uint32_t(denominator);
    const uint64_t quotient = magnitude / divisor;
    if ((!negative && quotient > uint32_t(INT32_MAX)) ||
        (negative && quotient >= 0x80000000u))
        return negative ? INT32_MIN : INT32_MAX;
    return negative ? -int32_t(quotient) : int32_t(quotient);
}

int main() {
    static_assert(!std::is_convertible<A8, B8>::value, "unit tags must not convert");
    static_assert(angle30.raw() == 0x1555 && angle45.raw() == 0x2000);
    static_assert(angle60.raw() == 0x2aab && angle90.raw() == 0x4000);
    static_assert(angle180.raw() == 0x8000);

    assert((A8::fromRaw(INT32_MAX) + A8::fromRaw(1)).raw() == INT32_MAX);
    assert((A8::fromRaw(INT32_MIN) - A8::fromRaw(1)).raw() == INT32_MIN);
    assert(A8::fromRaw(128).rescale<0>().raw() == 1);
    assert(A8::fromRaw(-128).rescale<0>().raw() == -1);
    assert(fixed::multiply<A8>(A8::fromRaw(1), A8::fromRaw(128)).raw() == 1);
    assert(fixed::multiply<A8>(A8::fromRaw(-1), A8::fromRaw(128)).raw() == -1);
    assert(fixed::divideSaturating(0, 0) == 0);
    assert(fixed::divideSaturating(1, 0) == INT32_MAX);
    assert(fixed::divideSaturating(-1, 0) == INT32_MIN);
    assert(fixed::divideSaturating(INT32_MIN, -1) == INT32_MAX);
    assert(fixed::divideSaturating(-7, 3) == -2);
    assert(fixedRatioQ16(1 << 16, 2 << 16) == (1 << 15));
    assert(fixedRatioQ16(-(1 << 16), 2 << 16) == -(1 << 15));
    assert(fixedRatioQ16(0, 0) == 0);
    assert(fixedRatioQ16(1, 0) == INT32_MAX);
    assert(fixedRatioQ16(INT32_MAX, 1) == INT32_MAX);
    assert(fixedRatioQ16(INT32_MIN, 1) == INT32_MIN);
    assert(fixedRatioQ16(INT32_MIN, INT32_MIN) == (1 << 16));
    uint32_t divisionState = 0x6d2b79f5u;
    for (int sample = 0; sample < 20000; ++sample) {
        divisionState = divisionState * 1664525u + 1013904223u;
        const int32_t numerator = int32_t(divisionState);
        divisionState = divisionState * 1664525u + 1013904223u;
        const int32_t denominator = int32_t(divisionState);
        assert(fixedRatioQ16(numerator, denominator) ==
               referenceRatioQ16(numerator, denominator));
    }
    for (unsigned power = 0; power < 31; ++power) {
        const int64_t base = int64_t{1} << power;
        for (int delta = -2; delta <= 2; ++delta) {
            const int64_t candidate = base + delta;
            if (candidate <= 0 || candidate > INT32_MAX) continue;
            const int32_t denominator = int32_t(candidate);
            for (int32_t numerator : {
                    INT32_MIN, -denominator, -1, 1, denominator, INT32_MAX})
                assert(fixedRatioQ16(numerator, denominator) ==
                       referenceRatioQ16(numerator, denominator));
        }
    }
    for (int32_t denominator : {
            1, 2, 3, 7, 255, 256, 257, 65535, 65536, 65537, 1 << 20,
            INT32_MAX}) {
        for (int32_t quotient : {
                0, 1, 2, 0x7fff, 0xffff, INT32_MAX}) {
            for (int delta = -1; delta <= 1; ++delta) {
                const int64_t numerator =
                    int64_t(quotient) * denominator + delta;
                if (numerator < INT32_MIN || numerator > INT32_MAX) continue;
                assert(fixedRatioQ16(int32_t(numerator), denominator) ==
                       referenceRatioQ16(int32_t(numerator), denominator));
                assert(fixedRatioQ16(-int32_t(numerator), denominator) ==
                       referenceRatioQ16(-int32_t(numerator), denominator));
            }
        }
    }

    assert(AffineReference::fromRaw(-0x08000000).ok);
    assert(AffineReference::fromRaw(0x07ffffff).ok);
    assert(!AffineReference::fromRaw(-0x08000001).ok);
    assert(!AffineReference::fromRaw(0x08000000).ok);

    assert(Angle{0xffff} + Angle{1} == Angle{0});
    assert(clampPitch(SignedAngle{0x2000}) == signedAngle30);
    assert(clampPitch(SignedAngle{-0x2000}) == SignedAngle{-0x1555});
    assert(clampVerticalFov(Angle{1}) == angle30);
    assert(clampVerticalFov(Angle{0x5000}) == angle90);

    assert(tanKernel(SignedAngle{}) == 0);
    assert(tanKernel(signedAngle45) == 262144);
    assert(tanKernel(-signedAngle45) == -262144);
    assert(tanKernel(SignedAngle{0x2001}) == INT32_MAX);
    assert(secKernel(signedAngle45) == 370728);
    assert(tanReduced(angle90) == INT32_MAX);
    assert(tanReduced(Angle{0xc000}) == INT32_MIN);
    assert(cordicAtan2(0, 0) == Angle{});
    assert(cordicAtan2(1 << 16, 0) == angle90);
    assert(cordicAtan2(0, -(1 << 16)) == angle180);
    assert(cordicAtan2(-(1 << 16), 0) == Angle{0xc000});
    return 0;
}
