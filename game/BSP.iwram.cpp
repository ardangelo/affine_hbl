#include "BSP.hpp"
#include "World.hpp"
#include "Benchmark.hpp"
#include "generated/doorway_map.gen.hpp"

#include <climits>
#include <array>

#include "math/division.hpp"
#include "system/Optimize.hpp"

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
auto DistanceBoosts = buildDistanceBoosts();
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
// Up to 16 steps. Rounding the step away from zero in Q8 introduces
// strictly less than 1/16 of a unit through the endpoint, so integral
// truncation gives the same sequence as quotient/remainder interpolation.
struct ParameterStepper {
    uint32_t value;
    int32_t step;
    ParameterStepper(int32_t first, int32_t last, uint16_t span) {
        value = uint32_t(first) * 256u + (last < first ? 255 : 0);
        int32_t delta = last - first;
        uint32_t dist = uint32_t(delta < 0 ? -delta : delta);
        uint32_t amount = span == 16 ? dist * 16
                          : span     ? divideSpan16(dist * 256u + span - 1, span)
                                     : 0;
        step = delta < 0 ? -int32_t(amount) : int32_t(amount);
    }
    int32_t current() const { return int32_t(value) >> 8; }
    void advance(unsigned n = 1) { value += step * n; }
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

__attribute__((noinline)) GBA_OPTIMIZE("no-unroll-loops")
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
// Keep an unrestricted quotient so that an edge outside the viewport can
// enter it without renormalizing. Remainder always lies in [0,divisor).
struct RationalStepper {
    uint64_t remainder, increment, divisor;
    int32_t whole, step;

    static int32_t split(int64_t value, uint64_t d, uint64_t& rem) {
        uint64_t n = magnitude(value);
        uint32_t q = 0;
        if (n >= d) {
            if ((n >> 8) < d) {
                q = divideBounded8(n, d);
                n -= uint64_t(q) * d;
            } else {
                for (int bit = 30; bit >= 0; --bit)
                    if ((n >> bit) >= d) {
                        n -= d << bit;
                        q |= 1u << bit;
                    }
            }
        }
        rem = value < 0 && n ? d - n : n;
        return value < 0 ? -int32_t(q) - int(n != 0) : int32_t(q);
    }
    __attribute__((noinline)) RationalStepper(int64_t first, int64_t delta, uint64_t d,
                                              unsigned count) {
        const int64_t last = first + delta * count;
        const int64_t bound = int64_t(d) * 120;
        if ((first >= bound && last >= bound) || (first <= -bound && last <= -bound)) {
            whole = first < 0 ? -120 : 120;
            step = 0;
            remainder = increment = 0;
            divisor = 1;
            return;
        }
        divisor = d;
        whole = split(first, d, remainder);
        step = split(delta, d, increment);
    }
    static uint8_t clip(int32_t x) { return uint8_t(x < 0 ? 0 : x > 240 ? 240 : x); }
    uint8_t windowCeil() const { return clip(120 + whole + int(remainder != 0)); }
    void advance() {
        whole += step;
        remainder += increment;
        if (remainder >= divisor) {
            remainder -= divisor;
            ++whole;
        }
    }
};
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
    context = {xBase, uBegin, uEnd, int32_t(surface.materialV0) << 8,
               int32_t(surface.materialV1 - surface.materialV0) << 8};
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
    bsp::SidedefId surface;
    bsp::SectorId destination;
    uint8_t firstRow;
    uint8_t lastRow;
};
__attribute__((always_inline)) inline uint8_t
surfaceLightLevel(uint8_t lightingGroup, uint8_t baseLevel, uint16_t row, uint8_t horizonRow) {
    if (lightingGroup != uint8_t(bsp::LightingGroup::Horizontal))
        return baseLevel;
    const uint16_t distance = row > horizonRow
        ? uint16_t(row - horizonRow) : uint16_t(horizonRow - row);
    const uint8_t brightened =
        uint8_t(baseLevel + DistanceBoosts[distance]);
    return brightened < 31 ? brightened : 31;
}

