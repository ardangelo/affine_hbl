#include "Route.hpp"
#include "math/trig.hpp"
#include "Depth.hpp"
#include "game/render/SoftwareRenderer.hpp"
#include <cassert>
#include <cstdio>

namespace {
World world;
RenderFrame frames[2];
LightingFrame lighting[2];
MapDepthFrame depths[2];
ObjFrame pages[2];
GeometryReuse history[2];
PaletteFrame palette;
uint32_t pixels[240*160];
int serial;
shop::Route route{};

#if KL2_CHAIN
// Holding the same pose across the handoff must not reuse the covered
// actor page as a live background, or keep walls on the actor pass.
void checkPassHandoff() {
    auto& page = pages[0];
    auto draw = [&](bool covered) {
        world.turnActorsOnly = covered;
        world.Render(frames[0], lighting[0], depths[0], &page, &history[0]);
        assert(history[0].valid && history[0].turnActorsOnly == covered);
        assert(!world.diagnostics.rejectedHits);
    };
    draw(false);
    const auto words = page.wallWordCount;
    assert(words);
    draw(true);
    assert(!page.wallWordCount && page.entryCount == page.actorCount);
    draw(true);
    assert(!page.wallWordCount && page.entryCount == page.actorCount);
    draw(false);
    assert(page.wallWordCount == words);
}

// Finish the round trips first so this check starts on a fully prepared
// first bend. Choose a new reference pose to force a prediction miss.
void checkPrediction() {
    using namespace turns;
    const auto& next = shop::elbows[1];
    assert(route.index == 0 && ready() && !predicting());
    auto pose = route.reference;
    pose.x = WorldX::fromRaw(32);
    assert(predict(pose,next) && predicting());
    beginSampling();
    predictRow();
    cancelPrediction();
    assert(ready() && !predicting());
    assert(predict(pose,next) && predicting());
    assert(!predict(pose,next));
    beginSampling();
    for (int i = 0; i < 9; ++i) predictRow();
    const auto builds = activeBuilds;
    request(pose,MapCoord::fromRaw(next.inZ),MapCoord::fromRaw(next.outZ),1);
    assert(!ready() && !predicting() && !needsGeometry(0) && needsGeometry(1));
    assert(!predict(pose,next));
    beginSampling();
    sample(0,layers(0));
    assert(progress[0] == 9); // Geometry and eight restored rows.
    sample(0,layers(0));
    assert(progress[0] == 10);
    while (progress[0] < complete) sample(0,layers(0));
    assert(activeBuilds == builds);
    // Changing the reference mid-job must discard the partial pose.
    pose.x = WorldX::fromRaw(-32);
    request(pose,MapCoord::fromRaw(next.inZ),MapCoord::fromRaw(next.outZ),1);
    assert(needsGeometry(0) && needsGeometry(1) && !progress[0] && !progress[1]);
}
#endif

#if !KL2_CHAIN
// Test a different profile, including a falling step in front of the rail.
void checkDepths() {
    constexpr bsp::Sector rooms[] = {{0,0,3}};
    constexpr bsp::Linedef lines[] = {{0,1},{2,3},{4,5}};
    constexpr bsp::ChainEdge edges[] = {{3000,1024,0,0},{1600,128,0,1},{900,-128,0,2}};
    constexpr bsp::Vertex points[] = {{-512,3000},{512,3000},{-512,1600},
                                     {-384,1600},{-384,900},{-512,900}};
    bsp::MapData map{};
    map.sectors = {rooms,1};
    map.linedefs = {lines,3};
    map.visibilityChains = {edges,3};
    map.vertices = {points,6};
    auto d = shop::depths(map,0,600,64);
    assert(d.room == 2400 && d.rail == 1000 && d.drop == 448);
    d = shop::depths(map,0,1700,64);
    assert(d.room == 1300 && d.rail == d.room && !d.drop);
}

// Export the trial track in Q8 so Blender can follow the same samples.
void checkTrack() {
    using namespace shop;
    auto file = std::fopen("track.txt","w");
    assert(file);
    Offset prev{0,-reach-entryStep*64};
    for (int i = 0; i <= end; ++i) {
        const int z = sourceZ(i, i >= exitStep);
        const Offset eye = i < entryStep ? Offset{0,z-incomingZ} :
                           i > exitStep ? Offset{z-outgoingZ,0} : turnEye(i-entryStep);
        const int dx = eye.right-prev.right, dz = eye.forward-prev.forward;
        assert(dx >= 0 && dz >= 0);
        if (i) {
            const int speedSquared = dx*dx + dz*dz;
            assert(speedSquared >= 63*63 && speedSquared <= 65*65);
        }
        if (i == entryStep) assert(eye.forward == z-incomingZ && !eye.right);
        if (i == exitStep) assert(eye.right == z-outgoingZ && !eye.forward);
        std::fprintf(file,"%d %d %d\n",eye.right,eye.forward,z);
        prev = eye;
    }
    assert(prev.right == reach+4*256 && !prev.forward);
    std::fclose(file);
}

#endif

// The host uses libm, while the ARM trig kernels round these two inputs
// one unit differently. Match the measured ROM camera for the screenshot
// references. Check the unadjusted host projection before snapping it.
void matchPreset(Projection& p) {
    if (p.verticalFov.raw() == 12379) {
        assert(p.focalDistance == 30366 || p.focalDistance == 30367);
        p.focalDistance = 30367;
    }
    if (p.pitch.raw() == 1092) {
        assert(p.forwardY == 27395 || p.forwardY == 27394);
        p.forwardY = 27394;
        p.upZ = -p.forwardY;
    }
}

#if KL2_TERRAIN
// The raised-floor patrol crosses the 22.5 degree sprite boundary.
// Mirror the integer rotations of math/trig.gba.s for the native
// reference. At (-2496,-1032) libm gives 36857 and ARM gives 36874.
constexpr uint16_t armBearing(int x, int y) {
    int angle = 0;
    if (((x+y) ^ (x-y)) < 0) {
        const int old = x;
        x = y;
        y = -old;
        angle = 0x4000;
    }
    if (x < 0) {
        x = -x;
        y = -y;
        angle += 0x8000;
    }
    if (!y) return uint16_t(angle);
    constexpr int rotations[] = {8192,4836,2555,1297,651,326,163,81,41,20};
    for (int i = 0; i < 10; ++i) {
        const int sign = y < 0 ? -1 : 1;
        angle += sign * rotations[i];
        const int old = x;
        // The assembly omits the X update at refinement six.
        if (i != 6) x += sign * (y >> i);
        y -= sign * (old >> i);
    }
    return uint16_t(angle);
}
static_assert(armBearing(-2496,-1032) == 36874);
#endif

void paint() {
    assert(world.camera.z.raw() == route.z());
    const unsigned slot = serial++ & 1;
    auto& page = pages[slot];
    auto& frame = frames[slot];
    auto& lights = lighting[slot];
    auto& depth = depths[slot];
    const auto& last = pages[slot^1];
    route.beforeRender(last, last.words + last.wallWordCount);
    route.render(world, [&] {
#if KL2_TERRAIN
        // Compensate only the host's billboard angle during projection.
        auto& actor = world.actor(route.index + int(route.outgoing));
        const auto facing = actor.facing;
        const int z = world.camera.z.raw() - actor.z.raw();
        const int x = world.camera.x.raw() - actor.x.raw();
        actor.facing = Angle{uint16_t(facing.raw() + _cordic_atan2(z,x) - armBearing(z,x))};
#endif
        world.Render(frame, lights, depth, &page, &history[slot]);
#if KL2_TERRAIN
        actor.facing = facing;
#endif
    });
    assert(!world.diagnostics.rejectedHits && !world.diagnostics.compositionConflicts);
    assert(!world.spriteDiagnostics.droppedObjects);
    const bool composed = route.finish(world.camera, page, page.words + page.wallWordCount);
    assert(composed);
    if (!shop::ready()) {
        for (unsigned i = 0; i < 2; ++i) {
            if (KL2_CHAIN && i && shop::progress[0] < shop::complete) break;
            if (shop::needsGeometry(i)) {
                const bool ok = shop::buildGeometry(route.source(world.camera), i);
                assert(ok);
            }
            for (int n = 0; n < (KL2_CHAIN ? 32 : 12) && shop::progress[i] < shop::complete; ++n) shop::sample(i, shop::layers(i));
        }
    }
    buildLightingOutput(lights, palette);
    renderSoftwareFrame(frame, palette, page, pixels);
}
void write(const char* path) {
    auto f = std::fopen(path, "wb");
    assert(f && std::fwrite(pixels, sizeof pixels, 1, f) == 1);
    std::fclose(f);
}
}

