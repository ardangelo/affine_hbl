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

#ifdef TURN_CROWD
// Force contention on a fresh view, then promote an excluded actor.
// Priority must take effect immediately, even during the re-entry delay.
void checkPriority() {
    route.reset(world);
    for (int i = 0; i < MaxMobjs; ++i) {
        world.actor(i) = world.actor(0);
        world.actor(i).x = world.camera.x;
    }
    auto draw = [] { world.Render(frame, lighting, depth, &page); };
    draw();
    assert(world.crowd.denied & (1u << 31));
    world.spritePlan.focus = 31;
    draw();
    assert(world.crowd.admitted & (1u << 31));
    world.spritePlan.focus = InvalidMobjId;
    world.actor(30).z = MapCoord::fromRaw(world.actor(0).z.raw() - 256);
    world.spritePlan.workBudget = 2;
    draw();
    assert(world.crowd.admitted & (1u << 30));
    // Clear contention without moving the two surviving enemies.
    // The previously denied slot must wait for two clear passes.
    for (int i = 0; i < 30; ++i) world.actor(i).active = false;
    assert(world.crowd.denied & (1u << 31));
    world.spritePlan.workBudget = SpritePlan{}.workBudget;
    for (int i = 0; i < 2; ++i) {
        draw();
        assert(world.crowd.admitted == (1u << 30));
    }
    draw();
    assert(world.crowd.admitted == (3u << 30));
    route.reset(world);
    assert(!world.crowd.admitted && !world.crowd.denied && !world.crowd.previousDenied);
}

// Compare to live ground distance while the group is inside the frustum.
bool enlarged;
void checkCrowd() {
    assert(__builtin_popcount(world.crowd.admitted) == world.spriteDiagnostics.admittedObjects);
    assert(!(world.crowd.denied & world.crowd.admitted));
    if (route.position >= shop::elbows[0].start) return;
    int best = 1 << 30;
    unsigned nearest = 0;
    bool distant = true;
    for (int i = 0; i < MaxMobjs; ++i) {
        const auto& actor = world.actor(i);
        if (!actor.active || actor.sector != 0 ||
            level::thingTypes[actor.type].kind != bsp::ThingKind::Enemy) continue;
        const int dx = __builtin_abs(actor.x.raw() - world.camera.x.raw()) >> 3;
        const int dz = (actor.z.raw() - world.camera.z.raw()) >> 3;
        if (dz < 16 * 32) distant = false;
        const int d = dx * dx + dz * dz;
        if (d < best) {
            best = d;
            nearest = 0;
        }
        if (d == best) nearest |= 1u << i;
    }
    if (distant) assert(world.crowd.admitted & nearest);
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
#ifdef TURN_CROWD
    checkPriority();
#endif
    for (int lens = 0; lens < 2; ++lens) {
#ifdef TURN_CROWD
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
#ifdef TURN_CROWD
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
#ifdef TURN_CROWD
        assert(enlarged); // More than 2x native width in the first room.
#endif
    }
}
