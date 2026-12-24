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
uint64_t magnitude64(int64_t value) {
    return value < 0 ? uint64_t(-(value + 1)) + 1u : uint64_t(value);
}
unsigned bitLength64(uint64_t value) {
    unsigned bits = 0;
    if (value >> 32) { value >>= 32; bits += 32; }
    if (value >> 16) { value >>= 16; bits += 16; }
    if (value >> 8) { value >>= 8; bits += 8; }
    if (value >> 4) { value >>= 4; bits += 4; }
    if (value >> 2) { value >>= 2; bits += 2; }
    if (value >> 1) ++bits;
    return bits + unsigned(value != 0);
}
int32_t referenceNormalizedRatioQ16(
        int64_t numerator, int64_t denominator) {
    if (denominator == 0)
        return numerator == 0 ? 0 : numerator < 0 ? INT32_MIN : INT32_MAX;
    const uint64_t n = magnitude64(numerator);
    const uint64_t d = magnitude64(denominator);
    const unsigned bits = bitLength64(n > d ? n : d);
    if (bits > 30) {
        const unsigned shift = bits - 30;
        const uint64_t shiftedN = n >> shift;
        const uint64_t shiftedD = d >> shift;
        numerator = numerator < 0 ? -int64_t(shiftedN) : int64_t(shiftedN);
        denominator = denominator < 0 ? -int64_t(shiftedD) : int64_t(shiftedD);
    }
    return referenceRatioQ16(int32_t(numerator), int32_t(denominator));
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
    assert(divideSpan16(UINT32_MAX, 3) == 1431655765u);
    uint32_t spanState = 0x9e3779b9u;
    for (uint16_t span = 1; span <= 16; ++span) {
        const uint32_t boundaries[] = {
            0u, 1u, uint32_t(span - 1u), uint32_t(span),
            uint32_t(span + 1u), UINT32_MAX - span, UINT32_MAX
        };
        for (uint32_t numerator : boundaries)
            assert(divideSpan16(numerator, span) == numerator / span);
        for (int sample = 0; sample < 20000; ++sample) {
            spanState = spanState * 1664525u + 1013904223u;
            assert(divideSpan16(spanState, span) == spanState / span);
        }
    }
    uint32_t divisionState = 0x6d2b79f5u;
    for (int sample = 0; sample < 20000; ++sample) {
        divisionState = divisionState * 1664525u + 1013904223u;
        const int32_t numerator = int32_t(divisionState);
        divisionState = divisionState * 1664525u + 1013904223u;
        const int32_t denominator = int32_t(divisionState);
        assert(fixedRatioQ16(numerator, denominator) ==
               referenceRatioQ16(numerator, denominator));
    }
    const int64_t normalizedBoundaries[] = {
        INT64_MIN, INT64_MIN + 1, -(int64_t(1) << 62),
        -(int64_t(1) << 32), -(int64_t(1) << 31),
        -(int64_t(1) << 30), -(int64_t(1) << 29),
        -1, 0, 1, (int64_t(1) << 29) - 1,
        int64_t(1) << 29, int64_t(1) << 30,
        int64_t(1) << 31, int64_t(1) << 32,
        int64_t(1) << 62, INT64_MAX
    };
    for (int64_t numerator : normalizedBoundaries)
        for (int64_t denominator : normalizedBoundaries)
            assert(normalizedRatioQ16(numerator, denominator) ==
                   referenceNormalizedRatioQ16(numerator, denominator));
    const int32_t scaledFactors[] = {
        INT32_MIN, -121, -1, 0, 1, 120, INT32_MAX
    };
    const uint64_t scaledDivisors[] = {
        0, 1, uint64_t(1) << 31, uint64_t(1) << 32,
        uint64_t(1) << 63, UINT64_MAX
    };
    for (int64_t value : normalizedBoundaries)
        for (int32_t factor : scaledFactors)
            for (uint64_t divisor : scaledDivisors) {
                const __int128 product =
                    __int128(factor) * divisor;
                const int32_t expected =
                    __int128(value) < product ? -1 :
                    __int128(value) > product ? 1 : 0;
                assert(compareScaled64(value, factor, divisor) == expected);
            }
    uint32_t normalizedState = 0x243f6a88u;
    for (int sample = 0; sample < 20000; ++sample) {
        normalizedState = normalizedState * 1664525u + 1013904223u;
        uint64_t numeratorBits = uint64_t(normalizedState) << 32;
        normalizedState = normalizedState * 1664525u + 1013904223u;
        numeratorBits |= normalizedState;
        normalizedState = normalizedState * 1664525u + 1013904223u;
        uint64_t denominatorBits = uint64_t(normalizedState) << 32;
        normalizedState = normalizedState * 1664525u + 1013904223u;
        denominatorBits |= normalizedState;
        const int64_t numerator = int64_t(numeratorBits);
        const int64_t denominator = int64_t(denominatorBits);
        assert(normalizedRatioQ16(numerator, denominator) ==
               referenceNormalizedRatioQ16(numerator, denominator));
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
    assert(cordicAtan2(0, 1 << 16) == Angle{});
    assert(cordicAtan2(1 << 16, 0) == angle90);
    assert(cordicAtan2(0, -(1 << 16)) == angle180);
    assert(cordicAtan2(-(1 << 16), 0) == Angle{0xc000});
    return 0;
}
