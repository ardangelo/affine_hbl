#pragma once

#include <cstdint>

#include "system/System.hpp"
#include "World.hpp"

namespace frames {
extern RenderFrame buffers[2];
extern LightingFrame lightingBuffers[2];
extern ObjFrame objBuffers[2];
extern MapDepthFrame depthBuffers[2];
extern LightingFrame paletteLightingBuffers[2];
extern uint8_t paletteLightingReadyMask;
extern PaletteFrame paletteBuffers[2];
extern EffectFrame effectBuffers[2];
extern uint8_t buildIndex;
extern uint8_t displayIndex;
extern uint8_t paletteDisplayIndex;
}
inline void swapFrameIndices(uint8_t& build, uint8_t& display) {
    const uint8_t previousDisplay = display;
    display = build;
    build = previousDisplay;
}
extern "C" RendererDiagnostics rendererDiagnostics;
extern "C" SpriteDiagnostics spriteDiagnostics;


namespace isr {
void install();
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

    uint8_t pendingPaletteIndex_{};
    bool paletteDisplayReady_{};
    uint32_t lastPublication_{};
    uint8_t elapsedRefreshes_ = 2;
    GeometryReuse geometry_[2]{};
public:
    World world;
    Game();
    uint32_t GetTime();
    void Simulate();
    IWRAM_CODE void Render();
#ifdef RENDER_BENCHMARK
    void FlipAffineBuffer();
#else
    IWRAM_CODE void FlipAffineBuffer();
#endif
};
