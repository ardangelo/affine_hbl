#include "trig.hpp"

#ifdef SELF_TEST
extern "C" { uint16_t trigSelfTestFailures = 0; }

namespace {
void expect(bool condition) {
    if (!condition && trigSelfTestFailures != 0xffffu) ++trigSelfTestFailures;
}
}

void runTrigSelfTest() {
    trigSelfTestFailures = 0;
    expect(tanKernel(SignedAngle{}) == 0);
    expect(secKernel(SignedAngle{}) == (1 << 18));
    expect(tanKernel(signedAngle45) == (1 << 18));
    expect(tanKernel(-signedAngle45) == -(1 << 18));
    expect(secKernel(signedAngle45) == 370728);
    expect(secKernel(-signedAngle45) == 370728);
    expect(tanReduced(angle90) == INT32_MAX);
    expect(tanReduced(Angle{0xc000}) == INT32_MIN);
    expect(cordicAtan2(0, 0) == Angle{});
    expect(cordicAtan2(0, 1 << 18) == Angle{});
    expect(cordicAtan2(1 << 18, 0) == angle90);
    expect(cordicAtan2(0, -(1 << 18)) == angle180);
    expect(cordicAtan2(-(1 << 18), 0) == Angle{0xc000});
}
#else
void runTrigSelfTest() {}
#endif
