#include "game/Game.hpp"
#include "system/Optimize.hpp"
#include "Route.hpp"
#ifdef KL2_HANDICAM
#include "Handicam.hpp"
#endif
#include <new>

Sys sys{};
EWRAM_BSS alignas(Game) static uint8_t gameStorage[sizeof(Game)];
extern "C" {
EWRAM_BSS alignas(shop::Route) static uint8_t routeStorage[sizeof(shop::Route)];
EWRAM_BSS volatile unsigned shopFailures;
EWRAM_BSS volatile uint16_t shopCost[2][KL2_CHAIN ? 14 : 10];
}

namespace {
// Timer 2 runs at CPU/64. Leave room for the last row, publication and
// interrupts within the 561,792-cycle pair. Measure the worst individual
// phase and row costs again for each new set of sectors.
#ifdef TURN_STAGED
// Graph endpoints share the same scratch page for sectors, walls and
// the portal image. Reserve the cost of the most expensive remaining row.
constexpr unsigned rowDeadline = KL2_ROW_BUDGET/64;
constexpr unsigned predictionDeadline = 306000/64;
#elif defined(KL2_LONG_ROUTE)
// The graph profiles have longer straights and more expensive endpoint work.
constexpr unsigned rowDeadline = 457000/64;
constexpr unsigned predictionDeadline = 292000/64;
#else
constexpr unsigned rowDeadline = (KL2_CHAIN ? 485000 : 523000)/64;
// Measured admission point for one neighbour raster on the turn routes.
constexpr unsigned predictionDeadline = 313000/64;
#endif
constexpr unsigned geometryDeadline[] = {280000/64, 320000/64};

unsigned elapsed(uint16_t start) {
    return uint16_t(sys.timer2Data.read() - start);
}

void paint(Game& game, shop::Route& shopRoute, uint16_t start) {
    using namespace shop;
    const bool prepared = ready();
    const auto& c = game.world.camera;
#ifndef TURN_CROWD
    if constexpr (KL2_CHAIN) {
        // Run one indivisible job with the geometry overlay still loaded
        // for the live view. A shared scratch page holds one job at a time.
        const unsigned side = progress[0] == complete;
        if (!prepared && (!KL2_TERRAIN || shopRoute.position != 0) && needsGeometry(side) &&
            !buildGeometry(shopRoute.source(c),side)) ++shopFailures;
    } else {
        const bool preset = c.x.raw() == (shopRoute.wide ? 128 : 0) &&
                            c.projection.pitch.raw() == (shopRoute.wide ? 1092 : 0);
        if (!prepared && preset && shopRoute.position <= 2 && !progress[1]) {
            const unsigned side = progress[0] ? 1 : 0;
            if (!buildGeometry(c, side)) ++shopFailures;
        }
    }
#endif
    auto& live = frames::storage.live;
#ifdef TURN_CROWD
    game.world.spritePlan.workBudget = prepared ? 16 : 8;
#endif
    shopRoute.beforeRender(live.objects[frames::displayIndex], live.fragments);
    shopRoute.render(game.world, [&] { game.Render(); });
    const auto rendered = elapsed(start);
    if (!shopRoute.finish(c, live.objects[frames::buildIndex], live.fragments)) ++shopFailures;
    if (!prepared) {
        // Only the single-elbow profiles can borrow live layers. The
        // chain's two source images always use the reference lens.
        const unsigned current = !KL2_CHAIN && shopRoute.atEndpoint() ? unsigned(shopRoute.outgoing) : 2;
        if constexpr (!KL2_CHAIN) {
            for (unsigned i = 0; i < 2; ++i)
                if (i != current && needsGeometry(i) && elapsed(start) < geometryDeadline[i] &&
                    !buildGeometry(c,i)) ++shopFailures;
        }
#if KL2_TERRAIN
        // A reset from another room can evict the starting pair. The
        // first two spawn frames need both live geometry pages rebuilt.
        // Admit the private job only once a cheap live page is available.
        if (!shopRoute.position && rendered < 200000/64) {
            const unsigned side = progress[0] == complete;
            if (needsGeometry(side) && !buildGeometry(shopRoute.reference,side)) ++shopFailures;
        }
#endif
#ifdef TURN_CROWD
        // The cost of an uncapped foreground can change rapidly. Admit
        // the next cold phase only after measuring the actual live view.
        if (shopRoute.position && elapsed(start) < 380000/64) {
            const unsigned side = progress[0] == complete;
            if (needsGeometry(side) && !buildGeometry(shopRoute.reference,side)) ++shopFailures;
        }
        if (elapsed(start) < rowDeadline) beginSampling();
#else
        if constexpr (KL2_CHAIN) beginSampling();
#endif
        const auto slot = frames::buildIndex;
        for (unsigned i = 0; i < 2; ++i) {
            if (KL2_CHAIN && i && progress[0]<complete) break;
            if (i != current && needsGeometry(i)) continue;
            const auto src = i == current
                ? Layers{frames::buffers[slot], frames::lightingBuffers[slot], live.objects[slot]}
                : layers(i);
            while (progress[i] < complete && elapsed(start) < rowDeadline)
                sample(i, src);
        }
    }
#if KL2_CHAIN
    if (shopRoute.redirect) cancelPrediction();
    if (shopRoute.turning() && !shopRoute.entering) {
        const int next = shopRoute.index + (shopRoute.backwards ? -1 : 1);
        if (unsigned(next)<count && !predicting() && elapsed(start)<predictionDeadline &&
            !predict(shopRoute.reference,elbows[next])) ++shopFailures;
    }
    // Keep sampling an in-flight neighbour on the exit and first
    // straight tic. The active pair still owns the projection surfaces.
    if (prepared && predicting() && elapsed(start)<rowDeadline) {
        beginSampling();
        while (predicting() && elapsed(start)<rowDeadline) predictRow();
    }
#endif
    // Keep telemetry paired with the published page for the mGBA replay.
    auto& cost = shopCost[frames::buildIndex];
    cost[0] = rendered;
    if constexpr (!KL2_CHAIN) cost[1] = elapsed(start) - rendered;
    cost[2] = c.x.raw() + 128;
    cost[3] = c.projection.pitch.raw() + 1092;
    cost[4] = progress[0];
    cost[5] = progress[1];
    cost[6] = shopRoute.position;
#if KL2_CHAIN
    cost[7] = activeBuilds;
    cost[13] = c.y.raw() - shopRoute.reference.y.raw() + shop::Route::liftLimit;
#else
    cost[7] = shopRoute.primed;
#endif
    cost[8] = shopRoute.wide;
#ifdef TURN_STAGED
    // Scale fixtures use these slots for sprite admission instead of
    // the four-shop-patrol coordinates.
    cost[9] = game.world.spriteDiagnostics.droppedObjects;
    cost[10] = game.world.spriteDiagnostics.admittedObjects;
#ifdef TURN_CROWD
    cost[11] = game.world.crowd.admitted;
    cost[12] = game.world.crowd.denied;
#else
    cost[11] = game.world.spriteDiagnostics.maskedObjects;
    cost[12] = game.world.spriteDiagnostics.fragmentBytes;
#endif
#else
    for (int i = 0; i < (KL2_CHAIN ? 4 : 1); ++i)
        cost[9+i] = game.world.actor(i).x.raw();
#endif
    if constexpr (KL2_CHAIN) cost[1] = elapsed(start) - rendered;
}
}

