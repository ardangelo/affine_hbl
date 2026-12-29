#include "system/Optimize.hpp"
#include <cstdint>
#include <new>

#include "game/Game.hpp"
#ifdef SHOP_AUDIO
#include "game/audio/Listener.hpp"
#endif
#include "math/trig.hpp"
#include "math/division.hpp"

Sys sys{};
EWRAM_BSS alignas(Game) static uint8_t gameStorage[sizeof(Game)];

#if defined(RENDER_BENCHMARK) && defined(SYS_GBA)
extern "C" {
EWRAM_BSS volatile uint16_t frameCost[2];
}
#endif

int main() {
#ifdef SHOP_CARTRIDGE
    // Enable Game Pak prefetch with WS0 at 3/1 wait cycles.
    sys.waitControl.writeRaw(0x4014);
#endif
    Game& game = *new (gameStorage) Game;
#ifdef SELF_TEST
    runTrigSelfTest();
    runDivisionSelfTest();
#endif
#ifdef DIVISION_BENCHMARK
    runDivisionBenchmark();
#endif
#if defined(RENDER_BENCHMARK) && defined(SYS_GBA)
    sys.timer2Control.writeRaw(0x81);
#endif
#if defined(AUDIO_HOLDOUT) && defined(SYS_GBA)
    static_assert(AUDIO_HOLDOUT > 0 && AUDIO_HOLDOUT < 32768);
    sys.timer3Control.writeRaw(0x80);
#endif
    for (;;) {
#if defined(RENDER_BENCHMARK) && defined(SYS_GBA)
        const auto start = sys.timer2Data.read();
#endif
        game.Simulate();
        game.Render();
#ifdef SHOP_AUDIO
        audio::listen(game.session.view(game.world), game.session, game.heldKeys());
#elif defined(SYS_SDL) && defined(SHOP_GAME)
        sys.weaponAudio(game.session);
#endif
#if defined(RENDER_BENCHMARK) && defined(SYS_GBA)
        frameCost[0] = sys.timer2Data.read() - start;
        ++frameCost[1];
#endif
#if defined(AUDIO_HOLDOUT) && defined(SYS_GBA)
        // Charge each build before the publication deadline, with video IRQs live.
        const auto before = sys.timer3Data.read();
        while (uint16_t(sys.timer3Data.read() - before) < AUDIO_HOLDOUT) {}
#endif
        game.FlipAffineBuffer();
    }
}
