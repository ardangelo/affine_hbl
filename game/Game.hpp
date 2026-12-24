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
    // Alternate game loops consume the same publication clock.
    bool consumeTic() { return clock_.consume(); }
    void Simulate();
    IWRAM_CODE void Render();
    void FlipAffineBuffer();
};
