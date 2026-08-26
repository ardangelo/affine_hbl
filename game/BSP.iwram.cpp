#include "BSP.hpp"
#include "World.hpp"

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
int32_t normalizedRatioQ16(int64_t numerator, int64_t denominator) {
    if (denominator == 0) return numerator == 0 ? 0 : numerator < 0 ? INT32_MIN : INT32_MAX;
    const uint64_t largest = magnitude(numerator) > magnitude(denominator)
        ? magnitude(numerator) : magnitude(denominator);
    const unsigned bits = bitLength(largest);
    if (bits > 30) {
        const unsigned shift = bits - 30;
        numerator = shiftTowardZero(numerator, shift);
        denominator = shiftTowardZero(denominator, shift);
    }
    return fixedRatioQ16(int32_t(numerator), int32_t(denominator));
}
uint32_t boundedQuotient(uint64_t remainder, uint32_t divisor) {
    if (remainder <= uint32_t(INT32_MAX))
        return uint32_t(fixedRatioQ16(
            int32_t(remainder), int32_t(divisor) << 16));
    uint32_t quotient = 0;
    int bit = remainder >= divisor
        ? int(bitLength(remainder)) - int(bitLength(divisor)) : 0;
    for (; bit >= 0; --bit) {
        const uint64_t shifted = uint64_t(divisor) << bit;
        if (remainder >= shifted) {
            remainder -= shifted;
            quotient |= uint32_t(1) << bit;
        }
    }
    return quotient;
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
        const uint32_t magnitudeStep = boundedQuotient(distance, span);
        step = negative ? -int32_t(magnitudeStep) : int32_t(magnitudeStep);
        remainder = distance - magnitudeStep * span;
    }

    int32_t current() const { return value; }
    void advance(uint16_t count = 1) {
        if (span == 0) return;
        value += step * count;
        uint32_t accumulated = error + remainder * count;
        while (accumulated >= span) {
            accumulated -= span;
            value += negative ? -1 : 1;
        }
        error = accumulated;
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
WideProduct multiply32x64Wide(
        uint32_t factor, uint64_t value) {
    const uint64_t lowProduct =
        uint64_t(factor) *
        uint32_t(value);
    const uint64_t highProduct =
        uint64_t(factor) *
        uint32_t(value >> 32);
    const uint64_t low =
        lowProduct +
        (highProduct << 32);
    const uint64_t high =
        (highProduct >> 32) +
        (low < lowProduct);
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
int compareScaled(
        int64_t value,
        int32_t factor,
        uint64_t divisor) {
    const bool valueNegative = value < 0;
    const bool productNegative = factor < 0;
    if (valueNegative != productNegative)
        return valueNegative ? -1 : 1;
    const uint32_t factorMagnitude =
        factor < 0
            ? uint32_t(-(factor + 1)) + 1u
            : uint32_t(factor);
    const WideProduct valueMagnitude{
        0, magnitude(value)};
    const WideProduct productMagnitude =
        multiply32x64Wide(
            factorMagnitude, divisor);
    if (equalTo(
            valueMagnitude,
            productMagnitude))
        return 0;
    const bool valueMagnitudeLess =
        lessThan(
            valueMagnitude,
            productMagnitude);
    if (valueNegative)
        return valueMagnitudeLess ? 1 : -1;
    return valueMagnitudeLess ? -1 : 1;
}

struct RationalStepper {
    int64_t remainder;
    int64_t remainderStep;
    int64_t divisor;
    int16_t quotient;
    int16_t quotientStep;

    RationalStepper(int64_t first, int64_t step, uint64_t denominator)
        : remainder(first), remainderStep(step),
          divisor(int64_t(denominator)), quotient(0), quotientStep(0) {
        normalize(remainder, quotient, 120);
        normalize(remainderStep, quotientStep, 240);
    }

    void normalize(int64_t& value, int16_t& whole, int16_t limit) {
        const int16_t minimum = int16_t(-limit);
        const int16_t maximum = limit;
        while (whole > minimum && value < 0) {
            --whole;
            value += divisor;
        }
        while (whole < maximum && value >= divisor) {
            ++whole;
            value -= divisor;
        }
    }
    int32_t floor() const { return quotient; }
    int32_t ceil() const {
        if (quotient == -120) return quotient + (remainder > 0);
        if (quotient == 120) return quotient;
        return quotient + (remainder != 0);
    }
    void advance(uint16_t count = 1) {
        quotient = int16_t(quotient + quotientStep * count);
        remainder += remainderStep * count;
        if (remainder < 0 || remainder >= divisor)
            normalize(remainder, quotient, 120);
    }
};
uint8_t windowCoordinate(int64_t offset) {
    const int64_t coordinate = 120 + offset;
    if (coordinate <= 0) return 0;
    if (coordinate >= 240) return 240;
    return uint8_t(coordinate);
}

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
    const int32_t sampleSpan = int32_t(right - left - 1);
    while (pa > 0 &&
           pa * sampleSpan >= context.uEnd - context.uBegin)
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
uint8_t surfaceLightLevel(const bsp::RenderSurface& surface,
                          const bsp::Sector& sector, uint16_t row,
                          uint8_t horizonRow) {
    uint8_t level = sector.lightLevel;
    if (surface.lightingGroup == uint8_t(bsp::LightingGroup::Horizontal)) {
        const uint16_t distance = row > horizonRow
            ? uint16_t(row - horizonRow) : uint16_t(horizonRow - row);
        const uint8_t boost =
            DistanceBoosts[distance];
        const uint8_t brightened =
            uint8_t(level + boost);
        level = brightened < 31
            ? brightened : 31;
    }
    return level;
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
    output = {};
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
bool projectedWindowIntersects(
        const ProjectedEdge& segment,
        const Camera& camera,
        const bsp::Layer& layer,
        int64_t denominator,
        uint8_t clipLeft,
        uint8_t clipRight) {
    const int64_t orientedDenominator =
        segment.lambdaNumerator > 0
            ? denominator : -denominator;
    const uint64_t edgeDivisor =
        magnitude(segment.lambdaNumerator) *
        262144u;
    const int32_t leftDelta =
        layer.xOffset - camera.x.raw();
    const int64_t leftNumerator =
        multiply32x64(
            leftDelta,
            orientedDenominator);
    const int32_t rightDelta =
        layer.xOffset + layer.xWidth -
        camera.x.raw();
    const bool symmetricEdges =
        int64_t(leftDelta) + rightDelta == 0;
    const bool leftVisible =
        compareScaled(
            leftNumerator,
            int32_t(clipRight) - 121,
            edgeDivisor) <= 0;
    const bool rightVisible =
        symmetricEdges
            ? compareScaled(
                leftNumerator,
                120 - int32_t(clipLeft),
                edgeDivisor) < 0
            : compareScaled(
                multiply32x64(
                    rightDelta,
                    orientedDenominator),
                int32_t(clipLeft) - 120,
                edgeDivisor) > 0;
    return leftVisible && rightVisible;
}

void renderVisibleRun(
        const bsp::MapData& map,
        const ProjectedEdge& segment,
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
    const auto& line =
        map.linedefs[segment.linedef];
    const uint8_t side =
        line.frontSector == candidateSector ? 0 : 1;
    int64_t denominator =
        segment.denominator +
        segment.denominatorStep * firstRow;
    int64_t muNumerator =
        segment.muNumerator +
        segment.muStep * firstRow;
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
    SurfaceBuildContext buildContext{};
    const bool surfaceReady =
        surface != nullptr &&
        prepareSurface(
            *surface, camera, buildContext);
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
    RationalStepper leftEdge{
        multiply32x64(
            leftDelta, orientedDenominator),
        multiply32x64(
            leftDelta,
            orientedDenominatorStep),
        edgeDivisor
    };
    RationalStepper rightEdge{
        symmetricEdges
            ? 0
            : multiply32x64(
                rightDelta,
                orientedDenominator),
        symmetricEdges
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
    const int64_t anchorDenominator =
        segment.denominator +
        segment.denominatorStep *
            firstAnchor;
    const int64_t anchorMuNumerator =
        segment.muNumerator +
        segment.muStep * firstAnchor;
    const uint16_t anchorSpan =
        uint16_t(anchorLast - firstAnchor);
    ParameterStepper lambdaStepper{
        normalizedRatioQ16(
            segment.lambdaNumerator * 1024,
            anchorDenominator),
        normalizedRatioQ16(
            segment.lambdaNumerator * 1024,
            anchorDenominator +
                segment.denominatorStep *
                    anchorSpan),
        anchorSpan
    };
    ParameterStepper muStepper{
        normalizedRatioQ16(
            anchorMuNumerator,
            anchorDenominator),
        normalizedRatioQ16(
            anchorMuNumerator +
                segment.muStep * anchorSpan,
            anchorDenominator +
                segment.denominatorStep *
                    anchorSpan),
        anchorSpan
    };
    const uint16_t initialAdvance =
        uint16_t(firstRow - firstAnchor);
    lambdaStepper.advance(initialAdvance);
    muStepper.advance(initialAdvance);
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
            const int64_t endDenominator =
                denominator +
                segment.denominatorStep *
                    span;
            const int64_t endMuNumerator =
                muNumerator +
                segment.muStep * span;
            lambdaStepper = ParameterStepper{
                startLambda,
                normalizedRatioQ16(
                    segment.lambdaNumerator *
                        1024,
                    endDenominator),
                span
            };
            muStepper = ParameterStepper{
                startMu,
                normalizedRatioQ16(
                    endMuNumerator,
                    endDenominator),
                span
            };
        }
        auto& state = rows[row];
        uint8_t left =
            windowCoordinate(leftEdge.ceil());
        uint8_t right = windowCoordinate(
            symmetricEdges
                ? -leftEdge.floor()
                : rightEdge.ceil());
        if (left < state.clipLeft)
            left = state.clipLeft;
        if (right > state.clipRight)
            right = state.clipRight;
        if (left < right) {
            const bsp::SectorId publishedSector =
                state.sector;
            uint8_t publishedLeft = left;
            uint8_t publishedRight = right;
            if (surface != nullptr) {
                int32_t mu =
                    muStepper.current();
                if (mu < 0) mu = 0;
                if (mu > 65535) mu = 65535;
                const int32_t localV =
                    fixed::clampI64(
                        surface->textureV0Q8 +
                        fixed::roundShiftAway(
                            multiply32x64(
                                surface->
                                    textureVDeltaQ8,
                                mu),
                            16));
                AffineLayerLine output{};
                if (surfaceReady &&
                    buildLayerLine(
                        buildContext,
                        lambdaStepper.current(),
                        localV, left, right,
                        output)) {
                    setRenderLayer(
                        frame, row, renderDepth,
                        output);
                    publishedLeft = output.left;
                    publishedRight = output.right;
                    frame.flags[row] |=
                        uint8_t(1u << renderDepth);
                    LayerLighting& outputLighting =
                        renderDepth == 0
                            ? lighting.rows[row].front
                            : lighting.rows[row].back;
                    outputLighting = {
                        surface->lightingGroup,
                        surfaceLightLevel(
                            *surface,
                            map.sectors[
                                publishedSector],
                            row, horizonRow)
                    };
                } else {
                    increment(rejectedHits);
                }
            }
            if (destination != bsp::InvalidId &&
                destination != state.sector &&
                renderDepth == 0 &&
                rootSector.stackCount > 1) {
                state.sector = destination;
                state.enteredThrough =
                    segment.linedef;
                state.depth = 1;
                state.clipLeft = publishedLeft;
                state.clipRight =
                    publishedRight;
            } else {
                state.sector = bsp::InvalidId;
            }
        }
        leftEdge.advance();
        if (!symmetricEdges)
            rightEdge.advance();
        denominator +=
            segment.denominatorStep;
        muNumerator += segment.muStep;
        lambdaStepper.advance();
        muStepper.advance();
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
                uint16_t eligibilityLast = runLast;
                const bool eligibleHit =
                    projectedHitAt(
                        map, segment, row,
                        denominator,
                        eligibilityLast);
                if (eligibilityLast < runLast)
                    runLast = eligibilityLast;
                if (!eligibleHit ||
                    (!windowEligibilityGuaranteed &&
                     !projectedWindowIntersects(
                         segment, camera,
                         layer, denominator,
                         rows[row].clipLeft,
                         rows[row].clipRight)))
                    continue;
                if (nearest == nullptr ||
                    projectedDepthBefore(
                        segment, denominator,
                        *nearest,
                        nearestDenominator)) {
                    nearest = &segment;
                    nearestDenominator =
                        denominator;
                }
            }
            if (nearest == nullptr) {
                ++row;
                continue;
            }
            // Boundary edges cannot exchange depth between endpoint
            // events. Re-evaluate when the winner ends or another
            // projected edge first becomes eligible.
            if (nearest->lastRow < runLast)
                runLast = nearest->lastRow;
            if (!windowEligibilityGuaranteed)
                runLast = row;
            renderVisibleRun(
                map, *nearest, camera,
                rootSector, candidateSector,
                renderDepth, horizonRow,
                row, runLast, rows, frame,
                lighting, rejectedHits);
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
        for (uint16_t i = 0, j = uint16_t(sector.polygonCount - 1); i < sector.polygonCount; j = i++) {
            const auto& a = map.vertices[map.sectorPolygonVertices[sector.polygonOffset + i]];
            const auto& b = map.vertices[map.sectorPolygonVertices[sector.polygonOffset + j]];
            const int64_t onLine = cross(z.raw() - a.z, y.raw() - a.y, b.z - a.z, b.y - a.y);
            if (onLine == 0 && y.raw() >= (a.y < b.y ? a.y : b.y) && y.raw() <= (a.y > b.y ? a.y : b.y) &&
                z.raw() >= (a.z < b.z ? a.z : b.z) && z.raw() <= (a.z > b.z ? a.z : b.z)) {
                inside = true; break;
            }
            const bool crosses = (a.z > z.raw()) != (b.z > z.raw());
            if (crosses) {
                const int32_t dz = b.z - a.z;
                const int32_t intersection = a.y + normalizedRatioQ16(
                    int64_t(b.y - a.y) * (z.raw() - a.z), dz) / 65536;
                if (y.raw() < intersection) inside = !inside;
            }
        }
        if (inside) return sectorId;
    }
    return bsp::InvalidId;
}

uint16_t rasterizeView(const bsp::MapData& map, const Camera& camera,
                       bsp::SectorId sectorId, RenderFrame& frame,
                       LightingFrame& lighting) {
    for (uint16_t row = 0; row < 161; ++row) {
        frame.flags[row] = 0;
        lighting.rows[row] = {
            {InvalidLightingGroup, 0}, {InvalidLightingGroup, 0}
        };
        frame.window[row].win0H = 0;
        frame.window[row].win1H = 0;
    }
    frame.affine[160] = {};
    frame.window[160] = {};
    uint16_t rejectedHits = 0;
    if (sectorId >= map.sectors.count) return rejectedHits;
    const auto& sector = map.sectors[sectorId];
    if (sector.stackCount == 0) return rejectedHits;
    PortalRow rows[160]{};
    for (uint16_t row = 0; row < 160; ++row)
        rows[row] = {sectorId, bsp::InvalidId, 0, 0, 240};

    const int32_t dQ8 = camera.projection.focalDistance;
    const int32_t baseY = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardY) * dQ8, 8));
    const int32_t baseZ = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardZ) * dQ8, 8));
    int32_t horizon = 80 + fixed::roundShiftAway(
        normalizedRatioQ16(baseY, camera.projection.upY), 16);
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
            for (uint16_t row = 0; row < 160; ++row) {
                const auto& state = rows[row];
                if (state.depth != renderDepth ||
                    state.sector == bsp::InvalidId)
                    continue;
                bool seen = false;
                for (uint8_t index = 0;
                     index < activeSectorCount; ++index)
                    seen = seen ||
                        activeSectors[index] ==
                            state.sector;
                if (!seen)
                    activeSectors[
                        activeSectorCount++] =
                        state.sector;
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
    return rejectedHits;
}
