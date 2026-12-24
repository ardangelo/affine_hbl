#include "BSP.hpp"
#include "Lighting.hpp"
#include "World.hpp"
#include "Benchmark.hpp"
#include "generated/doorway_map.gen.hpp"
#include "generated/demo_assets.gen.hpp"

#include <climits>
#include <array>

#include "math/division.hpp"
#include "system/Optimize.hpp"

__attribute__((noinline)) bool clipAffineRows(uint8_t& first, uint8_t& last,
                    int64_t intercept, int64_t step, bool strictPositive) {
    if (first > last) return false;
    const auto passes = [=](unsigned row) {
        return intercept + step * row >= int(strictPositive);
    };
    if (!step) return passes(0);
    // Search from the failing endpoint towards the passing one. This
    // works in either direction, with the same inclusive edge rules.
    unsigned good = step > 0 ? last : first;
    unsigned bad = step > 0 ? first : last;
    if (!passes(good)) return false;
    if (passes(bad)) return true;
    for (;;) {
        const unsigned middle = (good + bad) >> 1;
        if (middle == good || middle == bad) break;
        if (passes(middle)) good = middle;
        else bad = middle;
    }
    (step > 0 ? first : last) = uint8_t(good);
    return true;
}

namespace {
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
        if (span == 16) {
            step = int32_t(uint32_t(delta) * 16u);
            return;
        }
        uint32_t dist = uint32_t(delta < 0 ? -delta : delta);
        uint32_t amount = span ? divideSpan16(dist * 256u + span - 1, span) : 0;
        step = delta < 0 ? -int32_t(amount) : int32_t(amount);
    }
    int32_t current() const { return int32_t(value) >> 8; }
    void advance(unsigned n = 1) { value += step * n; }
};
int64_t multiply32x64(int32_t factor, int64_t value) {
    return int64_t(factor) * value;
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
bool projectLinedef(const bsp::MapData& map, const Camera& camera,
                    const ViewProjection& view, const bsp::ChainEdge& edge,
                    ProjectedEdge& output) {
    const auto& line = map.linedefs[edge.linedef];
    const bool clipsNear = line.backSector == bsp::InvalidId;
    const auto& a = map.vertices[line.v0];
    const int32_t sy = edge.dy, sz = edge.dz;
    const int32_t cy = a.y - camera.y.raw(), cz = a.z - camera.z.raw();
    const auto numerator = cross(cy, cz, sy, sz);
    const auto denominator = cross(view.rayY, view.rayZ, sy, sz);
    const auto denominatorStep = cross(view.rayStepY, view.rayStepZ, sy, sz);
    const auto muNumerator = cross(cy, cz, view.rayY, view.rayZ);
    const auto muStep = cross(cy, cz, view.rayStepY, view.rayStepZ);
    uint8_t first = 0, last = 159;
    // Normalize the Q16 segment cross to the ray denominator's Q32 scale.
    const int64_t nearNumerator = numerator * 65536;
    // The two endpoint tests imply the denominator sign. Equality
    // would require both crosses to vanish, impossible for a nonzero
    // camera ray when the segment and eye have nonzero cross product.
    if (numerator > 0) {
        if (!clipAffineRows(first, last, muNumerator, muStep, false) ||
            !clipAffineRows(first, last, denominator - muNumerator,
                            denominatorStep - muStep, false) ||
            (clipsNear &&
             !clipAffineRows(first, last, 4 * nearNumerator - denominator,
                             -denominatorStep, false)))
            return false;
    } else if (numerator < 0) {
        if (!clipAffineRows(first, last, -muNumerator, -muStep, false) ||
            !clipAffineRows(first, last, muNumerator - denominator,
                            muStep - denominatorStep, false) ||
            (clipsNear &&
             !clipAffineRows(first, last, denominator - 4 * nearNumerator,
                             denominatorStep, false)))
            return false;
    } else {
        return false;
    }
    // Only visible candidates need a record in external RAM.
    output.lambdaNumerator = numerator;
    output.denominator = denominator;
    output.denominatorStep = denominatorStep;
    output.muNumerator = muNumerator;
    output.muStep = muStep;
    output.linedef = edge.linedef;
    output.surface = edge.surface;
    output.destination = edge.destination;
    output.firstRow = first;
    output.lastRow = last;
    return true;
}
constexpr uint16_t GeometryAnchorRows = 16;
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

// draw carries the last pair into the next interval. A split
// across spans may recompute an anchor instead of caching every edge.
inline void geometryRatiosAt(const ProjectedEdge& e, unsigned row, int32_t& l, int32_t& t) {
    anchorPair(e.lambdaNumerator * 1024, e.muNumerator + e.muStep * row,
               e.denominator + e.denominatorStep * row, l, t);
}

GBA_COLD_CODE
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
// Only a surface grazing the near clip can straddle the threshold.
GBA_COLD_CODE
bool clipGrazingSpan(const bsp::Linedef& line, const ProjectedEdge& segment,
                     uint16_t row, uint16_t& eligibilityLast) {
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
__attribute__((noinline)) bool projectedHitAt(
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
    return clipGrazingSpan(line, segment, row, eligibilityLast);
}
GBA_COLD_CODE bool projectedDepthBefore(const ProjectedEdge& candidate,
                                        int64_t candidateDenominator, const ProjectedEdge& current,
                                        int64_t currentDenominator, unsigned row,
                                        uint16_t& last) {
    // At a reflex corner the two projecting edges overlap. Their depths
    // tie only on the shared endpoint, whose linedef priority may differ
    // from the winner immediately beside it. Reconsider that row alone.
    if (last > row && candidate.lastRow == last && current.lastRow == last) {
        const auto mu = candidate.muNumerator + candidate.muStep * last;
        if (mu == 0 || mu == candidate.denominator + candidate.denominatorStep * last)
            --last;
    }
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
        last = row;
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
    last = row;
    return candidate.linedef <
        current.linedef;
}
// Work a contiguous interval in short passes. Only the window calculation
// needs the two wide rational accumulators. Keep them out of texture setup.
struct Windows {
    uint8_t left[160], right[160];
};
// Each level retains its own bounds. The outer window is already the
// exact clipping interval needed by the deferred children.
EWRAM_BSS Windows windows[2];

__attribute__((noinline)) GBA_OPTIMIZE("no-tree-loop-distribute-patterns")
void projectBound(uint8_t* out, unsigned n, int64_t first,
                  int64_t delta, uint64_t divisor) {
    RationalStepper edge(first, delta, divisor, n - 1);
    if (!delta || (!edge.increment && !edge.step)) {
        uint8_t x = edge.windowCeil();
#pragma GCC unroll 8
        for (unsigned i = 0; i < n; ++i) out[i] = x;
        return;
    }
    // Door jambs commonly share at least 14 zero bits across all
    // three terms. Cancel them only when exact. A 31-bit denominator
    // leaves enough room for the sum of two reduced remainders.
    constexpr unsigned shift = 14;
    if (((edge.divisor | edge.increment | edge.remainder) & ((1u << shift) - 1)) == 0 &&
        (edge.divisor >> (31 + shift)) == 0) {
        unsigned r = edge.remainder >> shift;
        const unsigned add = edge.increment >> shift, den = edge.divisor >> shift;
        int x = 120 + edge.whole;
        for (unsigned i = 0; i < n; ++i) {
            out[i] = RationalStepper::clip(x + (r != 0));
            x += edge.step;
            r += add;
            if (r >= den) {
                r -= den;
                ++x;
            }
        }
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
GBA_COLD_CODE int32_t compareWindowScaled(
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
GBA_COLD_CODE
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
GBA_COLD_CODE GBA_OPTIMIZE("Os")
bool projectedWindowInterval(const ProjectedEdge& segment,
                             const Camera& camera, const bsp::Layer& layer,
                             uint16_t row, int64_t denominator,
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
        context, denominator, k ? windows[0].left[row] : 0, k ? windows[0].right[row] : 240);
    int64_t probeDenominator = denominator;
    if (intersects) {
        if (row < intervalLast) {
            const int64_t lastDenominator =
                denominator +
                segment.denominatorStep *
                    uint16_t(intervalLast - row);
            if (projectedWindowIntersects(context, lastDenominator,
                                          k ? windows[0].left[intervalLast] : 0,
                                          k ? windows[0].right[intervalLast] : 240))
                return true;
        }
        while (row < intervalLast) {
            ++row;
            probeDenominator +=
                segment.denominatorStep;
            if (!projectedWindowIntersects(context, probeDenominator, k ? windows[0].left[row] : 0,
                                           k ? windows[0].right[row] : 240)) {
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
        if (projectedWindowIntersects(context, probeDenominator, k ? windows[0].left[row] : 0,
                                      k ? windows[0].right[row] : 240)) {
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
    unsigned focalQ8;
    unsigned room;
    LayerLighting material() const {
        const unsigned bank = context.vBase >= (192 << 8) ? 3 : surface->materialV0 >> 6;
        return {uint8_t(group), uint8_t(bank), uint8_t(room), 0};
    }
    LayerLighting light(int lambdaQ16) const {
        // Q16 ray multiplier times Q8 focal length gives camera depth.
        const auto depthQ8 = (unsigned(lambdaQ16) * focalQ8 + 32768) >> 16;
        auto result = material();
        result.lightLevel = lighting::level(level, depthQ8, group == 0);
        return result;
    }
    RenderFrame* frame;
    LightingFrame* lighting;
    MapDepthFrame* depth;
};
// Maximum 8.8 texture step across a 128-texel wall. Halving
// the entry gives the exact bound for 64 texels too.
constexpr auto paBounds() {
    std::array<uint16_t, 240> table{};
    for (int w = 1; w < 240; ++w)
        table[w] = 32767 / w;
    return table;
}
constexpr auto maxPa = paBounds();
inline int boundPa(int width, int size) {
    return size == 32768   ? maxPa[width]
           : size == 16384 ? maxPa[width] >> 1
                           : fixedRatioQ16(size - 1, width << 16);
}
// With level sight the front and back door planes have constant depth
// and screen bounds. Advance just the V coordinate between anchor rows.
template <unsigned k>
__attribute__((noinline)) GBA_OPTIMIZE("Os") unsigned
repeatWall(const Span& span, unsigned row, unsigned end, int dist, ParameterStepper mu) {
    const auto& ctx = span.context;
    const auto& bounds = windows[k];
    const int l = bounds.left[row], r = bounds.right[row];
    if (l >= r)
        return 0;
    int pa = dist >> 6;
    if (pa > 32767)
        return end - row;
    const int width = r - l - 1;
    if (pa * width >= ctx.uEnd - ctx.uBegin) pa = boundPa(width, ctx.uEnd - ctx.uBegin);
    int x = ctx.xBase - pa * 120;
    const int lo = ctx.uBegin - pa * l;
    const int hi = ctx.uEnd - 1 - pa * (r - 1);
    if (x < lo)
        x = lo;
    if (x > hi)
        x = hi;

    const auto light = span.light(dist);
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
        if constexpr (k) frame.flags[row] |= 2;
        else frame.flags[row] = 1;
        auto& d = span.depth->rows[row];
        (k ? d.backQ16 : d.frontQ16) = dist;
        auto& line = span.lighting->rows[row];
        (k ? line.back : line.front) = light;
    }
    return 0;
}
// Clipping bounds mu to [0, 65536]. With a forward 64-texel
// subrange inside the material only the exclusive end needs clamping.
constexpr bool compactSurfaceMapping() {
    for (const auto& surface : generated::doorway::renderSurfaces) {
        if (surface.textureV0Q8 < 0 || surface.textureVDeltaQ8 < 0 ||
            surface.textureV0Q8 + surface.textureVDeltaQ8 > 64 * 256 ||
            surface.materialV1 - surface.materialV0 != 64)
            return false;
    }
    return generated::doorway::uniformScaleQ8 == 1024;
}
template <unsigned k>
__attribute__((noinline)) GBA_OPTIMIZE("O2", "no-tree-loop-im", "no-ivopts") unsigned
emit(const Span& span, unsigned row, unsigned end, ParameterStepper lambda, ParameterStepper mu) {
    const auto& ctx = span.context;
    const auto& surf = *span.surface;
    unsigned rejected = 0;

    const int scale = surf.textureVDeltaQ8;
    auto& frame = *span.frame;
    auto& depth = *span.depth;
    auto& lighting = *span.lighting;
    const auto& bounds = windows[k];
    // Hoist the constant portion of the lighting ramp out of the row loop.
    static_assert(lighting::farDepthQ8 == 4096);
    const int base = lighting::peak(span.level) << 4;
    const int loss = base - span.level * lighting::farSixteenths;
    const unsigned maxDepth = lighting::farDepthQ8;
    const int add = span.group == 0 ? lighting::lavaBoost : 0;
    const unsigned group = __builtin_bit_cast(uint16_t, span.material());
    const unsigned focal = span.focalQ8;
    for (; row < end; ++row, lambda.advance(), mu.advance()) {
        int l = bounds.left[row], r = bounds.right[row];
        if (l >= r) continue;
        const int t = mu.current();
        const int dist = lambda.current();
        int localV, pa;
        if constexpr (compactSurfaceMapping()) {
            localV = surf.textureV0Q8 + int((unsigned(t) * unsigned(scale) + 32768u) >> 16);
            if (localV > 16383) localV = 16383;
            pa = dist >> 6;
        } else {
            const int clamped = t < 0 ? 0 : t > 65535 ? 65535 : t;
            const int64_t product = int64_t(clamped) * scale;
            localV = surf.textureV0Q8 + int32_t((product + 32768 - int(product < 0)) >> 16);
            if (localV == ctx.vLimit) --localV;
            if (localV < 0 || localV >= ctx.vLimit) {
                ++rejected;
                continue;
            }
            pa = int((int64_t(dist) * surf.texelsPerUnitQ8) >> 16);
        }
        if (pa > 32767) {
            ++rejected;
            continue;
        }
        int width = r - l - 1;
        if (pa * width >= ctx.uEnd - ctx.uBegin) pa = boundPa(width, ctx.uEnd - ctx.uBegin);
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
        const unsigned z = (unsigned(dist) * focal + 32768) >> 16;
        unsigned shade =
            (((base << 12) + 32768 - loss * (z > maxDepth ? maxDepth : z)) >> 16) + add;
        if (shade > 31) shade = 31;
        (k ? light.back : light.front) =
            __builtin_bit_cast(LayerLighting, uint16_t(group + (shade << 8)));
    }
    return rejected;
}
__attribute__((noinline)) GBA_OPTIMIZE("O2") void draw(const Span& span, const ProjectedEdge& edge,
                                                    unsigned row, unsigned last,
                                                    uint16_t& rejected) {
    unsigned anchor = edge.firstRow + ((row - edge.firstRow) & ~15u);
    int32_t startL, startT;
    geometryRatiosAt(edge, anchor, startL, startT);
    const auto& bounds = windows[span.layer];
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
        geometryRatiosAt(edge, stop, endL, endT);
        ParameterStepper lambda(startL, endL, stop - anchor);
        ParameterStepper mu(startT, endT, stop - anchor);
        lambda.advance(row - anchor);
        mu.advance(row - anchor);
        unsigned end = stop < last ? stop : last + 1;
        if (flat)
            rejected += span.layer ? repeatWall<1>(span, row, end, lambda.current(), mu)
                                   : repeatWall<0>(span, row, end, lambda.current(), mu);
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
GBA_COLD_CODE bool fillsScreen(const bsp::Opening& gate, const Camera& camera,
                                          const ViewProjection& rays) {
    const int32_t distance = gate.z - camera.z.raw();
    if (distance <= 0 || camera.z.raw() < gate.startZ) return false;
    const int32_t dx = camera.x.raw();
    // Keep the conservative room-skip margin out of wall rasterization.
    constexpr int inset = 256 / 2;
    if (dx < gate.left + inset || dx > gate.right - inset) return false;
    const int64_t radius = int64_t(distance) * (120 << 18);
    const int32_t nearSide = dx - gate.left < gate.right - dx ? dx - gate.left : gate.right - dx;
    for (int row : {0, 159}) {
        const int32_t z = rays.rayZ + rays.rayStepZ * row;
        const int32_t y = rays.rayY + rays.rayStepY * row;
        const int64_t height = int64_t(distance) * y;
        if (z <= 0 || radius > int64_t(nearSide - inset) * z ||
            height < int64_t(gate.bottom + inset - camera.y.raw()) * z ||
            height > int64_t(gate.top - inset - camera.y.raw()) * z)
            return false;
    }
    return true;
}

// Trim the child to rows where BG2 can actually be transparent. Compile
// the interval in texture coordinates, so clipping agrees with the sampled
// V even when perspective interpolation rounds a lintel by a pixel.
struct DoorRows {
    struct Interval { int first = 0, end = 0; };
    Interval rows[std::size(generated::doorway::linedefs)]{};

    constexpr DoorRows() {
        using namespace generated;
        for (const auto& gate : doorway::openings) {
            const auto& line = doorway::linedefs[gate.linedef];
            const auto& side = doorway::sidedefs[line.sidedefOffset];
            const auto& material = doorway::materials[side.material];
            auto& interval = rows[gate.linedef];
            for (int v = material.v0; v < material.v1; ++v) {
                for (int u = material.u0; u < material.u1; ++u) {
                    const auto tile = assets::tilemap[
                        (v >> 3) * assets::affineMapSize + (u >> 3)];
                    if (assets::tiles[tile * 64 + (v & 7) * 8 + (u & 7)] == 0) {
                        if (!interval.end) interval.first = v * 256;
                        interval.end = (v + 1) * 256;
                        break;
                    }
                }
            }
        }
    }
};
constexpr DoorRows doorRows;

struct PortalRun {
    PortalSpan span;
    bsp::SectorId wallRoot;
    ObjFrame* objects;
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
    PortalRun& portalRun;
};
struct Portal {
    bsp::SectorId id;
    bsp::LinedefId line;
    uint8_t first, last;
};
// Match draw()'s 16-row interpolation exactly. Clipping against the
// geometric lintel instead can leave a transparent row above the cut.
// Both eligible materials have a rectangular opening from V=0 to
// doorRows.end, and are mapped bottom to top over the full wall.
GBA_COLD_CODE unsigned openingRow(const ProjectedEdge& edge, unsigned row, unsigned last) {
    const auto& surface = generated::doorway::renderSurfaces[edge.surface];
    const auto opening = doorRows.rows[edge.linedef];
    const int base = surface.materialV0 * 256;
    if (opening.first != base || opening.end <= base || surface.textureVDeltaQ8 != 64 * 256)
        return last + 1;
    // Wall V = (mu + 2) >> 2. Find the last opaque anchor and step
    // only that block to locate the first transparent row.
    const int threshold = (opening.end - base) * 4 - 2;
    unsigned a = edge.firstRow + ((row - edge.firstRow) & ~15u);
    unsigned b = edge.firstRow + ((last - edge.firstRow) & ~15u);
    int32_t lambda, start, stop;
    geometryRatiosAt(edge, a, lambda, start);
    if (start < threshold)
        return row;
    while (a < b) {
        const unsigned mid = a + (((b - a + 16) / 32) << 4);
        geometryRatiosAt(edge, mid, lambda, stop);
        if (stop < threshold) {
            b = mid - 16;
        } else {
            a = mid;
            start = stop;
        }
    }
    b = a + 16;
    if (b > edge.lastRow) b = edge.lastRow;
    geometryRatiosAt(edge, b, lambda, stop);
    ParameterStepper mu(start, stop, b - a);
    while (a <= last && mu.current() >= threshold) {
        ++a;
        mu.advance();
    }
    return a < row ? row : a;
}

// Reuse the same hardware layer for a nearer lintel and a deeper
// sector below it. The projected jamb nearest the eye must clear both
// screen edges over the interval, including one pixel for rounding.
GBA_COLD_CODE bool advanceRows(const View& view, const ProjectedEdge& edge,
                               unsigned first, unsigned last, unsigned layer, Portal& next) {
    const auto& map = view.map;
    const auto& camera = view.camera;
    const auto& rays = view.projection;
    const int x = camera.x.raw(), z = camera.z.raw();
    const int dx = x < 0 ? -x : x;
    if (dx > 6 * 256 || edge.surface == bsp::InvalidId ||
        map.sectors[edge.destination].opening == bsp::InvalidId)
        return false;
    const auto& sector = map.sectors[map.linedefs[edge.linedef].frontSector];
    const auto& gate = map.openings[sector.opening];
    const int dz = gate.z - z;
    const int minRow = rays.rayStepZ > 0 ? first : last;
    const int rz = rays.rayZ + rays.rayStepZ * minRow;
    const int64_t radius = int64_t(dz) * (121 << 18);
    const bool fullWidth = radius <= int64_t(gate.right - dx) * rz;
    if (!fullWidth && !layer)
        return false;
    const unsigned start = openingRow(edge, first, last);
    if (start > last)
        return false;
    if (layer) {
        auto& span = view.portalRun.span;
        if (camera.projection.forwardY && z > 12 * 256) return false;
        span.seamStart = start;
        span.wallStart = first;
        span.seamEnd = last + 1;
        if (!appendWalls(*view.portalRun.objects, camera, view.portalRun.wallRoot, span)) {
            span.seamEnd = 0;
            return false;
        }
    }
    next = {edge.destination, edge.linedef, uint8_t(start), uint8_t(last)};
    return true;
}

// Projection into the shared YZ profile is invariant under a strafe.
// Retain one clipped list per sector. Window positions, portal choices,
// texture U, depth comparisons and OBJ admission still run every frame.
struct ProjectedSector {
    ProjectedEdge edges[bsp::MaxSectorBoundaryEdges];
    unsigned count;
    ViewProjection projection;
    int y, z;
    unsigned clip;
};

__attribute__((noinline)) GBA_OPTIMIZE("Os")
const ProjectedSector& projectedSector(const View& view, Portal range) {
    EWRAM_BSS static ProjectedSector cache[std::size(generated::doorway::sectors)];
    const auto& map = view.map;
    const auto& camera = view.camera;
    const auto& sector = map.sectors[range.id];
    const bool reusable = &map == &generated::doorway::map;
    auto& saved = cache[reusable ? range.id : 0];
    const auto& p = view.projection;
    // Pack the incoming edge and half-open row range. An exclusive
    // end is always positive, leaving zero for invalid entries.
    const unsigned clip = (unsigned(range.line) << 16) | (range.first << 8) | (range.last + 1);
    if (reusable && saved.clip == clip && saved.y == camera.y.raw() && saved.z == camera.z.raw() &&
        saved.projection.rayY == p.rayY && saved.projection.rayZ == p.rayZ &&
        saved.projection.rayStepY == p.rayStepY && saved.projection.rayStepZ == p.rayStepZ)
        return saved;
    saved.clip = reusable ? clip : 0;
    saved.y = camera.y.raw();
    saved.z = camera.z.raw();
    saved.projection = p;
    auto* edges = saved.edges;
    unsigned count = 0;
    for (unsigned i = 0; i < sector.polygonCount; ++i) {
        const auto& edge = map.visibilityChains[sector.polygonOffset + i];
        if (edge.farZ <= camera.z.raw()) break;
        if (edge.linedef == range.line) continue;
        auto& e = edges[count];
        if (!projectLinedef(map, camera, view.projection, edge, e) || e.lastRow < range.first ||
            e.firstRow > range.last)
            continue;
        ++count;
    }
    saved.count = count;
    return saved;
}

// A redirect replaces the normal child traversal for Doorway's single
// outgoing portal. Finish emitting the parent spans before descending.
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
    // A child entered by a real BG window, a full-width cut, or the
    // joined jambs. Keep the route even if its parent layer is reused.
    if (auto* obj = view.portalRun.objects; obj && range.id > obj->root) {
        auto& gate = obj->entrances[range.id - 1];
        using E = ObjFrame::Entrance;
        gate = {range.first, uint8_t(range.last + 1),
                !k ? E::Full : view.portalRun.span.seamEnd ? E::Joined : E::Front};
    }
    const auto& projected = projectedSector(view, range);
    const auto* edges = projected.edges;
    const unsigned count = projected.count;
    // At most one child range per row. Finish the sector before descending.
    EWRAM_BSS static Portal children[160];
    unsigned n = 0;
    Portal cut{bsp::InvalidId, 0, 0, 0};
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
            if (winner == count || projectedDepthBefore(e, d, edges[winner], bestD, row, last)) {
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
        const unsigned after = last + 1;
        const bool reuse = destination != bsp::InvalidId && view.portalRun.objects &&
                           !view.portalRun.span.seamEnd &&
                           advanceRows(view, e, row, last, k, cut);
        if (reuse) {
            if (cut.first == row) {
                row = after;
                continue;
            }
            last = cut.first - 1;
        }
        auto& bounds = windows[k];
        projectBound(bounds.left + row, last - row + 1, leftDelta * d, leftDelta * step,
                     divisor);
        projectBound(bounds.right + row, last - row + 1, rightDelta * d, rightDelta * step,
                     divisor);
        if (k) {
            for (unsigned j = row; j <= last; j++) {
                if (bounds.left[j] < windows[0].left[j]) bounds.left[j] = windows[0].left[j];
                if (bounds.right[j] > windows[0].right[j]) bounds.right[j] = windows[0].right[j];
            }
        } else if (portal && inside && !reuse) {
            // With the eye inside the layer, the projected interval
            // contains the center pixel throughout the run.
            children[n++] = {destination, e.linedef, uint8_t(row), uint8_t(last)};
        } else if (portal && !reuse) {
            bool open = false;
            for (unsigned j = row; j <= last; ++j) {
                if (windows[0].left[j] >= windows[0].right[j]) {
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
                      sector.lightLevel, unsigned(camera.projection.focalDistance), range.id, &view.frame, &view.lighting,
                      &view.depth};
            if (prepareSurface(surface, camera, span.context)) {
                if (k && !reuse && surface.vistaV != bsp::InvalidId) {
                    // Keep the surround on BG3. The aperture is shared
                    // by all rows of this portal in the current frame.
                    span.group = lighting::vistaGroup;
                    span.context.vBase = int(surface.vistaV) << 8;
                    auto& run = view.portalRun.span;
                    if (!run.end) {
                        run.surface = id;
                        run.first = row;
                    }
                    run.end = last + 1;
                    auto* obj = view.portalRun.objects;
                    if (obj) {
                        for (unsigned r = range.id; r < 3; ++r)
                            obj->entrances[r] = {uint8_t(run.first), uint8_t(run.end),
                                                 ObjFrame::Entrance::Vista};
                    }
                }
                // Short risers sample the fixed-palette copy of the trim.
                if (surface.lightingGroup == uint8_t(bsp::LightingGroup::Ambient) &&
                    surface.textureVDeltaQ8 < 64 * 256)
                    span.context.vBase = 320 << 8;
                draw(span, e, row, last, view.rejected);
            }
        }
        row = after;
    }
    if (cut.id != bsp::InvalidId) {
        auto& run = view.portalRun;
        if (!k) run.wallRoot = cut.id;
        // Retain the original BG2 window when substituting C for B
        // on BG3. The physical X layer comes from B's child stack.
        const View next{map, camera, view.projection, k ? sector : map.sectors[cut.id],
                        view.frame, view.lighting, view.depth, view.rejected, run};
        drawSector(next, cut, k);
        return;
    }
    for (unsigned j = 0; j < n; ++j) {
        auto child = children[j];
        const auto span = doorRows.rows[child.line];
        if (span.end && !view.rejected) {
            unsigned first = child.first, end = child.last + 1;
            const auto solid = [&](unsigned r) {
                const auto v = view.frame.affine[r].bg2Y;
                return unsigned(v - span.first) >= unsigned(span.end - span.first);
            };
            while (first < end && solid(first)) ++first;
            while (first < end && solid(end - 1)) --end;
            if (first == end) continue;
            child.first = uint8_t(first);
            child.last = uint8_t(end - 1);
        }
        drawSector(view, child, 1);
    }
}
}
// The compiled chain starts with the farthest edge. Interior vaults
// and steps change vertex numbering without moving the end of the map.
constexpr int doorwayEndZ() {
    using namespace generated::doorway;
    return visibilityChains[sectors[map.sectors.count - 1].polygonOffset].farZ;
}

// Verify that only the two end walls of each sector can intersect the
// fast lookup band, and that each end is the next sector's start.
constexpr bool hasCentralBand() {
    using namespace generated::doorway;
    if (map.sectors.count != 4) return false;
    for (int i = 0; i < 4; ++i) {
        const int start = i ? openings[i-1].z : vertices[0].z;
        const int end = i == 3 ? doorwayEndZ() : openings[i].z;
        const auto& room = sectors[i];
        int walls = 0;
        for (int j = 0; j < room.polygonCount; ++j) {
            const auto& a = vertices[polygonVertices[room.polygonOffset + j]];
            const auto& b = vertices[polygonVertices[room.polygonOffset + (j+1) % room.polygonCount]];
            if (a.z < start || a.z > end) return false;
            if ((a.y <= -4*256 && b.y <= -4*256) || (a.y >= 7*256 && b.y >= 7*256))
                continue;
            if (a.z != b.z || (a.z != start && a.z != end)) return false;
            walls |= a.z == start ? 1 : 2;
        }
        if (walls != 3) return false;
    }
    return true;
}

// Doorway's sectors have disjoint Z interiors. Within the shared vertical
// band every slice is solid, including the stair steps. Keep the general
// polygon test for points near the floor, ceiling, or in another map.
GBA_COLD_CODE bsp::SectorId locateSector(const bsp::MapData& map, MapCoord y, MapCoord z) {
    constexpr bool fast = hasCentralBand();
    if (fast && &map == &generated::doorway::map && y.raw() > -4 * 256 && y.raw() < 7 * 256) {
        using namespace generated::doorway;
        if (z.raw() < vertices[0].z || z.raw() > doorwayEndZ()) return bsp::InvalidId;
        return (z.raw() > openings[0].z) + (z.raw() > openings[1].z) + (z.raw() > openings[2].z);
    }
    // Outside the central band, skip polygons whose far edge is behind
    // the point. Keep equality so shared edges retain authored ownership.
    for (uint16_t sectorId = 0; sectorId < map.sectors.count; ++sectorId) {
        const auto& sector = map.sectors[sectorId];
        if (fast && &map == &generated::doorway::map &&
            z.raw() > map.visibilityChains[sector.polygonOffset].farZ)
            continue;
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

GBA_OPTIMIZE("O2", "no-tree-loop-distribute-patterns")
uint16_t rasterizeView(const bsp::MapData& map, const Camera& camera,
                       bsp::SectorId sectorId, RenderFrame& frame,
                       LightingFrame& lighting, MapDepthFrame& depth, ObjFrame* objects) {
#ifdef RENDER_BENCHMARK
    beginRasterBenchmark();
#endif
    if (objects) {
        objects->root = sectorId;
        objects->jambRatio = objects->jambStep = 0;
        objects->entryCount = objects->actorCount = objects->matrixCount = 0;
        objects->wallWordCount = objects->fragmentWords = objects->wallCycles = 0;
        objects->portal.tileCount = 0;
        for (auto& entry : objects->entrances) entry = {};
    }
    lighting.rows[160] = {
        {InvalidLightingGroup, 0, 0, 0},
        {InvalidLightingGroup, 0, 0, 0}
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
    // World::Render clears inactive depth slots when finalizing windows.
    for (unsigned row = 0; row < 160; ++row) frame.flags[row] = 0;
    const int32_t dQ8 = camera.projection.focalDistance;
    const int32_t baseY = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardY) * dQ8, 8));
    const int32_t baseZ = fixed::clampI64(fixed::roundShiftAway(
        int64_t(camera.projection.forwardZ) * dQ8, 8));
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
    PortalRun run{{}, sectorId, objects};
    const View ctx{map, camera, view, map.sectors[sectorId], frame, lighting, depth,
                   rejectedHits, run};
    drawSector(ctx, {sectorId, entered, 0, 159}, 0);
    if (objects) {
        if (!run.span.seamEnd)
            appendWalls(*objects, camera, run.wallRoot, run.span);
        if (run.span.end)
            drawPortal(objects->portal, camera, run.span, frame);
    }
#ifdef RENDER_BENCHMARK
    endRasterBenchmark();
#endif
    return rejectedHits;
}
