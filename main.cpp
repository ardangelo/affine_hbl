#include <cstdint>
#include <new>

#include "game/Game.hpp"
#include "math/trig.hpp"

Sys sys{};
EWRAM_DATA alignas(Game) static uint8_t gameStorage[sizeof(Game)];

int main() {
    Game& game = *new (gameStorage) Game;
#ifdef SELF_TEST
    runTrigSelfTest();
#endif
    for (;;) {
        game.Simulate();
        game.Render();
        game.FlipAffineBuffer();
    }
}
