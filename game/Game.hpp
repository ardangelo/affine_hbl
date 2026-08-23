#pragma once

#include <cstdint>

#include "system/System.hpp"
#include "World.hpp"

namespace frames {
extern RenderFrame build;
extern RenderFrame published;
}
extern "C" RendererDiagnostics rendererDiagnostics;


namespace isr {
IWRAM_CODE void handler();
IWRAM_CODE void install();
#ifdef PROFILE_HBLANK
extern volatile uint16_t hblankMaxBodyCycles;
#endif
}

class TicTimer {
    uint32_t lastTics_{};
    uint16_t lastTimerCount_{};
public:
    TicTimer();
    uint32_t GetTime();
};

class Game {
    TicTimer ticTimer_;
    uint32_t lastTicSimulated_{};
    event::Queue events_;
    bool frameReady_{};
public:
    World world;
    Game();
    uint32_t GetTime();
    void Simulate();
    IWRAM_CODE void Render();
    IWRAM_CODE void FlipAffineBuffer();
};
