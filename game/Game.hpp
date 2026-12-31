#pragma once

#include <cstdint>

#include "system/System.hpp"
#include "World.hpp"
#ifdef SHOP_GAME
#include "shop/Encounter.hpp"
#endif

#include "render/Buffers.hpp"

class Game {
    TicClock clock_;
    Input input_;
    event::Queue events_;

    uint8_t pendingPaletteIndex_{};
    bool paletteDisplayReady_{};
    GeometryReuse geometry_[2]{};
    void updatePalette(const LightingFrame& lighting);
public:
    World world;
#ifdef SHOP_GAME
    shop::Session session{};
#endif
    Game();
    // Alternate game loops consume the same publication clock.
    bool consumeTic() { return clock_.consume(); }
    unsigned heldKeys() const { return input_.held(); }
    void Simulate();
    IWRAM_CODE void Render();
    void FlipAffineBuffer();
};
