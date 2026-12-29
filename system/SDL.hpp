#pragma once

#include <chrono>
#include <cstdint>

#include <SDL.h>

#include "event.hpp"

struct RenderFrame;
struct PaletteFrame;
struct ObjFrame;
namespace shop { struct Session; }

class SDL {
    SDL_Window* window_{};
    SDL_AudioDeviceID audio_{};
    int shots_{}, tick_{};
    SDL_Renderer* renderer_{};
    SDL_Texture* texture_{};
    uint32_t pixels_[240 * 160]{};
    std::chrono::steady_clock::time_point nextVBlank_;
public:
    static inline constexpr int screenWidth = 240;
    static inline constexpr int screenHeight = 160;

    SDL();
    ~SDL();
    void VBlankIntrWait();
    void weaponAudio(const shop::Session& session);
    void PumpEvents(event::Queue& queue);
    void PublishFrame(const RenderFrame& frame, const PaletteFrame& palette,
                      const ObjFrame& objects);
};
