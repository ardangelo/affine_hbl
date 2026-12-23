#pragma once

#include <chrono>
#include <cstdint>

#include <SDL.h>

#include "event.hpp"

struct RenderFrame;
struct PaletteFrame;
struct EffectFrame;
struct ObjFrame;

class SDL {
    SDL_Window* window_{};
    SDL_Renderer* renderer_{};
    SDL_Texture* texture_{};
    uint32_t pixels_[240 * 160]{};
    std::chrono::steady_clock::time_point timerEpoch_;
    std::chrono::steady_clock::time_point nextVBlank_;
public:
    static inline constexpr int screenWidth = 240;
    static inline constexpr int screenHeight = 160;

    SDL();
    ~SDL();
    void VBlankIntrWait();
    void PumpEvents(event::Queue& queue);
    uint16_t Timer3Count() const;
    void PublishFrame(const RenderFrame& frame, const PaletteFrame& palette,
                      const EffectFrame& effects, const ObjFrame& objects);
};
