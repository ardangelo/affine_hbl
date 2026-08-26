#include "division.hpp"

#ifdef SELF_TEST
#include "system/System.hpp"

extern "C" {
EWRAM_DATA uint16_t divisionSelfTestFailures = 0;
EWRAM_DATA uint16_t divisionSelfTestCompleted = 0;
}

namespace {
uint32_t magnitude32(int32_t value) {
    return value < 0 ? uint32_t(-(value + 1)) + 1u : uint32_t(value);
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
uint32_t restoring32(uint64_t dividend, uint32_t divisor) {
    uint32_t quotient = 0;
    for (int bit = 31; bit >= 0; --bit) {
        const uint64_t shifted = uint64_t(divisor) << bit;
        if (dividend >= shifted) {
            dividend -= shifted;
            quotient |= uint32_t(1) << bit;
        }
    }
    return quotient;
}
int32_t referenceRatio(int32_t numerator, int32_t denominator) {
    if (numerator == 0) return 0;
    if (denominator == 0) return numerator < 0 ? INT32_MIN : INT32_MAX;
    const bool negative = (numerator < 0) != (denominator < 0);
    const uint32_t numeratorMagnitude = magnitude32(numerator);
    const uint32_t denominatorMagnitude = magnitude32(denominator);
    if ((uint64_t(numeratorMagnitude) << 16) >=
        (uint64_t(denominatorMagnitude) << 32))
        return negative ? INT32_MIN : INT32_MAX;
    const uint32_t quotient = restoring32(
        uint64_t(numeratorMagnitude) << 16, denominatorMagnitude);
    if ((!negative && quotient > uint32_t(INT32_MAX)) ||
        (negative && quotient >= 0x80000000u))
        return negative ? INT32_MIN : INT32_MAX;
    return negative ? -int32_t(quotient) : int32_t(quotient);
}
int64_t shiftTowardZero(int64_t value, unsigned shift) {
    const uint64_t result = magnitude64(value) >> shift;
    return value < 0 ? -int64_t(result) : int64_t(result);
}
int32_t referenceNormalized(int64_t numerator, int64_t denominator) {
    if (denominator == 0)
        return numerator == 0 ? 0 : numerator < 0 ? INT32_MIN : INT32_MAX;
    const uint64_t n = magnitude64(numerator);
    const uint64_t d = magnitude64(denominator);
    const unsigned bits = bitLength64(n > d ? n : d);
    if (bits > 30) {
        const unsigned shift = bits - 30;
        numerator = shiftTowardZero(numerator, shift);
        denominator = shiftTowardZero(denominator, shift);
    }
    return referenceRatio(int32_t(numerator), int32_t(denominator));
}
uint32_t referenceSpan(uint32_t numerator, uint16_t span) {
    return restoring32(numerator, span);
}
uint64_t multiplyUnsigned32(uint32_t left, uint32_t right) {
    uint64_t product = uint64_t(multiplyWide(
        int32_t(left), int32_t(right)));
    if (left >> 31)
        product += uint64_t(right) << 32;
    if (right >> 31)
        product += uint64_t(left) << 32;
    return product;
}
int32_t referenceScaled(
        int64_t value, int32_t factor, uint64_t divisor) {
    const bool negative = factor < 0;
    if ((value < 0) != negative)
        return value < 0 ? -1 : 1;
    const uint32_t factorMagnitude =
        factor < 0
            ? uint32_t(-(factor + 1)) + 1u
            : uint32_t(factor);
    const uint64_t lowProduct =
        multiplyUnsigned32(factorMagnitude, uint32_t(divisor));
    const uint64_t highProduct =
        multiplyUnsigned32(factorMagnitude, uint32_t(divisor >> 32));
    const uint64_t productHigh =
        (highProduct >> 32) +
        ((lowProduct + (highProduct << 32)) < lowProduct);
    const uint64_t productLow =
        lowProduct + (highProduct << 32);
    const uint64_t valueMagnitude = magnitude64(value);
    if (productHigh == 0 && valueMagnitude == productLow)
        return 0;
    const bool valueMagnitudeLess =
        productHigh != 0 || valueMagnitude < productLow;
    return negative
        ? (valueMagnitudeLess ? 1 : -1)
        : (valueMagnitudeLess ? -1 : 1);
}
void expect(bool condition) {
    if (!condition && divisionSelfTestFailures != 0xffffu)
        ++divisionSelfTestFailures;
}
}

void runDivisionSelfTest() {
    divisionSelfTestFailures = 0;
    divisionSelfTestCompleted = 0;
    constexpr int32_t signedBoundaries[] = {
        INT32_MIN, INT32_MIN + 1, -1073741824, -65537, -65536,
        -3, -2, -1, 0, 1, 2, 3, 65535, 65536, 65537,
        1073741824, INT32_MAX - 1, INT32_MAX
    };
    for (int32_t numerator : signedBoundaries)
        for (int32_t denominator : signedBoundaries)
            expect(fixedRatioQ16(numerator, denominator) ==
                   referenceRatio(numerator, denominator));
    constexpr int64_t wideBoundaries[] = {
        INT64_MIN, INT64_MIN + 1, -(int64_t(1) << 62),
        -(int64_t(1) << 32), -(int64_t(1) << 31),
        -(int64_t(1) << 30), -1, 0, 1,
        int64_t(1) << 29, int64_t(1) << 30,
        int64_t(1) << 31, int64_t(1) << 32,
        int64_t(1) << 62, INT64_MAX
    };
    for (int64_t numerator : wideBoundaries)
        for (int64_t denominator : wideBoundaries)
            expect(normalizedRatioQ16(numerator, denominator) ==
                   referenceNormalized(numerator, denominator));
    constexpr int32_t scaledFactors[] = {
        INT32_MIN, -121, -1, 0, 1, 120, INT32_MAX
    };
    constexpr uint64_t scaledDivisors[] = {
        0, 1, uint64_t(1) << 31, uint64_t(1) << 32,
        uint64_t(1) << 63, UINT64_MAX
    };
    for (int64_t value : wideBoundaries)
        for (int32_t factor : scaledFactors)
            for (uint64_t divisor : scaledDivisors)
                expect(compareScaled64(value, factor, divisor) ==
                       referenceScaled(value, factor, divisor));
    for (uint16_t span = 1; span <= 16; ++span) {
        const uint32_t values[] = {
            0, 1, uint32_t(span - 1), span, uint32_t(span + 1),
            UINT32_MAX - span, UINT32_MAX
        };
        for (uint32_t numerator : values)
            expect(divideSpan16(numerator, span) ==
                   referenceSpan(numerator, span));
    }
    uint32_t state = 0x6d2b79f5u;
    for (uint32_t sample = 0; sample < 20000; ++sample) {
        state = state * 1664525u + 1013904223u;
        const int32_t numerator = int32_t(state);
        state = state * 1664525u + 1013904223u;
        const int32_t denominator = int32_t(state);
        expect(fixedRatioQ16(numerator, denominator) ==
               referenceRatio(numerator, denominator));
        const int64_t wideNumerator =
            (int64_t(numerator) << 32) | state;
        state = state * 1664525u + 1013904223u;
        const int64_t wideDenominator =
            (int64_t(denominator) << 32) | state;
        expect(normalizedRatioQ16(wideNumerator, wideDenominator) ==
               referenceNormalized(wideNumerator, wideDenominator));
        expect(compareScaled64(
                   wideNumerator, denominator,
                   uint64_t(wideDenominator)) ==
               referenceScaled(
                   wideNumerator, denominator,
                   uint64_t(wideDenominator)));
        const uint16_t span = uint16_t(sample % 16u + 1u);
        expect(divideSpan16(state, span) == referenceSpan(state, span));
    }
    divisionSelfTestCompleted = 1;
}
#else
void runDivisionSelfTest() {}
#endif
