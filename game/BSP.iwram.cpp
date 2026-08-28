#include "BSP.hpp"
#include "World.hpp"
#include "Benchmark.hpp"

#include <climits>
#include <array>

#include "math/division.hpp"

bool clipAffineRows(uint8_t& first, uint8_t& last,
                    int64_t intercept, int64_t step, bool strictPositive) {
    const auto passes = [strictPositive](int64_t value) {
        return strictPositive ? value > 0 : value >= 0;
    };
    const auto valueAt = [intercept, step](uint8_t row) {
        return intercept + step * row;
    };
    if (first > last) return false;
    if (step == 0) return passes(intercept);
    if (step > 0) {
        if (!passes(valueAt(last))) return false;
        if (passes(valueAt(first))) return true;
        uint8_t low = first, high = last;
        while (low < high) {
            const uint8_t middle = uint8_t(low + (high - low) / 2);
            if (passes(valueAt(middle))) high = middle;
            else low = uint8_t(middle + 1);
        }
        first = low;
        return true;
    }
    if (!passes(valueAt(first))) return false;
    if (passes(valueAt(last))) return true;
    uint8_t low = first, high = last;
    while (low < high) {
        const uint8_t middle = uint8_t(low + (high - low + 1) / 2);
        if (passes(valueAt(middle))) low = middle;
        else high = uint8_t(middle - 1);
    }
    last = low;
    return true;
}

namespace {
constexpr std::array<uint8_t, 160>
buildDistanceBoosts() {
    std::array<uint8_t, 160> boosts{};
    for (uint16_t distance = 0;
         distance < boosts.size();
         ++distance) {
        const uint8_t boost =
            uint8_t(distance / 10u);
        boosts[distance] =
            boost < 8 ? boost : 8;
    }
    return boosts;
}
#ifdef SYS_GBA
__attribute__((section(".iwram")))
#endif
const auto DistanceBoosts =
    buildDistanceBoosts();
int64_t cross(int32_t ay, int32_t az, int32_t by, int32_t bz) {
    return int64_t(ay) * bz - int64_t(az) * by;
}
uint64_t magnitude(int64_t value) {
    return value < 0 ? uint64_t(-(value + 1)) + 1u : uint64_t(value);
}
unsigned bitLength(uint64_t value) {
    unsigned bits = 0;
    if (value >> 32) { value >>= 32; bits += 32; }
    if (value >> 16) { value >>= 16; bits += 16; }
    if (value >> 8) { value >>= 8; bits += 8; }
    if (value >> 4) { value >>= 4; bits += 4; }
    if (value >> 2) { value >>= 2; bits += 2; }
    if (value >> 1) ++bits;
    return bits + unsigned(value != 0);
}
int64_t shiftTowardZero(int64_t value, unsigned shift) {
    const uint64_t shifted = magnitude(value) >> shift;
    return value < 0 ? -int64_t(shifted) : int64_t(shifted);
}
struct ParameterStepper {
    int32_t value;
    int32_t step;
    uint32_t remainder;
    uint32_t error;
    uint16_t span;
    bool negative;

    ParameterStepper(int32_t first, int32_t last, uint16_t rowSpan)
        : value(first), step(0), remainder(0), error(0),
          span(rowSpan), negative(last < first) {
        if (span == 0) return;
        const uint32_t distance = negative
            ? uint32_t(first - last) : uint32_t(last - first);
        const uint32_t magnitudeStep = divideSpan16(distance, span);
        step = negative ? -int32_t(magnitudeStep) : int32_t(magnitudeStep);
        remainder = distance - magnitudeStep * span;
    }

    int32_t current() const { return value; }
    void advance(uint16_t count = 1) {
        if (span == 0) return;
        value += step * count;
        const uint32_t accumulated = error + remainder * count;
        uint32_t carry;
        if (count == 1) {
            carry = accumulated >= span;
            error = accumulated - carry * span;
        } else {
            carry = divideSpan16(accumulated, span);
            error = accumulated - carry * span;
        }
        value += negative ? -int32_t(carry) : int32_t(carry);
    }
};
int64_t multiply32x64(int32_t factor, int64_t value) {
    const bool negative = (factor < 0) != (value < 0);
    const uint32_t a = factor < 0
        ? uint32_t(-(factor + 1)) + 1u : uint32_t(factor);
    const uint64_t b = magnitude(value);
#ifdef SYS_GBA
    uint32_t low;
    uint32_t high;
    uint32_t upper;
    asm("umull %0, %1, %2, %3"
        : "=&r"(low), "=&r"(high)
        : "r"(a), "r"(uint32_t(b)));
    asm("mul %0, %1, %2"
        : "=&r"(upper)
        : "r"(a), "r"(uint32_t(b >> 32)));
    high += upper;
    const uint64_t product = (uint64_t(high) << 32) | low;
#else
    const uint64_t product = uint64_t(a) * b;
#endif
    return negative ? -int64_t(product) : int64_t(product);
}
struct WideProduct {
    uint64_t high;
    uint64_t low;
};
WideProduct multiply64x64(
        uint64_t first, uint64_t second) {
    const uint32_t firstLow = uint32_t(first);
    const uint32_t firstHigh =
        uint32_t(first >> 32);
    const uint32_t secondLow =
        uint32_t(second);
    const uint32_t secondHigh =
        uint32_t(second >> 32);
    const uint64_t lowProduct =
        uint64_t(firstLow) * secondLow;
    const uint64_t firstMiddle =
        uint64_t(firstHigh) * secondLow;
    const uint64_t secondMiddle =
        uint64_t(firstLow) * secondHigh;
    uint64_t low =
        lowProduct + (firstMiddle << 32);
    uint64_t high =
        uint64_t(firstHigh) * secondHigh +
        (firstMiddle >> 32) +
        (low < lowProduct);
    const uint64_t previousLow = low;
    low += secondMiddle << 32;
    high += (secondMiddle >> 32) +
        (low < previousLow);
    return {high, low};
}
bool lessThan(
        const WideProduct& first,
        const WideProduct& second) {
    return first.high != second.high
        ? first.high < second.high
        : first.low < second.low;
}
bool equalTo(
        const WideProduct& first,
        const WideProduct& second) {
    return first.high == second.high &&
        first.low == second.low;
}

#ifdef SYS_GBA
__attribute__((noinline, optimize("no-unroll-loops")))
#else
__attribute__((noinline))
#endif
uint16_t divideBounded8(uint64_t numerator, uint64_t denominator) {
    uint16_t quotient = 0;
    for (int bit = 7; bit >= 0; --bit) {
        if ((numerator >> bit) >= denominator) {
            numerator -= denominator << bit;
            quotient |= uint16_t(1u << bit);
        }
    }
    return quotient;
}
struct RationalStepper {
    int64_t remainder;
    int64_t remainderStep;
    int64_t divisor;
    int32_t quotient;
    int32_t quotientStep;
    bool narrow;