int main() {
    auto& game = *new (gameStorage) Game;
    auto& shopRoute = *new (routeStorage) shop::Route{};
    shop::initialize();
    sys.timer2Control.writeRaw(0x81);
    shopRoute.reset(game.world);
#if KL2_TERRAIN
    // The stair approach competes with cold raster work. Prepare only
    // the first pair during load, before the first timed publication.
    for (unsigned side = 0; side < 2; ++side) {
#ifdef TURN_STAGED
        while (shop::needsGeometry(side)) {
            if (!shop::buildGeometry(shopRoute.reference,side)) {
                ++shopFailures;
                break;
            }
        }
#else
        if (!shop::buildGeometry(shopRoute.reference,side)) ++shopFailures;
#endif
        shop::beginSampling();
        const auto layers = shop::layers(side);
        while (shop::progress[side] < shop::complete) shop::sample(side, layers);
    }
#endif
#ifdef KL2_HANDICAM
    shop::Handicam handheld{};
#endif
    unsigned previous = 0;
    for (;;) {
        const auto start = sys.timer2Data.read();
#ifdef KL2_HANDICAM
        const int before = shopRoute.position;
#endif
        bool moved = false;
        while (game.consumeTic()) {
            using event::Key;
            using event::mask;
            const unsigned held = ~sys.keyInput.read() & 0x3ff;
            const auto axis = [held](Key positive, Key negative) {
                return int(bool(held & mask(positive))) - int(bool(held & mask(negative)));
            };
            const bool adjust = held & mask(Key::A);
            const bool select = held & ~previous & mask(Key::Select);
            int forward = bool(held & (mask(Key::Up) | mask(Key::Right)));
            int back = bool(held & (mask(Key::Down) | mask(Key::Left)));
            const int horizontal = axis(Key::Right, Key::Left);
            const int vertical = axis(Key::Up, Key::Down);
            if (held & mask(Key::Start)) shopRoute.reset(game.world);
            else if (moved || (KL2_TERRAIN && !shopRoute.position && !shop::ready()))
                game.world.Tick();
            else if constexpr (KL2_CHAIN) {
                // Left/right controls pitch while walking, B changes it
                // to a lateral shift. A retains stationary adjustments.
                const bool strafe = held & mask(Key::B);
                shopRoute.advance(game.world, adjust ? 0 : vertical,
                                  adjust || strafe ? horizontal : 0,
                                  adjust ? vertical : strafe ? 0 : horizontal, select, false,
                                  axis(Key::R, Key::L));
            } else shopRoute.advance(game.world, adjust ? 0 : forward - back,
                                   adjust ? axis(Key::Right, Key::Left) : 0,
                                   adjust ? axis(Key::Up, Key::Down) : 0, select, held & mask(Key::B));
            previous = held;
            moved = true;
        }
#ifdef KL2_HANDICAM
        const Camera base = game.world.camera;
        if (previous & event::mask(event::Key::Start)) handheld = {};
        else if (moved)
            game.world.camera = handheld.resolve(shopRoute, base, shopRoute.position-before,
                                                 previous & event::mask(event::Key::B));
#endif
        paint(game, shopRoute, start);
#ifdef KL2_HANDICAM
        game.world.camera = base;
#endif
        game.FlipAffineBuffer();
    }
}
