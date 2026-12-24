#pragma once

#include <cstdint>

#include "system/System.hpp"
#include "World.hpp"

#include "render/Buffers.hpp"

class Game {
    TicClock clock_;
    Input input_;
    event::Queue events_;

    uint8_t pendingPaletteIndex_{};
    bool paletteDisplayReady_{};
    GeometryReuse geometry_[2]{};
public:
    World world;
    Game();
    void Simulate();
    IWRAM_CODE void Render();
#ifdef RENDER_BENCHMARK
    void FlipAffineBuffer();
#else
    IWRAM_CODE void FlipAffineBuffer();
#endif
};