    RationalStepper(int64_t first, int64_t step, uint64_t denominator)
        : remainder(first), remainderStep(step),
          divisor(int64_t(denominator)), quotient(0), quotientStep(0),
          narrow(false) {
        if (first == 0 && step == 0) return;
        normalize(remainder, quotient, 120);
        normalize(remainderStep, quotientStep, 240);
        narrow = denominator <= uint32_t(INT32_MAX) &&
            remainder >= 0 &&
            remainder < divisor &&
            remainderStep >= 0 &&
            remainderStep < divisor;
    }

    __attribute__((noinline))
    void normalize(int64_t& value, int32_t& whole, int32_t limit) {
        const int64_t raw = value + multiply32x64(whole, divisor);
        const int64_t limitProduct = multiply32x64(limit, divisor);
        if (raw >= limitProduct) {
            whole = limit;
            value = raw - limitProduct;
            return;
        }
        if (raw <= -limitProduct) {
            whole = -limit;
            value = raw + limitProduct;
            return;
        }

        const uint64_t rawMagnitude = magnitude(raw);
        const uint16_t quotientMagnitude =
            divideBounded8(rawMagnitude, uint64_t(divisor));
        const uint64_t remaining = rawMagnitude -
            uint64_t(multiply32x64(quotientMagnitude, divisor));
        if (raw >= 0) {
            whole = int32_t(quotientMagnitude);
            value = int64_t(remaining);
        } else if (remaining == 0) {
            whole = -int32_t(quotientMagnitude);
            value = 0;
        } else {
            whole = -int32_t(quotientMagnitude) - 1;
            value = divisor - int64_t(remaining);
        }
    }
    uint8_t windowCeil() const {
        if (quotient <= -120)
            return quotient == -120 &&
                remainder > 0 ? 1 : 0;
        if (quotient >= 120) return 240;
        return uint8_t(
            quotient + 120 +
            int32_t(remainder != 0));
    }
    uint8_t mirroredFloorWindow() const {
        if (quotient >= 120) return 0;
        if (quotient <= -120) return 240;
        return uint8_t(120 - quotient);
    }
    void advance() {
        if (remainderStep == 0 && quotientStep == 0) return;
        quotient += quotientStep;
        if (narrow) {
            const uint32_t adjusted =
                uint32_t(remainder) +
                uint32_t(remainderStep);
            remainder = adjusted;
            if (adjusted < uint32_t(divisor))
                return;
            if (quotient < 120) {
                ++quotient;
                remainder =
                    adjusted - uint32_t(divisor);
                return;
            }
            narrow = false;
        } else {
            remainder += remainderStep;
            if (remainder >= 0 &&
                remainder < divisor)
                return;
        }
        if (remainder >= divisor &&
            quotient < 120) {
            const int64_t adjusted =
                remainder - divisor;
            if (adjusted < divisor) {
                ++quotient;
                remainder = adjusted;
                return;
            }
        }
        if (quotient >= 120 &&
            remainder >= divisor) {
            remainder += multiply32x64(
                int32_t(quotient) - 120,
                divisor);
            quotient = 120;
            return;
        }
        if (quotient <= -120 &&
            remainder < 0) {
            remainder += multiply32x64(
                int32_t(quotient) + 120,
                divisor);
            quotient = -120;
            return;
        }
        normalize(remainder, quotient, 120);
    }
};

void increment(uint16_t& value) {
    if (value != 0xffffu) ++value;
}
bool checkedAdd(int64_t a, int64_t b, int32_t& result) {
    const int64_t value = a + b;
    if (value < INT32_MIN || value > INT32_MAX) return false;
    result = int32_t(value);
    return true;
}
struct SurfaceBuildContext {
    int32_t xBase;
    int32_t uBegin;
    int32_t uEnd;
    int32_t vBase;
    int32_t vLimit;
    int32_t texelsPerUnitQ8;
};
bool prepareSurface(const bsp::RenderSurface& surface, const Camera& camera,
                    SurfaceBuildContext& context) {
    const int64_t cameraOffsetScaled = fixed::roundShiftAway(
        (int64_t(camera.x.raw()) - surface.xLeftQ8) *
            surface.texelsPerUnitQ8,
        8);
    const int32_t uBegin = int32_t(surface.materialU0) << 8;
    int32_t xBase;
    int32_t uEnd;
    if (!checkedAdd(uBegin, cameraOffsetScaled, xBase) ||
        !checkedAdd(
            uBegin,
            fixed::roundShiftAway(
                int64_t(surface.xRightQ8 - surface.xLeftQ8) *
                    surface.texelsPerUnitQ8,
                8),
            uEnd))
        return false;
    context = {
        xBase,
        uBegin,
        uEnd,
        int32_t(surface.materialV0) << 8,
        int32_t(surface.materialV1 - surface.materialV0) << 8,
        surface.texelsPerUnitQ8
    };
    return true;
}

bool buildLayerLine(const SurfaceBuildContext& context,
                    int32_t lambda, int32_t localV,
                    uint8_t left, uint8_t right,
                    AffineLayerLine& output) {
    int32_t pa = fixed::clampI64(shiftTowardZero(
        int64_t(lambda) * context.texelsPerUnitQ8, 16));
    if (pa < INT16_MIN || pa > INT16_MAX ||
        localV < 0 || localV >= context.vLimit)
        return false;
    const int32_t y = context.vBase + localV;
    const int32_t sampleSpan =
        int32_t(right - left - 1);
    while (pa > 0 &&
           pa * sampleSpan >=
               context.uEnd - context.uBegin)
        --pa;
    const int64_t xWide =
        int64_t(context.xBase) -
        int64_t(pa) * 120;
    if (xWide < INT32_MIN ||
        xWide > INT32_MAX)
        return false;
    int32_t x = int32_t(xWide);
    const int32_t xMinimum = context.uBegin - pa * int32_t(left);
    const int32_t xMaximum = context.uEnd - 1 - pa * int32_t(right - 1);
    if (x < xMinimum) x = xMinimum;
    if (x > xMaximum) x = xMaximum;
    const auto affineX = AffineReference::fromRaw(x);
    const auto affineY = AffineReference::fromRaw(y);
    if (!affineX.ok || !affineY.ok) return false;
    output = {int16_t(pa), left, right, affineX.value.raw(), affineY.value.raw()};
    return true;
}
bool buildUnitSurfaceLine(const SurfaceBuildContext& context,
                          int32_t lambda, int32_t mu,
                          uint8_t left, uint8_t right,
                          AffineLayerLine& output) {
    int32_t pa = lambda >> 6;
    const int32_t localV = (mu + 2) >> 2;
    if (pa > INT16_MAX ||
        localV >= context.vLimit)
        return false;
    const int32_t sampleSpan =
        int32_t(right - left - 1);
    if (pa > 0 &&
        pa * sampleSpan >=
            context.uEnd - context.uBegin)
        pa = fixedRatioQ16(
            context.uEnd - context.uBegin - 1,
            sampleSpan << 16);
    int32_t x =
        context.xBase - pa * 120;
    const int32_t xMinimum =
        context.uBegin - pa * int32_t(left);
    const int32_t xMaximum =
        context.uEnd - 1 - pa * int32_t(right - 1);
    if (x < xMinimum) x = xMinimum;
    if (x > xMaximum) x = xMaximum;
    output = {
        int16_t(pa), left, right, x,
        context.vBase + localV};
    return true;
}
struct ViewProjection {
    int32_t rayY, rayZ;
    int32_t rayStepY, rayStepZ;
};
struct ProjectedEdge {
    int64_t lambdaNumerator;
    int64_t denominator;
    int64_t denominatorStep;
    int64_t muNumerator;
    int64_t muStep;
    bsp::LinedefId linedef;
    uint8_t firstRow;
    uint8_t lastRow;
};
struct PortalRow {
    bsp::SectorId sector;
    bsp::LinedefId enteredThrough;
    uint8_t depth;
    uint8_t clipLeft;
    uint8_t clipRight;
    uint8_t visible;
};
constexpr bsp::SidedefId surfaceFor(const bsp::MapData& map,
                                    const bsp::Linedef& line,
                                    uint8_t side, bsp::LayerId layer) {
    for (uint8_t index = 0; index < line.sidedefCount; ++index) {
        const bsp::SidedefId id = uint16_t(line.sidedefOffset + index);
        const auto& surface = map.renderSurfaces[id];
        if (surface.side == side && surface.layer == layer) return id;
    }
    return bsp::InvalidId;
}
uint8_t surfaceLightLevel(uint8_t lightingGroup, uint8_t baseLevel,
                          uint16_t row, uint8_t horizonRow) {
    if (lightingGroup != uint8_t(bsp::LightingGroup::Horizontal))
        return baseLevel;
    const uint16_t distance = row > horizonRow
        ? uint16_t(row - horizonRow) : uint16_t(horizonRow - row);
    const uint8_t brightened =
        uint8_t(baseLevel + DistanceBoosts[distance]);
    return brightened < 31 ? brightened : 31;
}

bool projectLinedef(const bsp::MapData& map, const Camera& camera,
                    const ViewProjection& view, bsp::LinedefId lineId,
                    ProjectedEdge& output) {
    if (lineId >= map.linedefs.count) return false;
    const auto& line = map.linedefs[lineId];
    if (line.v0 >= map.vertices.count || line.v1 >= map.vertices.count)
        return false;
    const bool clipsNear = line.backSector == bsp::InvalidId;
    const auto& a = map.vertices[line.v0];
    const auto& b = map.vertices[line.v1];
    const int32_t sy = b.y - a.y, sz = b.z - a.z;
    const int32_t cy = a.y - camera.y.raw(), cz = a.z - camera.z.raw();
    output.lambdaNumerator = cross(cy, cz, sy, sz);
    output.denominator = cross(view.rayY, view.rayZ, sy, sz);
    output.denominatorStep = cross(view.rayStepY, view.rayStepZ, sy, sz);
    output.muNumerator = cross(cy, cz, view.rayY, view.rayZ);
    output.muStep = cross(cy, cz, view.rayStepY, view.rayStepZ);
    output.linedef = lineId;
    uint8_t first = 0, last = 159;
    const int64_t numerator = output.lambdaNumerator;
    // Normalize the Q16 segment cross to the ray denominator's Q32 scale.
    const int64_t nearNumerator = numerator * 65536;
    if (numerator > 0) {
        if (!clipAffineRows(first, last, output.denominator, output.denominatorStep, true) ||
            !clipAffineRows(first, last, output.muNumerator, output.muStep, false) ||
            !clipAffineRows(first, last, output.denominator - output.muNumerator,
                            output.denominatorStep - output.muStep, false) ||
            (clipsNear &&
             !clipAffineRows(first, last, 4 * nearNumerator - output.denominator,
                             -output.denominatorStep, false)))
            return false;
    } else if (numerator < 0) {
        if (!clipAffineRows(first, last, -output.denominator, -output.denominatorStep, true) ||
            !clipAffineRows(first, last, -output.muNumerator, -output.muStep, false) ||
            !clipAffineRows(first, last, output.muNumerator - output.denominator,
                            output.muStep - output.denominatorStep, false) ||
            (clipsNear &&
             !clipAffineRows(first, last, output.denominator - 4 * nearNumerator,
                             output.denominatorStep, false)))
            return false;
    } else {
        return false;
    }
    output.firstRow = first;
    output.lastRow = last;
    return true;
}
constexpr uint16_t GeometryAnchorRows = 16;
constexpr uint8_t GeometryAnchorCount = 11;
struct GeometryRatioCache {
    int32_t lambda[
        bsp::MaxSectorBoundaryEdges][
            GeometryAnchorCount];
    int32_t mu[
        bsp::MaxSectorBoundaryEdges][
            GeometryAnchorCount];
    uint16_t valid[
        bsp::MaxSectorBoundaryEdges];
};
#ifdef SYS_GBA
__attribute__((section(".ewram")))
#endif
GeometryRatioCache GeometryRatios{};

void geometryRatiosAt(
        const ProjectedEdge& segment,
        uint8_t segmentIndex,
        uint16_t row,
        int32_t& lambda,
        int32_t& mu) {
    const uint8_t anchorIndex = uint8_t(
        (row - segment.firstRow +
         GeometryAnchorRows - 1) /
        GeometryAnchorRows);
    const uint16_t bit =
        uint16_t(1u << anchorIndex);
    if ((GeometryRatios.valid[
             segmentIndex] & bit) == 0) {
        const int64_t denominator =
            segment.denominator +
            segment.denominatorStep * row;
        GeometryRatios.lambda[
            segmentIndex][anchorIndex] =
            normalizedRatioQ16(
                segment.lambdaNumerator * 1024,
                denominator);
        GeometryRatios.mu[
            segmentIndex][anchorIndex] =
            normalizedRatioQ16(
                segment.muNumerator +
                    segment.muStep * row,
                denominator);
        GeometryRatios.valid[
            segmentIndex] |= bit;
    }
    lambda = GeometryRatios.lambda[
        segmentIndex][anchorIndex];
    mu = GeometryRatios.mu[
        segmentIndex][anchorIndex];
}

bool emittedLambdaEligible(
        int64_t numerator,
        int64_t denominator,
        bool solid) {
    uint64_t numeratorMagnitude =
        magnitude(numerator);
    uint64_t denominatorMagnitude =
        magnitude(denominator);
    const uint64_t largest =
        numeratorMagnitude >
                denominatorMagnitude
            ? numeratorMagnitude
            : denominatorMagnitude;
    const unsigned bits =
        bitLength(largest);
    if (bits > 30) {
        const unsigned shift = bits - 30;
        numeratorMagnitude >>= shift;
        denominatorMagnitude >>= shift;
    }
    if (denominatorMagnitude == 0)
        return numeratorMagnitude != 0;
    return solid
        ? numeratorMagnitude * 256u >=
            denominatorMagnitude
        : numeratorMagnitude * 65536u >=
            denominatorMagnitude;
}
bool projectedHitAt(
        const bsp::MapData& map,
        const ProjectedEdge& segment,
        uint16_t row,
        int64_t& denominator,
        uint16_t& eligibilityLast) {
    if (row < segment.firstRow ||
        row > segment.lastRow)
        return false;
    eligibilityLast = row;
    denominator =
        segment.denominator +
        segment.denominatorStep * row;
    const int64_t orientedDenominator =
        segment.lambdaNumerator > 0
            ? denominator : -denominator;
    if (orientedDenominator <= 0)
        return false;
    const auto& line =
        map.linedefs[segment.linedef];
    if (line.backSector ==
            bsp::InvalidId &&
        uint64_t(orientedDenominator) >
            magnitude(
                segment.lambdaNumerator) *
                262144u)
        return false;
    const uint16_t firstAnchor =
        uint16_t(
            segment.firstRow +
            ((row - segment.firstRow) /
             GeometryAnchorRows) *
                GeometryAnchorRows);
    uint16_t anchorLast = uint16_t(
        firstAnchor + GeometryAnchorRows);
    if (anchorLast > segment.lastRow)
        anchorLast = segment.lastRow;
    const uint16_t span =
        uint16_t(
            anchorLast - firstAnchor);
    const int64_t scaledNumerator =
        segment.lambdaNumerator * 1024;
    const int64_t firstDenominator =
        segment.denominator +
        segment.denominatorStep *
            firstAnchor;
    const int64_t lastDenominator =
        firstDenominator +
        segment.denominatorStep * span;
    const bool solid =
        line.backSector == bsp::InvalidId;
    const bool firstEligible =
        emittedLambdaEligible(
            scaledNumerator,
            firstDenominator, solid);
    const bool lastEligible =
        emittedLambdaEligible(
            scaledNumerator,
            lastDenominator, solid);
    eligibilityLast = anchorLast;
    if (firstEligible == lastEligible) {
        int64_t probeDenominator =
            lastDenominator;
        while (eligibilityLast <
               segment.lastRow) {
            uint16_t nextRow = uint16_t(
                eligibilityLast +
                GeometryAnchorRows);
            if (nextRow > segment.lastRow)
                nextRow = segment.lastRow;
            probeDenominator +=
                segment.denominatorStep *
                uint16_t(
                    nextRow -
                    eligibilityLast);
            if (emittedLambdaEligible(
                    scaledNumerator,
                    probeDenominator, solid) !=
                    firstEligible)
                break;
            eligibilityLast = nextRow;
        }
        return firstEligible;
    }
    ParameterStepper lambdaStepper{
        normalizedRatioQ16(
            scaledNumerator,
            firstDenominator),
        normalizedRatioQ16(
            scaledNumerator,
            lastDenominator),
        span
    };
    lambdaStepper.advance(
        uint16_t(row - firstAnchor));
    const auto eligible =
        [solid](int32_t lambda) {
            return solid
                ? lambda >= 256
                : lambda > 0;
        };
    const bool currentEligible =
        eligible(lambdaStepper.current());
    for (uint16_t nextRow =
             uint16_t(row + 1);
         nextRow <= anchorLast;
         ++nextRow) {
        lambdaStepper.advance();
        if (eligible(
                lambdaStepper.current()) ==
                currentEligible)
            continue;
        eligibilityLast =
            uint16_t(nextRow - 1);
        break;
    }
    return currentEligible;
}
bool projectedDepthBefore(
        const ProjectedEdge& candidate,
        int64_t candidateDenominator,
        const ProjectedEdge& current,
        int64_t currentDenominator) {
    const uint64_t candidateNumerator =
        magnitude(
            candidate.lambdaNumerator);
    const uint64_t currentNumerator =
        magnitude(
            current.lambdaNumerator);
    const uint64_t candidateDivisor =
        magnitude(candidateDenominator);
    const uint64_t currentDivisor =
        magnitude(currentDenominator);
    if (((candidateNumerator |
          currentNumerator |
          candidateDivisor |
          currentDivisor) >> 32) == 0) {
        const uint64_t candidateDepth =
            uint64_t(uint32_t(
                candidateNumerator)) *
            uint32_t(currentDivisor);
        const uint64_t currentDepth =
            uint64_t(uint32_t(
                currentNumerator)) *
            uint32_t(candidateDivisor);
        if (candidateDepth != currentDepth)
            return candidateDepth <
                currentDepth;
        return candidate.linedef <
            current.linedef;
    }
    const WideProduct candidateDepth =
        multiply64x64(
            candidateNumerator,
            currentDivisor);
    const WideProduct currentDepth =
        multiply64x64(
            currentNumerator,
            candidateDivisor);
    if (!equalTo(
            candidateDepth, currentDepth))
        return lessThan(
            candidateDepth, currentDepth);
    return candidate.linedef <
        current.linedef;
}
struct ProjectedWindowContext {
    int32_t leftDelta;
    int32_t rightDelta;
    uint64_t edgeDivisor;
    bool symmetricEdges;
    bool negativeLambda;
};
__attribute__((noinline)) int32_t compareWindowScaled(
        int64_t value, int32_t factor, uint64_t divisor) {
    constexpr uint64_t FastDivisorLimit =
        uint64_t(INT64_MAX) / 121u;
    if (divisor <= FastDivisorLimit) {
        const int64_t scaled =
            multiply32x64(factor, int64_t(divisor));
        return value < scaled ? -1 : value > scaled ? 1 : 0;
    }
    return compareScaled64(value, factor, divisor);
}
__attribute__((noinline))
bool projectedWindowIntersects(
        const ProjectedWindowContext& context,
        int64_t denominator,
        uint8_t clipLeft,
        uint8_t clipRight) {
    const int64_t orientedDenominator =
        context.negativeLambda
            ? -denominator : denominator;
    const int64_t leftNumerator =
        multiply32x64(
            context.leftDelta,
            orientedDenominator);
    if (compareWindowScaled(
            leftNumerator,
            int32_t(clipRight) - 121,
            context.edgeDivisor) > 0)
        return false;
    if (context.symmetricEdges)
        return compareWindowScaled(
            leftNumerator,
            120 - int32_t(clipLeft),
            context.edgeDivisor) < 0;
    return compareWindowScaled(
        multiply32x64(
            context.rightDelta,
            orientedDenominator),
        int32_t(clipLeft) - 120,
        context.edgeDivisor) > 0;
}
__attribute__((noinline))
bool projectedWindowInterval(
        const ProjectedEdge& segment,
        const Camera& camera,
        const bsp::Layer& layer,
        uint16_t row,
        int64_t denominator,
        uint16_t& intervalLast,
        const PortalRow (&rows)[160]) {
    const int32_t leftDelta =
        layer.xOffset - camera.x.raw();
    const int32_t rightDelta =
        layer.xOffset + layer.xWidth -
            camera.x.raw();
    const ProjectedWindowContext context{
        leftDelta,
        rightDelta,
        magnitude(segment.lambdaNumerator) *
            262144u,
        int64_t(leftDelta) + rightDelta == 0,
        segment.lambdaNumerator < 0
    };
    const bool intersects =
        projectedWindowIntersects(
            context, denominator,
            rows[row].clipLeft,
            rows[row].clipRight);
    int64_t probeDenominator = denominator;
    if (intersects) {
        if (row < intervalLast) {
            const int64_t lastDenominator =
                denominator +
                segment.denominatorStep *
                    uint16_t(intervalLast - row);
            if (projectedWindowIntersects(
                    context, lastDenominator,
                    rows[intervalLast].clipLeft,
                    rows[intervalLast].clipRight))
                return true;
        }
        while (row < intervalLast) {
            ++row;
            probeDenominator +=
                segment.denominatorStep;
            if (!projectedWindowIntersects(
                    context, probeDenominator,
                    rows[row].clipLeft,
                    rows[row].clipRight)) {
                intervalLast =
                    uint16_t(row - 1);
                break;
            }
        }
        return true;
    }
    while (row < intervalLast) {
        ++row;
        probeDenominator +=
            segment.denominatorStep;
        if (projectedWindowIntersects(
                context, probeDenominator,
                rows[row].clipLeft,
                rows[row].clipRight)) {
            intervalLast = uint16_t(row - 1);
            break;
        }
    }
    return false;
}

void renderVisibleRun(
        const bsp::MapData& map,
        const ProjectedEdge& segment,
        uint8_t segmentIndex,
        const Camera& camera,
        const bsp::Sector& rootSector,
        bsp::SectorId candidateSector,
        uint8_t renderDepth,
        uint8_t horizonRow,
        uint16_t firstRow,
        uint16_t lastRow,
        PortalRow (&rows)[160],
        RenderFrame& frame,
        LightingFrame& lighting,
        uint16_t& rejectedHits) {
    const int64_t denominator =
        segment.denominator +
        segment.denominatorStep * firstRow;
    const int64_t orientedDenominator =
        segment.lambdaNumerator > 0
            ? denominator : -denominator;
    const int64_t orientedDenominatorStep =
        segment.lambdaNumerator > 0
            ? segment.denominatorStep
            : -segment.denominatorStep;
    const uint64_t edgeDivisor =
        magnitude(segment.lambdaNumerator) *
        262144u;
    const auto& line =
        map.linedefs[segment.linedef];
    const uint8_t side =
        line.frontSector == candidateSector ? 0 : 1;
    const bsp::LayerId layerId =
        map.layerStacks[uint16_t(
            rootSector.stackOffset +
            renderDepth)];
    const auto& layer = map.layers[layerId];
    const bsp::SidedefId sidedef =
        surfaceFor(map, line, side, layerId);
    const bsp::RenderSurface* surface =
        sidedef == bsp::InvalidId
            ? nullptr
            : &map.renderSurfaces[sidedef];
    SurfaceBuildContext buildContext;
    const bool surfaceReady =
        surface != nullptr &&
        prepareSurface(
            *surface, camera, buildContext);
    const bool unitSurface =
        surfaceReady &&
        surface->texelsPerUnitQ8 == 1024 &&
        surface->textureV0Q8 == 0 &&
        surface->textureVDeltaQ8 == 16384 &&
        buildContext.xBase >= INT32_MIN + 3932040 &&
        buildContext.xBase <= INT32_MAX - 3932160;
    const uint8_t surfaceLightingGroup = surface != nullptr
        ? surface->lightingGroup : InvalidLightingGroup;
    const uint8_t surfaceBaseLight =
        map.sectors[candidateSector].lightLevel;
    const bsp::SectorId destination =
        side == 0
            ? line.backSector
            : line.frontSector;
    const int32_t leftDelta =
        layer.xOffset - camera.x.raw();
    const int32_t rightDelta =
        layer.xOffset + layer.xWidth -
        camera.x.raw();
    const bool symmetricEdges =
        int64_t(leftDelta) + rightDelta == 0;
    const bool rightEdgeStationary =
        symmetricEdges || rightDelta == 0;
    const bool entersPortal =
        destination != bsp::InvalidId &&
        destination != candidateSector &&
        renderDepth == 0 &&
        rootSector.stackCount > 1;
    RationalStepper leftEdge{
        multiply32x64(
            leftDelta, orientedDenominator),
        multiply32x64(
            leftDelta,
            orientedDenominatorStep),
        edgeDivisor
    };
    RationalStepper rightEdge{
        rightEdgeStationary
            ? 0
            : multiply32x64(
                rightDelta,
                orientedDenominator),
        rightEdgeStationary
            ? 0
            : multiply32x64(
                rightDelta,
                orientedDenominatorStep),
        edgeDivisor
    };
    // Keep interpolation anchored to the projected segment rather than
    // the visible sub-run so run splitting cannot change output values.
    const uint16_t firstAnchor =
        uint16_t(
            segment.firstRow +
            ((firstRow -
              segment.firstRow) /
             GeometryAnchorRows) *
                GeometryAnchorRows);
    uint16_t anchorLast = uint16_t(
        firstAnchor + GeometryAnchorRows);
    if (anchorLast > segment.lastRow)
        anchorLast = segment.lastRow;
    int32_t anchorStartLambda;
    int32_t anchorStartMu;
    geometryRatiosAt(
        segment, segmentIndex, firstAnchor,
        anchorStartLambda, anchorStartMu);
    int32_t anchorEndLambda;
    int32_t anchorEndMu;
    geometryRatiosAt(
        segment, segmentIndex, anchorLast,
        anchorEndLambda, anchorEndMu);
    const uint16_t anchorSpan =
        uint16_t(anchorLast - firstAnchor);
    ParameterStepper lambdaStepper{
        anchorStartLambda,
        anchorEndLambda,
        anchorSpan
    };
    ParameterStepper muStepper{
        anchorStartMu,
        anchorEndMu,
        anchorSpan
    };
    const uint16_t initialAdvance =
        uint16_t(firstRow - firstAnchor);
    lambdaStepper.advance(initialAdvance);
    muStepper.advance(initialAdvance);
    PortalRow* stateRow = rows + firstRow;
    AffineRegisters* affineRow =
        frame.affine + firstRow;
    WindowRegisters* windowRow =
        frame.window + firstRow;
    LightingLine* lightingRow =
        lighting.rows + firstRow;
    for (uint16_t row = firstRow;
         row <= lastRow; ++row) {
        if (row != firstRow &&
            row == anchorLast) {
            const int32_t startLambda =
                lambdaStepper.current();
            const int32_t startMu =
                muStepper.current();
            anchorLast = uint16_t(
                row + GeometryAnchorRows);
            if (anchorLast >
                segment.lastRow)
                anchorLast =
                    segment.lastRow;
            const uint16_t span =
                uint16_t(anchorLast - row);
            int32_t endLambda;
            int32_t endMu;
            geometryRatiosAt(
                segment, segmentIndex,
                anchorLast, endLambda, endMu);
            lambdaStepper = ParameterStepper{
                startLambda,
                endLambda,
                span
            };
            muStepper = ParameterStepper{
                startMu,
                endMu,
                span
            };
        }
        auto& state = *stateRow;
        uint8_t left =
            leftEdge.windowCeil();
        uint8_t right = symmetricEdges
            ? leftEdge.mirroredFloorWindow()
            : rightEdge.windowCeil();
        if (left < state.clipLeft)
            left = state.clipLeft;
        if (right > state.clipRight)
            right = state.clipRight;
        if (left < right) {
            uint8_t publishedLeft = left;
            uint8_t publishedRight = right;
            if (surface != nullptr) {
                int32_t mu =
                    muStepper.current();
                if (mu < 0) mu = 0;
                if (mu > 65535) mu = 65535;
                AffineLayerLine output;
                const bool built = unitSurface
                    ? buildUnitSurfaceLine(
                        buildContext,
                        lambdaStepper.current(),
                        mu, left, right, output)
                    : surfaceReady &&
                        buildLayerLine(
                            buildContext,
                            lambdaStepper.current(),
                            fixed::clampI64(
                                surface->textureV0Q8 +
                                fixed::roundShiftAway(
                                    int64_t(surface->
                                        textureVDeltaQ8) *
                                    mu,
                                    16)),
                            left, right, output);
                if (built) {
                    setRenderLayer(
                        *affineRow, *windowRow,
                        renderDepth, output);
                    publishedLeft = output.left;
                    publishedRight = output.right;
                    state.visible |=
                        uint8_t(1u << renderDepth);
                    LayerLighting& outputLighting =
                        renderDepth == 0
                            ? lightingRow->front
                            : lightingRow->back;
                    outputLighting = {
                        surfaceLightingGroup,
                        surfaceLightLevel(
                            surfaceLightingGroup,
                            surfaceBaseLight,
                            row, horizonRow)
                    };
                } else {
                    increment(rejectedHits);
                }
            }
            if (entersPortal) {
                state.sector = destination;
                state.enteredThrough =
                    segment.linedef;
                state.depth = 1;
                state.clipLeft = publishedLeft;
                state.clipRight =
                    publishedRight;
            } else if (renderDepth == 0) {
                state.sector = bsp::InvalidId;
            }
        }
        leftEdge.advance();
        if (!rightEdgeStationary)
            rightEdge.advance();
        lambdaStepper.advance();
        muStepper.advance();
        ++stateRow;
        ++affineRow;
        ++windowRow;
        ++lightingRow;
    }
}

void renderVisibleChains(
        const bsp::MapData& map,
        const ProjectedEdge* projectedEdges,
        uint8_t projectedCount,
        const Camera& camera,
        const bsp::Sector& rootSector,
        bsp::SectorId candidateSector,
        uint8_t renderDepth,
        uint8_t horizonRow,
        PortalRow (&rows)[160],
        RenderFrame& frame,
        LightingFrame& lighting,
        uint16_t& rejectedHits) {
    const bsp::LayerId layerId =
        map.layerStacks[uint16_t(
            rootSector.stackOffset +
            renderDepth)];
    const auto& layer = map.layers[layerId];
    const int32_t cameraX =
        camera.x.raw();
    const bool cameraInsideLayer =
        cameraX >= layer.xOffset &&
        cameraX <=
            layer.xOffset + layer.xWidth;
    const auto& rootLayer =
        map.layers[map.layerStacks[
            rootSector.stackOffset]];
    const bool cameraInsideRootLayer =
        cameraX >= rootLayer.xOffset &&
        cameraX <= rootLayer.xOffset +
            rootLayer.xWidth;
    const bool windowEligibilityGuaranteed =
        cameraInsideLayer &&
        (renderDepth == 0 ||
         cameraInsideRootLayer);
    for (uint8_t index = 0;
         index < projectedCount; ++index)
        GeometryRatios.valid[index] = 0;
    uint16_t first = 0;
    while (first < 160) {
        const auto& firstState = rows[first];
        if (firstState.depth != renderDepth ||
            firstState.sector !=
                candidateSector) {
            ++first;
            continue;
        }
        const bsp::LinedefId enteredThrough =
            firstState.enteredThrough;
        uint16_t last = first;
        while (last + 1 < 160) {
            const auto& next = rows[last + 1];
            if (next.depth != renderDepth ||
                next.sector != candidateSector ||
                next.enteredThrough !=
                    enteredThrough)
                break;
            ++last;
        }
        uint16_t row = first;
        while (row <= last) {
            const ProjectedEdge* nearest =
                nullptr;
            uint8_t nearestIndex = 0;
            int64_t nearestDenominator = 0;
            uint16_t runLast = last;
            for (uint8_t index = 0;
                 index < projectedCount;
                 ++index) {
                const auto& segment =
                    projectedEdges[index];
                if (segment.linedef ==
                    enteredThrough)
                    continue;
                const uint16_t start =
                    segment.firstRow;
                if (start > row &&
                    start <= runLast)
                    runLast =
                        uint16_t(start - 1);
                int64_t denominator;
                uint16_t eligibilityLast =
                    runLast;
                const bool eligibleHit =
                    projectedHitAt(
                        map, segment, row,
                        denominator,
                        eligibilityLast);
                if (!eligibleHit)
                    continue;
                if (!windowEligibilityGuaranteed &&
                    !projectedWindowInterval(
                        segment, camera, layer,
                        row, denominator,
                        eligibilityLast, rows)) {
                    if (eligibilityLast < runLast)
                        runLast = eligibilityLast;
                    continue;
                }
                if (eligibilityLast < runLast)
                    runLast = eligibilityLast;
                if (nearest == nullptr ||
                    projectedDepthBefore(
                        segment, denominator,
                        *nearest,
                        nearestDenominator)) {
                    nearest = &segment;
                    nearestIndex = index;
                    nearestDenominator =
                        denominator;
                }
            }
            if (nearest == nullptr) {
                row = uint16_t(runLast + 1);
                continue;
            }
            if (nearest->lastRow < runLast)
                runLast = nearest->lastRow;
            renderVisibleRun(
                map, *nearest, nearestIndex,
                camera, rootSector,
                candidateSector, renderDepth,
                horizonRow, row, runLast,
                rows, frame, lighting,
                rejectedHits);
            row = uint16_t(runLast + 1);
        }
        first = uint16_t(last + 1);
    }
}


}



