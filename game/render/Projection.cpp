#include "Projection.hpp"
#include "math/division.hpp"
#include "math/trig.hpp"
#include <climits>

namespace {
int32_t roundShift(int64_t value, unsigned bits) {
    return fixed::clampI64(fixed::roundShiftAway(value, bits));
}
void updateProjectionHorizon(Projection& projection) {
    const int32_t baseY =
        roundShift(multiplyWide(projection.forwardY, projection.focalDistance), 8);
    projection.horizon =
        int16_t(80 + fixed::roundShiftAway(normalizedRatioQ16(baseY, projection.upY), 16));
}
} // namespace

Projection::Projection()
    : focalDistance(80 << 8), forwardY(0), forwardZ(1 << 18), upY(1 << 18), upZ(0),
      verticalFov(angle90), pitch(), horizon(80) {}

void Projection::setVerticalFov(Angle fov) {
    verticalFov = clampVerticalFov(fov);
    const SignedAngle half{int16_t(verticalFov.raw() / 2)};
    const int32_t tangentQ18 = tanKernel(half);
    const int32_t focalQ16 = fixedRatioQ16(80 << 16, tangentQ18 >> 2);
    focalDistance = roundShift(focalQ16, 8);
    updateProjectionHorizon(*this);
}

void Projection::setPitch(SignedAngle angle) {
    pitch = clampPitch(angle);
    const int32_t tangentQ18 = tanKernel(pitch);
    const int32_t secantQ18 = secKernel(pitch);
    const int32_t cosineQ16 = fixedRatioQ16(1 << 16, secantQ18 >> 2);
    const int32_t cosineQ18 = cosineQ16 > (INT32_MAX >> 2) ? INT32_MAX : cosineQ16 << 2;
    const int32_t sineQ18 = roundShift(multiplyWide(tangentQ18, cosineQ18), 18);
    forwardY = sineQ18;
    forwardZ = cosineQ18;
    upY = cosineQ18;
    upZ = -sineQ18;
    updateProjectionHorizon(*this);
}
