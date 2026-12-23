#include "system/Optimize.hpp"
#include <cstdint>
#include <new>

#include "game/Game.hpp"
#include "math/trig.hpp"
#include "math/division.hpp"

Sys sys{};
EWRAM_BSS alignas(Game) static uint8_t gameStorage[sizeof(Game)];

int main() {
    Game& game = *new (gameStorage) Game;
#ifdef SELF_TEST
    runTrigSelfTest();
    runDivisionSelfTest();
#endif
#ifdef DIVISION_BENCHMARK
    runDivisionBenchmark();
#endif
    for (;;) {
        game.Simulate();
        game.Render();
        game.FlipAffineBuffer();
    }
}