bsp::SectorId locateSector(const bsp::MapData& map, MapCoord y, MapCoord z) {
    for (uint16_t sectorId = 0; sectorId < map.sectors.count; ++sectorId) {
        const auto& sector = map.sectors[sectorId];
        bool inside = false;
        for (uint16_t i = 0, j = uint16_t(sector.polygonCount - 1);
             i < sector.polygonCount; j = i++) {
            const auto& a = map.vertices[
                map.sectorPolygonVertices[sector.polygonOffset + i]];
            const auto& b = map.vertices[
                map.sectorPolygonVertices[sector.polygonOffset + j]];
            const int64_t onLine = cross(
                z.raw() - a.z, y.raw() - a.y,
                b.z - a.z, b.y - a.y);
            if (onLine == 0 &&
                y.raw() >= (a.y < b.y ? a.y : b.y) &&
                y.raw() <= (a.y > b.y ? a.y : b.y) &&
                z.raw() >= (a.z < b.z ? a.z : b.z) &&
                z.raw() <= (a.z > b.z ? a.z : b.z)) {
                inside = true;
                break;
            }
            const bool crosses =
                (a.z > z.raw()) != (b.z > z.raw());
            if (crosses) {
                int64_t numerator = int64_t(b.y - a.y) *
                    (z.raw() - a.z);
                int32_t denominator = b.z - a.z;
                if (denominator < 0) {
                    numerator = -numerator;
                    denominator = -denominator;
                }
                const int64_t delta = int64_t(y.raw()) - a.y;
                bool beforeIntersection = delta < -32768;
                if (delta >= -32768 && delta < 32767) {
                    const int32_t whole = int32_t(delta);
                    beforeIntersection = numerator >= 0
                        ? compareScaled64(
                            numerator, whole + 1,
                            uint32_t(denominator)) >= 0
                        : compareScaled64(
                            numerator, whole,
                            uint32_t(denominator)) > 0;
                }
                if (beforeIntersection) inside = !inside;
            }
        }
        if (inside) return sectorId;
    }
    return bsp::InvalidId;
}