int main() {
#if KL2_CHAIN
    using namespace shop;
    initialize();
    for (int pass = 0; pass < 6; ++pass) {
        const bool wide = pass >= 4 || (pass & 1), fresh = pass == 2 || pass == 3;
        const int lift = pass == 4 ? -1 : pass == 5 ? 1 : 0;
        route.wide = wide;
        route.reset(world);
        if (fresh) {
            // Offline control. Build the endpoints for the requested eye
            // and lens, bypassing the overscan and pose compensation.
            matchPreset(world.camera.projection);
            route.reference = world.camera;
            route.target(world);
        }
        for (int n = 0; n <= 2*end; ++n) {
            const int pos = n <= end ? n : 2*end-n;
            // Reach opposite limits on the approach, cross through
            // spawn height at 45 degrees in the second bend and retrace.
            const int mid = pos - elbows[1].start;
            int level = 8 - mid;
            if (level > 6) level = 6;
            if (level < -6) level = -6;
            if (level > pos) level = pos;
            const int height = lift * level * 64;
            const int delta = height - (world.camera.y.raw() - route.reference.y.raw());
            if (n) route.advance(world,n <= end ? 1 : -1,0,0,false,false,delta/64);
            assert(world.camera.y.raw() == route.reference.y.raw() + height);
            assert(route.position == pos);
            int k = 0;
            while (k+1<count && pos >= (n<=end ? elbows[k].stop()+2 : elbows[k+1].start-1)) ++k;
            assert(route.index == k && route.left == (k==1));
            assert(route.outgoing == (route.turning() ? ((pos-elbows[k].start)&1) ^ (n<=end)
                                                       : pos >= elbows[k].stop()));
            for (int i = 0; i < 4; ++i) {
                const auto& guard = world.actor(i);
                assert(guard.active && guard.sector == i && guard.velocityX.raw());
            }
            matchPreset(world.camera.projection);
            paint();
            assert(world.diagnostics.currentSector == k+route.outgoing);
            if (route.turning()) {
                char name[48];
                const char* prefix = lift ? (lift < 0 ? "low" : "high") : fresh ? "fresh" : "chain";
                std::snprintf(name,sizeof name,"%s%s%02d.rgba",prefix,wide ? "wide" : "",n+2);
                write(name);
            }
        }
    }
    checkPrediction();
    checkPassHandoff();
    std::printf("%d native frames, round trips and partial prediction recovery OK\n",serial);
#else
    checkDepths();
    checkTrack();
    shop::initialize();
    for (int n = 0; n < (KL2_SINGLE ? 4 : 2); ++n) {
        route.wide = n & 1;
        const bool left = n >= 2;
        route.reset(world);
        for (int i = 0; i <= shop::end; ++i) {
            if (i) route.advance(world, 1, 0, 0, false, left && i == shop::entryStep+1);
            if (route.turning()) assert(route.left == left);
            assert(route.position == i);
            assert(world.actor(0).active);
            assert(world.actor(0).active == world.actor(1).active);
            matchPreset(world.camera.projection);
            paint();
            char name[64];
            std::snprintf(name, sizeof name, "%s%s%02d.rgba", left ? "left-" : "", route.wide ? "wide" : "step", i);
            write(name);
        }
        for (int i = shop::end; i >= 0; --i) {
            route.advance(world, -1);
            if (route.turning()) assert(route.left == left);
            assert(route.position == (i ? i-1 : 0));
            paint();
            if (route.turn().step == 8) {
                for (int j = 0; j < 4; ++j) { route.advance(world,0); paint(); }
            }
        }
    }
    for (int i = 0; i < shop::entryStep+4; ++i) { route.advance(world,1); paint(); }
    route.reset(world);
    paint();
    assert(route.position == 0 && world.camera.z.raw() == shop::sourceZ(0,false));
    // Replacing a partially prepared pose drops all sampled rows, even
    // when the next change cancels out the first change.
    route.advance(world, 0, -1);
    assert(!shop::ready());
    paint();
    assert(shop::progress[0] == 13 && shop::progress[1] == 13);
    route.advance(world, 0, 1);
    assert(!shop::progress[0] && !shop::progress[1]);
    for (int i = 0; i < shop::entryStep; ++i) { route.advance(world,1); paint(); }
    assert(shop::ready());
    route.advance(world, 1, 0, -1);
    assert(!shop::ready() && route.position == shop::entryStep);
    const auto x = world.actor(0).x;
    for (int i = 0; i < 10; ++i) {
        assert(route.position == shop::entryStep);
        paint();
        route.advance(world, 1);
    }
    assert(route.position == shop::entryStep+1 && world.actor(0).x != x);
    paint();
    std::printf("%d native views, both lenses, holds, reset and pose replacement OK\n",serial);
#endif
}