bool projectLinedef(const bsp::MapData& map, const Camera& camera,
                    const ViewProjection& view, const bsp::ChainEdge& edge,
                    ProjectedEdge& output) {
    const auto& line = map.linedefs[edge.linedef];
    const bool clipsNear = line.backSector == bsp::InvalidId;
    const auto& a = map.vertices[line.v0];
    const int32_t sy = edge.dy, sz = edge.dz;
    const int32_t cy = a.y - camera.y.raw(), cz = a.z - camera.z.raw();
    output.lambdaNumerator = cross(cy, cz, sy, sz);
    output.denominator = cross(view.rayY, view.rayZ, sy, sz);
    output.denominatorStep = cross(view.rayStepY, view.rayStepZ, sy, sz);
    output.muNumerator = cross(cy, cz, view.rayY, view.rayZ);
    output.muStep = cross(cy, cz, view.rayStepY, view.rayStepZ);
    output.linedef = edge.linedef;
    output.surface = edge.surface;
    output.destination = edge.destination;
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

// Normalize both numerators with their common denominator, then evaluate
// both Q16 ratios using one reciprocal. Keep the exact scalar path when
// normalization would depend on the numerator or a correction is unsafe.
constexpr auto reciprocalSeeds() {
    std::array<uint16_t, 128> seeds{};
    for (unsigned i = 0; i < 128; ++i) seeds[i] = uint16_t((1u << 24) / (257 + 2 * i));
    return seeds;
}
constexpr auto seeds = reciprocalSeeds();

inline uint32_t quotient(uint32_t numerator, uint32_t denominator, uint32_t inverse,
                         unsigned shift) {
    const uint32_t scaled = numerator << shift;
    uint32_t q = uint32_t((uint64_t(scaled) * inverse) >> 46);
    const uint64_t target = uint64_t(numerator) << 16;
    const uint64_t product = uint64_t(q) * denominator;
    if (product > target)
        --q;
    else if (target - product >= denominator)
        ++q;
    const uint64_t corrected = uint64_t(q) * denominator;
    if (target - corrected >= denominator) return fixedRatioQ16(numerator, denominator);
    return q;
}
__attribute__((noinline)) void anchorPair(int64_t a, int64_t b, int64_t divisor,
                                          int32_t& lambda, int32_t& mu) {
    if (divisor < 0) {
        a = -a;
        b = -b;
        divisor = -divisor;
    }
    if (a < 0 || b < 0 || a > divisor || b > divisor || divisor == 0) {
        lambda = normalizedRatioQ16(a, divisor);
        mu = normalizedRatioQ16(b, divisor);
        return;
    }
    const unsigned bits = bitLength(divisor);
    const unsigned drop = bits > 30 ? bits - 30 : 0;
    const unsigned shift = bits > 30 ? 2 : 32 - bits;
    const uint32_t d = uint32_t(divisor >> drop);
    const uint32_t x = d << shift;
    uint32_t m = uint32_t(seeds[(x >> 24) - 128]) << 15;
    for (int i = 0; i < 2; ++i) {
        const uint32_t error = 0u - uint32_t((uint64_t(x) * m) >> 31);
        m = uint32_t((uint64_t(m) * error) >> 31);
    }
    lambda = quotient(uint32_t(a >> drop), d, m, shift);
    mu = quotient(uint32_t(b >> drop), d, m, shift);
}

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
        anchorPair(segment.lambdaNumerator * 1024, segment.muNumerator + segment.muStep * row,
                   denominator, GeometryRatios.lambda[segmentIndex][anchorIndex],
                   GeometryRatios.mu[segmentIndex][anchorIndex]);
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
    // A normalized numerator loses less than 2^-29 of the larger operand.
    // A sufficient margin over the threshold admits the whole interval.
    const uint64_t largestD =
        magnitude((segment.denominatorStep > 0) == (segment.lambdaNumerator > 0)
                      ? segment.denominator + segment.denominatorStep * segment.lastRow
                      : denominator);
    const uint64_t threshold = magnitude(segment.lambdaNumerator) *
                               (line.backSector == bsp::InvalidId ? 262144u : 67108864u);
    if (threshold > largestD + (largestD >> 12)) {
        eligibilityLast = segment.lastRow;
        return true;
    }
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
// Work a contiguous interval in short passes. Only the window calculation
// needs the two wide rational accumulators. Keep them out of texture setup.
struct Windows {
    uint8_t left[160], right[160];
};
#ifdef SYS_GBA
__attribute__((section(".iwram")))
#endif
Windows clips,
    bounds;

__attribute__((noinline)) void projectBound(uint8_t* out, unsigned n, int64_t first,
                                            int64_t delta, uint64_t divisor) {
    RationalStepper edge(first, delta, divisor, n - 1);
    if (!delta || (!edge.increment && !edge.step)) {
        uint8_t x = edge.windowCeil();
        for (unsigned i = 0; i < n; ++i) out[i] = x;
        return;
    }
    for (unsigned i = 0; i < n; ++i) {
        out[i] = edge.windowCeil();
        edge.advance();
    }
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
__attribute__((noinline)) bool projectedWindowInterval(const ProjectedEdge& segment,
                                                       const Camera& camera,
                                                       const bsp::Layer& layer, uint16_t row,
                                                       int64_t denominator,
                                                       uint16_t& intervalLast, unsigned k) {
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
    const bool intersects = projectedWindowIntersects(
        context, denominator, k ? clips.left[row] : 0, k ? clips.right[row] : 240);
    int64_t probeDenominator = denominator;
    if (intersects) {
        if (row < intervalLast) {
            const int64_t lastDenominator =
                denominator +
                segment.denominatorStep *
                    uint16_t(intervalLast - row);
            if (projectedWindowIntersects(context, lastDenominator,
                                          k ? clips.left[intervalLast] : 0,
                                          k ? clips.right[intervalLast] : 240))
                return true;
        }
        while (row < intervalLast) {
            ++row;
            probeDenominator +=
                segment.denominatorStep;
            if (!projectedWindowIntersects(context, probeDenominator, k ? clips.left[row] : 0,
                                           k ? clips.right[row] : 240)) {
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
        if (projectedWindowIntersects(context, probeDenominator, k ? clips.left[row] : 0,
                                      k ? clips.right[row] : 240)) {
            intervalLast = uint16_t(row - 1);
            break;
        }
    }
    return false;
}

struct Span {
    const bsp::RenderSurface* surface;
    SurfaceBuildContext context;
    unsigned layer;
    unsigned group;
    unsigned level;
    unsigned horizon;
    RenderFrame* frame;
    LightingFrame* lighting;
    MapDepthFrame* depth;
};
// With level sight the front and back door planes have constant depth
// and screen bounds. Advance just the V coordinate between anchor rows.
__attribute__((noinline)) GBA_OPTIMIZE("Os") unsigned
repeatWall(const Span& span, unsigned row, unsigned end, int dist, ParameterStepper mu) {
    const auto& ctx = span.context;
    const int l = bounds.left[row], r = bounds.right[row];
    if (l >= r)
        return 0;
    int pa = dist >> 6;
    if (pa > 32767)
        return end - row;
    const int width = r - l - 1;
    if (pa * width >= ctx.uEnd - ctx.uBegin)
        pa = fixedRatioQ16(ctx.uEnd - ctx.uBegin - 1, width << 16);
    int x = ctx.xBase - pa * 120;
    const int lo = ctx.uBegin - pa * l;
    const int hi = ctx.uEnd - 1 - pa * (r - 1);
    if (x < lo)
        x = lo;
    if (x > hi)
        x = hi;
    const int k = span.layer;
    const auto light = LayerLighting{uint8_t(span.group), uint8_t(span.level)};
    auto& frame = *span.frame;
    const int base = ctx.vBase;
    for (; row < end; ++row, mu.advance()) {
        // Exactly round the 64-texel V range and clamp the exclusive end.
        int v = (mu.current() + 2) >> 2;
        if (v < 0)
            v = 0;
        if (v > 16383)
            v = 16383;
        setRenderLayer(frame.affine[row], frame.window[row], k,
                       {int16_t(pa), uint8_t(l), uint8_t(r), x, base + v});
        frame.flags[row] |= 1u << k;
        auto& d = span.depth->rows[row];
        (k ? d.backQ16 : d.frontQ16) = dist;
        auto& line = span.lighting->rows[row];
        (k ? line.back : line.front) = light;
    }
    return 0;
}
template <unsigned k>
__attribute__((noinline)) GBA_OPTIMIZE("O2", "no-tree-loop-im", "no-ivopts") unsigned
emit(const Span& span, unsigned row, unsigned end, ParameterStepper lambda, ParameterStepper mu) {
    const auto ctx = span.context;
    const auto& surf = *span.surface;
    unsigned rejected = 0;

    constexpr int uniformScale = generated::doorway::uniformScaleQ8;
    const int texels = uniformScale ? uniformScale : surf.texelsPerUnitQ8;
    const int scale = surf.textureVDeltaQ8;
    const int origin = surf.textureV0Q8;
    auto& frame = *span.frame;
    auto& depth = *span.depth;
    auto& lighting = *span.lighting;
    const unsigned group = span.group, level = span.level, horizon = span.horizon;
    for (; row < end; ++row, lambda.advance(), mu.advance()) {
        int l = bounds.left[row], r = bounds.right[row];
        if (l >= r) continue;
        int t = mu.current();
        if (t < 0) t = 0;
        if (t > 65535) t = 65535;
        int localV;
        if constexpr (generated::doorway::forwardTextureV) {
            localV = origin + int((unsigned(t) * unsigned(scale) + 32768u) >> 16);
        } else {
            const int64_t product = int64_t(t) * scale;
            localV = origin + int32_t((product + 32768 - int(product < 0)) >> 16);
        }
        int dist = lambda.current();
        int pa = uniformScale == 1024 ? dist >> 6 : int((int64_t(dist) * texels) >> 16);
        // Quantizing the last in-range Q16 fraction may round to the
        // exclusive edge. Keep its last texel instead of losing a whole row.
        if (localV == ctx.vLimit) --localV;
        if (localV < 0 || localV >= ctx.vLimit || pa > 32767) {
            ++rejected;
            continue;
        }
        int width = r - l - 1;
        if (pa * width >= ctx.uEnd - ctx.uBegin)
            pa = fixedRatioQ16(ctx.uEnd - ctx.uBegin - 1, width << 16);
        int x = ctx.xBase - pa * 120;
        int lo = ctx.uBegin - pa * l;
        int hi = ctx.uEnd - 1 - pa * (r - 1);
        if (x < lo) x = lo;
        if (x > hi) x = hi;
        setRenderLayer(frame.affine[row], frame.window[row], k,
                       {int16_t(pa), uint8_t(l), uint8_t(r), x, ctx.vBase + localV});
        if constexpr (k) frame.flags[row] |= 2;
        else frame.flags[row] = 1;
        MapDepthLine& d = depth.rows[row];
        (k ? d.backQ16 : d.frontQ16) = dist;
        auto& light = lighting.rows[row];
        (k ? light.back : light.front) =
            LayerLighting{uint8_t(group), surfaceLightLevel(group, level, row, horizon)};
    }
    return rejected;
}
__attribute__((noinline)) GBA_OPTIMIZE("O2") void draw(const Span& span, const ProjectedEdge& edge,
                                                    unsigned index, unsigned row, unsigned last,
                                                    uint16_t& rejected) {
    unsigned anchor = edge.firstRow + ((row - edge.firstRow) & ~15u);
    int32_t startL, startT;
    geometryRatiosAt(edge, index, anchor, startL, startT);
    const bool flat = generated::doorway::uniformScaleQ8 == 1024 && !edge.denominatorStep &&
                      span.group != unsigned(bsp::LightingGroup::Horizontal) &&
                      span.surface->textureVDeltaQ8 == 16384 && !span.surface->textureV0Q8 &&
                      span.context.vLimit == 16384 && bounds.left[row] == bounds.left[last] &&
                      bounds.right[row] == bounds.right[last];
    while (row <= last) {
        unsigned stop = anchor + 16;
        if (stop > edge.lastRow)
            stop = edge.lastRow;
        int32_t endL, endT;
        geometryRatiosAt(edge, index, stop, endL, endT);
        ParameterStepper lambda(startL, endL, stop - anchor);
        ParameterStepper mu(startT, endT, stop - anchor);
        lambda.advance(row - anchor);
        mu.advance(row - anchor);
        unsigned end = stop < last ? stop : last + 1;
        if (flat)
            rejected += repeatWall(span, row, end, lambda.current(), mu);
        else
            rejected += span.layer ? emit<1>(span, row, end, lambda, mu)
                                   : emit<0>(span, row, end, lambda, mu);
        row = end;
        anchor = stop;
        startL = endL;
        startT = endT;
    }
}

// For positive ray Z, both projected X bounds and Y are monotone in
// screen Y. Test the two extreme rows without dividing by ray Z.
__attribute__((noinline)) bool fillsScreen(const bsp::Opening& gate, const Camera& camera,
                                          const ViewProjection& rays) {
    const int32_t distance = gate.z - camera.z.raw();
    if (distance <= 0 || camera.z.raw() < gate.startZ) return false;
    const int32_t dx = camera.x.raw();
    if (dx < gate.left || dx > gate.right) return false;
    const int64_t radius = int64_t(distance) * (120 << 18);
    const int32_t nearSide = dx - gate.left < gate.right - dx ? dx - gate.left : gate.right - dx;
    for (int row : {0, 159}) {
        const int32_t z = rays.rayZ + rays.rayStepZ * row;
        const int32_t y = rays.rayY + rays.rayStepY * row;
        const int64_t height = int64_t(distance) * y;
        if (z <= 0 || radius > int64_t(nearSide) * z ||
            height < int64_t(gate.bottom - camera.y.raw()) * z ||
            height > int64_t(gate.top - camera.y.raw()) * z)
            return false;
    }
    return true;
}

// Walk each sector only where the previous pass actually opened a portal.
struct PortalRun {
    bsp::SidedefId surface = bsp::InvalidId;
    uint16_t first = 0, end = 0;
    int32_t offset = 0;
};
struct View {
    const bsp::MapData& map;
    const Camera& camera;
    const ViewProjection& projection;
    const bsp::Sector& root;
    RenderFrame& frame;
    LightingFrame& lighting;
    MapDepthFrame& depth;
    uint16_t& rejected;
    uint8_t horizon;
    PortalRun& portalRun;
};
struct Portal {
    bsp::SectorId id;
    bsp::LinedefId line;
    uint8_t first, last;
};
// At most two hardware slots. Only the root queues children and each child
// emits directly into slot 1, clipped to the parent's open rows.
static GBA_OPTIMIZE("O2") void drawSector(const View& view, Portal range, unsigned k) {
    const auto& map = view.map;
    const auto& camera = view.camera;
    const auto& sector = map.sectors[range.id];
    const auto layerId = map.layerStacks[view.root.stackOffset + k];
    const auto& layer = map.layers[layerId];
    const int leftDelta = layer.xOffset - camera.x.raw();
    const int rightDelta = leftDelta + layer.xWidth;
    bool inside = leftDelta <= 0 && rightDelta >= 0;
    if (k) {
        const auto& parent = map.layers[map.layerStacks[view.root.stackOffset]];
        inside &= camera.x.raw() >= parent.xOffset &&
                  camera.x.raw() <= parent.xOffset + parent.xWidth;
    }
    // Children start after the parent has emitted all its spans.
    // Reuse the same edges and avoid large recursive stack frames.
#ifdef SYS_GBA
    __attribute__((section(".ewram")))
#endif
    static ProjectedEdge edges[bsp::MaxSectorBoundaryEdges];
    unsigned count = 0;
    for (unsigned i = 0; i < sector.polygonCount; ++i) {
        const auto& edge = map.visibilityChains[sector.polygonOffset + i];
        if (edge.farZ <= camera.z.raw()) break;
        if (edge.linedef == range.line) continue;
        auto& e = edges[count];
        if (!projectLinedef(map, camera, view.projection, edge, e) || e.lastRow < range.first ||
            e.firstRow > range.last)
            continue;
        GeometryRatios.valid[count++] = 0;
    }
    // Portal recursion is deferred until this sector is finished. Each
    // child can then reuse the anchor cache. At most one range per row.
#ifdef SYS_GBA
    __attribute__((section(".ewram")))
#endif
    static Portal children[160];
    unsigned n = 0;
    for (unsigned row = range.first; row <= range.last;) {
        uint16_t last = range.last;
        unsigned winner = count;
        int64_t bestD = 0;
        for (unsigned i = 0; i < count; ++i) {
            const auto& e = edges[i];
            if (e.firstRow > row) {
                if (e.firstRow <= last) last = e.firstRow - 1;
                continue;
            }
            if (e.lastRow < row) continue;
            int64_t d;
            uint16_t stop = last;
            if (!projectedHitAt(map, e, row, d, stop)) continue;
            if (stop < last) last = stop;
            if (!inside && !projectedWindowInterval(e, camera, layer, row, d, last, k))
                continue;
            if (winner == count || projectedDepthBefore(e, d, edges[winner], bestD)) {
                winner = i;
                bestD = d;
            }
        }
        if (winner == count) {
            row = last + 1;
            continue;
        }
        const auto& e = edges[winner];
        const auto destination = e.destination;
        const bool portal = !k && destination != bsp::InvalidId && destination != range.id &&
                            view.root.stackCount > 1;
        const uint64_t divisor = magnitude(e.lambdaNumerator) * 262144;
        int64_t d = e.lambdaNumerator > 0 ? bestD : -bestD;
        int64_t step = e.lambdaNumerator > 0 ? e.denominatorStep : -e.denominatorStep;
        projectBound(bounds.left + row, last - row + 1, leftDelta * d, leftDelta * step,
                     divisor);
        projectBound(bounds.right + row, last - row + 1, rightDelta * d, rightDelta * step,
                     divisor);
        if (k) {
            for (unsigned j = row; j <= last; j++) {
                if (bounds.left[j] < clips.left[j]) bounds.left[j] = clips.left[j];
                if (bounds.right[j] > clips.right[j]) bounds.right[j] = clips.right[j];
            }
        } else if (portal) {
            bool open = false;
            for (unsigned j = row; j <= last; ++j) {
                clips.left[j] = bounds.left[j];
                clips.right[j] = bounds.right[j];
                if (clips.left[j] >= clips.right[j]) {
                    open = false;
                    continue;
                }
                if (!open) children[n++] = {destination, e.linedef, uint8_t(j), uint8_t(j)};
                children[n - 1].last = j;
                open = true;
            }
        }
        const auto id = e.surface;
        if (id != bsp::InvalidId) {
            const auto& surface = map.renderSurfaces[id];
            Span span{&surface,          {},           k,           surface.lightingGroup,
                      sector.lightLevel, view.horizon, &view.frame, &view.lighting,
                      &view.depth};
            if (prepareSurface(surface, camera, span.context)) {
                if (k && surface.vistaV != bsp::InvalidId) {
                    // The back portal has no free BG behind it. Its three
                    // generated views differ only inside the transparent cut.
                    const int x = camera.x.raw();
                    const int station = x < -3 * 256 ? 0 : x > 3 * 256 ? 2 : 1;
                    const int32_t offset = (int(surface.vistaV) << 8) +
                        station * span.context.vLimit - span.context.vBase;
                    span.context.vBase += offset;
                    // A single uninterrupted run can be switched atomically
                    // to the original transparent material after rasterization.
                    auto& run = view.portalRun;
                    if (!run.end) {
                        run.surface = id;
                        run.first = row;
                        run.offset = offset;
                    } else if (run.end != row || run.surface != id) {
                        run.surface = bsp::InvalidId;
                    }
                    run.end = last + 1;
                }
                draw(span, e, winner, row, last, view.rejected);
            }
        }
        row = last + 1;
    }
    for (unsigned j = 0; j < n; ++j) drawSector(view, children[j], 1);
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
                       LightingFrame& lighting, MapDepthFrame& depth, ObjFrame* objects) {
#ifdef RENDER_BENCHMARK
    beginRasterBenchmark();
#endif
    lighting.rows[160] = {
        {InvalidLightingGroup, 0},
        {InvalidLightingGroup, 0}
    };
    depth.rows[160] = {0, 0};
    uint16_t rejectedHits = 0;
    const auto clearOutput = [&frame, &depth]() {
        for (uint16_t row = 0; row < 160; ++row) {
            frame.flags[row] = 0;
            depth.rows[row] = {0, 0};
        }
    };
    if (sectorId >= map.sectors.count) {
#ifdef RENDER_BENCHMARK
        endRasterBenchmark();
#endif
        clearOutput();
        return rejectedHits;
    }
    const auto& sector = map.sectors[sectorId];
    if (sector.stackCount == 0) {
#ifdef RENDER_BENCHMARK
        endRasterBenchmark();
#endif
        clearOutput();
        return rejectedHits;
    }
    clearOutput();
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

    bsp::LinedefId entered = bsp::InvalidId;
    if (sector.opening != bsp::InvalidId) {
        const auto& gate = map.openings[sector.opening];
        if (fillsScreen(gate, camera, view)) {
            sectorId = gate.next;
            entered = gate.linedef;
        }
    }
    PortalRun run;
    const View ctx{map, camera, view, map.sectors[sectorId], frame, lighting, depth,
                   rejectedHits, horizonRow, run};
    drawSector(ctx, {sectorId, entered, 0, 159}, 0);
    if (objects && appendWalls(*objects, camera, sectorId,
                               rejectedHits ? bsp::InvalidId : run.surface)) {
        for (unsigned row = run.first; row < run.end; ++row)
            if (frame.flags[row] & 2) frame.affine[row].bg3Y -= run.offset;
    }
#ifdef RENDER_BENCHMARK
    endRasterBenchmark();
#endif
    return rejectedHits;
}
