#include <cassert>
#include <cstdint>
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
