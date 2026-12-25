// Native control for production.py. Compare the actual overlay tile words,
// including partially clipped actors, across both directions and lenses.
#include "Route.hpp"
#include "Handicam.hpp"
#include <cassert>
#include <cstdio>

namespace {
World world;
RenderFrame frame{};
LightingFrame lighting{};
MapDepthFrame depth{};
ObjFrame page{};
shop::Route route{};

void preparePair() {
    using namespace turns;
    for (unsigned side = 0; side < 2; ++side) {
        int calls = 0;
        while (needsGeometry(side)) {
            assert(++calls <= 3);
            assert(buildGeometry(route.reference, side));
            // Exercise the same shared workspace between phases as a
            // normal live render. Nothing in it may survive until resume.
            world.Render(frame, lighting, depth, &page);
        }
        beginSampling();
        while (progress[side] < complete) sample(side, layers(side));
    }
    assert(ready());
}
}

int main() {
    turns::initialize();
    for (int lens = 0; lens < 2; ++lens) {
        route.wide = lens;
        route.reset(world);
        shop::Handicam motion{};
        preparePair();
        for (int i = 1; i <= shop::end*2; ++i) {
            const int delta = i <= shop::end ? 1 : -1;
            route.advance(world, delta);
            assert(route.position == (delta > 0 ? i : 2*shop::end-i));
            if (!turns::ready()) preparePair();
            const auto base = world.camera;
            world.camera = motion.resolve(route, base, delta, true);
            route.render(world, [] { world.Render(frame, lighting, depth, &page); });
            assert(!world.spriteDiagnostics.droppedObjects);
            if (route.turning()) {
                auto* pixels = page.words + page.wallWordCount;
                assert(route.finish(world.camera, page, pixels));
                assert(page.fragmentWords == 1536);
                assert(std::fwrite(pixels, sizeof(*pixels), page.fragmentWords, stdout) == page.fragmentWords);
            }
            world.camera = base;
        }
    }
}