uint16_t rasterizeView(const bsp::MapData& map, const Camera& camera,
                       bsp::SectorId sectorId, RenderFrame& frame,
                       LightingFrame& lighting) {
#ifdef RENDER_BENCHMARK
    beginRasterBenchmark();
#endif
    lighting.rows[160] = {
        {InvalidLightingGroup, 0},
        {InvalidLightingGroup, 0}
    };
    uint16_t rejectedHits = 0;
    const auto clearFlags = [&frame]() {
        for (uint16_t row = 0; row < 160; ++row)
            frame.flags[row] = 0;
    };
    if (sectorId >= map.sectors.count) {
#ifdef RENDER_BENCHMARK
        endRasterBenchmark();
#endif
        clearFlags();
        return rejectedHits;
    }
    const auto& sector = map.sectors[sectorId];
    if (sector.stackCount == 0) {
#ifdef RENDER_BENCHMARK
        endRasterBenchmark();
#endif
        clearFlags();
        return rejectedHits;
    }
    PortalRow rows[160];
    for (uint16_t row = 0; row < 160; ++row)
        rows[row] = {sectorId, bsp::InvalidId, 0, 0, 240, 0};

    const int32_t dQ8 = camera.projection.focalDistance;
    const int32_t baseY = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardY) * dQ8, 8));
    const int32_t baseZ = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardZ) * dQ8, 8));
    int32_t horizon = camera.projection.horizon;
    if (horizon < 0) horizon = 0;
    if (horizon > 159) horizon = 159;
    const uint8_t horizonRow = uint8_t(horizon);
    const ViewProjection view{
        fixed::clampI64(int64_t(baseY) + int64_t(camera.projection.upY) * 80),
        fixed::clampI64(int64_t(baseZ) + int64_t(camera.projection.upZ) * 80),
        -camera.projection.upY,
        -camera.projection.upZ
    };

    const uint8_t renderDepths = sector.stackCount < 2 ? sector.stackCount : 2;
    for (uint8_t renderDepth = 0; renderDepth < renderDepths; ++renderDepth) {
        bsp::SectorId activeSectors[
            bsp::MaxSectorBoundaryEdges];
        uint8_t activeSectorCount = 0;
        if (renderDepth == 0) {
            activeSectors[activeSectorCount++] =
                sectorId;
        } else {
            for (uint16_t edge = 0;
                 edge < sector.polygonCount; ++edge) {
                const bsp::LinedefId lineId =
                    map.sectorBoundaryLinedefs[
                        uint16_t(
                            sector.polygonOffset + edge)];
                const auto& line =
                    map.linedefs[lineId];
                const bsp::SectorId destination =
                    line.frontSector == sectorId
                        ? line.backSector
                        : line.backSector == sectorId
                            ? line.frontSector
                            : bsp::InvalidId;
                if (destination ==
                    bsp::InvalidId)
                    continue;
                bool seen = false;
                for (uint8_t index = 0;
                     index < activeSectorCount; ++index)
                    seen = seen ||
                        activeSectors[index] ==
                            destination;
                if (!seen)
                    activeSectors[
                        activeSectorCount++] =
                        destination;
            }
        }
        for (uint8_t activeIndex = 0;
             activeIndex < activeSectorCount;
             ++activeIndex) {
            const bsp::SectorId candidateSector =
                activeSectors[activeIndex];
            const auto& boundary = map.sectors[candidateSector];
            ProjectedEdge projectedEdges[
                bsp::MaxSectorBoundaryEdges];
            uint8_t projectedCount = 0;
            for (uint16_t edge = 0;
                 edge < boundary.polygonCount; ++edge) {
                const bsp::LinedefId lineId =
                    map.sectorBoundaryLinedefs[
                        uint16_t(
                            boundary.polygonOffset + edge)];
                if (projectLinedef(
                        map, camera, view, lineId,
                        projectedEdges[projectedCount]))
                    ++projectedCount;
            }
            renderVisibleChains(
                map, projectedEdges,
                projectedCount, camera, sector,
                candidateSector, renderDepth,
                horizonRow, rows, frame,
                lighting, rejectedHits);
        }
    }
    for (uint16_t row = 0; row < 160; ++row)
        frame.flags[row] = rows[row].visible;
#ifdef RENDER_BENCHMARK
    endRasterBenchmark();
#endif
    return rejectedHits;
}
