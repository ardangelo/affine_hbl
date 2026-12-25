#include "game/Game.hpp"
#include "system/Optimize.hpp"
#include "system/Hud.hpp"
#include <new>

Sys sys{};
EWRAM_BSS alignas(Game) static uint8_t gameStorage[sizeof(Game)];
extern "C" {
EWRAM_BSS Status shiftStatus{};
#ifdef RENDER_BENCHMARK
// Timer 2 runs at CPU/64. Timers 0 and 1 belong to the renderer benchmark.
EWRAM_BSS volatile uint16_t shiftCost[3];
#endif
}

namespace {
hud::Mode shiftMode;
bool hideHud, handheld;

void simulate(Game& game) {
    using event::Key;
    using event::mask;
    auto& s = shiftStatus;
    while (game.consumeTic()) {
        const unsigned held = ~sys.keyInput.read() & 0x3ff;
        const unsigned pressed = held & ~sys.previousKeys;
        sys.previousKeys = held;
        if (pressed & mask(Key::Start)) {
            if (s.phase >= Won) {
                s.reset(game.world);
                hideHud = false;
            } else {
                shiftMode = shiftMode == hud::Running ? hud::Paused : hud::Running;
            }
            continue;
        }
        if (shiftMode != hud::Running) {
            if (pressed & mask(Key::Select)) handheld = !handheld;
            continue;
        }
        if (pressed & mask(Key::Select)) hideHud = !hideHud;
        unsigned keys = handheld ? HandCam : 0;
        if (held & mask(Key::Left)) keys |= Left;
        if (held & mask(Key::Right)) keys |= Right;
        if (held & mask(Key::Down)) keys |= Back;
        if (held & mask(Key::Up)) keys |= Push;
        if (held & mask(Key::L)) keys |= Sprint;
        if (held & mask(Key::R)) keys |= Aim;
        if (held & mask(Key::A)) keys |= Action;
        if (held & mask(Key::B)) keys |= Reload;
        s.advance(game.world, keys);
    }
}
}

int main() {
    Game& game = *new (gameStorage) Game;
    hud::load();
    shiftStatus.reset(game.world);
#ifdef RENDER_BENCHMARK
    sys.timer2Control.writeRaw(0x81);
#endif
    for (;;) {
#ifdef RENDER_BENCHMARK
        const auto begin = sys.timer2Data.read();
#endif
        simulate(game);
        game.Render();
#ifdef RENDER_BENCHMARK
        const auto rendered = sys.timer2Data.read();
#endif
        shiftStatus.project(game.world);
        hud::draw(frames::storage.live.objects[frames::buildIndex], shiftStatus, shiftMode,
                  !hideHud || shiftMode != hud::Running || shiftStatus.phase >= Won);
#ifdef RENDER_BENCHMARK
        const auto end = sys.timer2Data.read();
        shiftCost[0] = end - begin;
        shiftCost[1] = end - rendered;
        ++shiftCost[2];
#endif
        game.FlipAffineBuffer();
    }
}
