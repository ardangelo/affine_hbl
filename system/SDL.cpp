#include "SDL.hpp"

#include <cstdlib>
#include <thread>

#include "game/SoftwareRenderer.hpp"
#include "game/World.hpp"

namespace {
bool translate(SDL_Scancode code, event::Key& key) {
    switch (code) {
    case SDL_SCANCODE_Z: key = event::Key::A; return true;
    case SDL_SCANCODE_X: key = event::Key::B; return true;
    case SDL_SCANCODE_BACKSPACE: key = event::Key::Select; return true;
    case SDL_SCANCODE_RETURN: key = event::Key::Start; return true;
    case SDL_SCANCODE_RIGHT: key = event::Key::Right; return true;
    case SDL_SCANCODE_LEFT: key = event::Key::Left; return true;
    case SDL_SCANCODE_UP: key = event::Key::Up; return true;
    case SDL_SCANCODE_DOWN: key = event::Key::Down; return true;
    case SDL_SCANCODE_S: key = event::Key::R; return true;
    case SDL_SCANCODE_A: key = event::Key::L; return true;
    default: return false;
    }
}
}

SDL::SDL()
    : timerEpoch_(std::chrono::steady_clock::now()),
      nextVBlank_(timerEpoch_ + std::chrono::nanoseconds(16666667)) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) return;
    window_ = SDL_CreateWindow("Affine BSP", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               720, 480, SDL_WINDOW_RESIZABLE);
    if (!window_) return;
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer_) renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    if (renderer_) texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA8888,
        SDL_TEXTUREACCESS_STREAMING, screenWidth, screenHeight);
}
SDL::~SDL() {
    if (texture_) SDL_DestroyTexture(texture_);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}
void SDL::VBlankIntrWait() {
    std::this_thread::sleep_until(nextVBlank_);
    nextVBlank_ += std::chrono::nanoseconds(16666667);
}
void SDL::PumpEvents(event::Queue& queue) {
    SDL_Event raw{};
    while (SDL_PollEvent(&raw)) {
        if (raw.type == SDL_QUIT) std::exit(0);
        if ((raw.type != SDL_KEYDOWN && raw.type != SDL_KEYUP) || raw.key.repeat) continue;
        event::Key key{};
        if (translate(raw.key.keysym.scancode, key))
            queue.push({raw.type == SDL_KEYDOWN ? event::EventType::KeyDown : event::EventType::KeyUp, key});
    }
}
uint16_t SDL::Timer3Count() const {
    const auto elapsed = std::chrono::steady_clock::now() - timerEpoch_;
    return uint16_t(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() * 30 / 1000);
}
void SDL::PublishFrame(const RenderFrame& frame, const PaletteFrame& palette,
                       const EffectFrame& effects, const ObjFrame& objects) {
    renderSoftwareFrame(frame, palette, effects, objects, pixels_);
    if (!renderer_ || !texture_) return;
    SDL_UpdateTexture(texture_, nullptr, pixels_, screenWidth * sizeof(uint32_t));
    SDL_RenderClear(renderer_); SDL_RenderCopy(renderer_, texture_, nullptr, nullptr); SDL_RenderPresent(renderer_);
}
