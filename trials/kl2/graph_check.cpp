// Native control for production.py. Compare the actual overlay tile words,
// including partially clipped actors, across both directions and lenses.
#include "Route.hpp"
#include "Handicam.hpp"
#include "game/level/Level.hpp"
#include <cassert>
#include <cstdio>

namespace {
World world;
RenderFrame frame{};
LightingFrame lighting{};
MapDepthFrame depth{};
ObjFrame page{};
shop::Route route{};

#ifdef TURN_LOD
// The first sixteen slots share Z. Check ranking against live positions,
// including the patrolling fixture, before anyone leaves the frustum.
bool enlarged;
void checkCrowd() {
    assert(__builtin_popcount(crowdStats.admitted) == world.spriteDiagnostics.admittedObjects);
    assert(!(crowdStats.reduced & ~crowdStats.admitted));
    if (route.position <= 104) {
        int best = 1 << 30;
        unsigned nearest = 0;
        for (int i = 0; i < 16; ++i) {
            const auto& actor = world.actor(i);
            assert(actor.active && actor.sector == 0);
            if (level::thingTypes[actor.type].kind != bsp::ThingKind::Enemy) continue;
            const int dx = __builtin_abs(actor.x.raw() - world.camera.x.raw()) >> 3;
            if (dx < best) { best = dx; nearest = 0; }
            if (dx == best) nearest |= 1u << i;
        }
        assert(crowdStats.admitted & nearest);
    }
    if (route.position >= shop::elbows[0].start) return;
    for (int i = 0; i < page.actorCount; ++i) {
        const auto& obj = page.oam[i];
        if ((obj.attr0 & 256) && (obj.attr1 >> 14) == 2) {
            const auto matrix = (obj.attr1 >> 9) & 31;
            enlarged |= __builtin_abs(page.oam[matrix*4].affine) < 128;
        }
    }
}
#endif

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
#ifdef TURN_LOD
        enlarged = false;
#endif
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
#ifdef TURN_LOD
            checkCrowd();
#endif
            if (route.turning()) {
                auto* pixels = page.words + page.wallWordCount;
                assert(route.finish(world.camera, page, pixels));
                assert(page.fragmentWords == 1536);
                assert(std::fwrite(pixels, sizeof(*pixels), page.fragmentWords, stdout) == page.fragmentWords);
            }
            world.camera = base;
        }
#ifdef TURN_LOD
        assert(enlarged); // More than 2x native width in the first room.
#endif
    }
}
