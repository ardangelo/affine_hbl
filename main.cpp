#include "system/Optimize.hpp"
#include <cstdint>
#include <new>

#include "game/Game.hpp"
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
    for (;;) {
#if defined(RENDER_BENCHMARK) && defined(SYS_GBA)
        const auto start = sys.timer2Data.read();
#endif
        game.Simulate();
        game.Render();
#if defined(RENDER_BENCHMARK) && defined(SYS_GBA)
        frameCost[0] = sys.timer2Data.read() - start;
        ++frameCost[1];
#endif
        game.FlipAffineBuffer();
    }
}
