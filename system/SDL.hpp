#pragma once

#include <array>
#include <chrono>
#include <cstdint>

#include <SDL.h>

#include "event.hpp"

struct RenderFrame;
struct PaletteFrame;
struct EffectFrame;

class SDL {
    SDL_Window* window_{};
    SDL_Renderer* renderer_{};
    SDL_Texture* texture_{};
    std::array<uint32_t, 240 * 160> pixels_{};
    std::chrono::steady_clock::time_point timerEpoch_;
public:
    static inline constexpr int screenWidth = 240;
    static inline constexpr int screenHeight = 160;

    SDL();
    ~SDL();
    void VBlankIntrWait();
    void PumpEvents(event::Queue& queue);
    uint16_t Timer3Count() const;
    void PublishFrame(const RenderFrame& frame, const PaletteFrame& palette,
                      const EffectFrame& effects);
};
