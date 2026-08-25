#include "SDL.hpp"

#include <cstdlib>

#include "game/World.hpp"
#include "game/generated/demo_assets.gen.hpp"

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
uint8_t sample(const AffineLayerLine& affine, int screenX) {
    const int32_t u = affine.X + int32_t(affine.PA) * screenX;
    const int32_t v = affine.Y;
    const int x = u >> 8, y = v >> 8;
    if (x < 0 || x >= 1024 || y < 0 || y >= 1024) return 0;
    const uint8_t tile = generated::assets::tilemap[(y >> 3) * 128 + (x >> 3)];
    return generated::assets::tiles[tile * 64 + (y & 7) * 8 + (x & 7)];
}
uint32_t rgba(uint16_t color) {
    return 0xff000000u | ((color >> 10) & 31u) * 255u / 31u << 16 |
           ((color >> 5) & 31u) * 255u / 31u << 8 | (color & 31u) * 255u / 31u;
}
}

SDL::SDL() : timerEpoch_(std::chrono::steady_clock::now()) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) return;
    window_ = SDL_CreateWindow("Affine BSP", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               720, 480, SDL_WINDOW_RESIZABLE);
    if (!window_) return;
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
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
void SDL::VBlankIntrWait() { SDL_Delay(1); }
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
                       const EffectFrame& effects) {
    for (int y = 0; y < screenHeight; ++y) {
        const auto back = renderLayer(frame, uint16_t(y), 1);
        const auto front = renderLayer(frame, uint16_t(y), 0);
        const uint8_t flags = frame.flags[y];
        const auto& paletteLine = palette.rows[y];
        for (int x = 0; x < screenWidth; ++x) {
            uint8_t index = 0;
            uint8_t sampledLayer = 0xff;
            if ((flags & 1u) && x >= front.left && x < front.right) {
                index = sample(front, x);
                if (index != 0) sampledLayer = 0;
            }
            if (index == 0 && (flags & 2u) && x >= back.left && x < back.right) {
                index = sample(back, x);
                if (index != 0) sampledLayer = 1;
            }
            uint16_t color = paletteColor(paletteLine, index);
            if (sampledLayer < 2)
                color = applyLightingEffect(color, sampledLayer, effects.rows[y]);
            pixels_[y * screenWidth + x] = rgba(color);
        }
    }
    if (!renderer_ || !texture_) return;
    SDL_UpdateTexture(texture_, nullptr, pixels_.data(), screenWidth * sizeof(uint32_t));
    SDL_RenderClear(renderer_); SDL_RenderCopy(renderer_, texture_, nullptr, nullptr); SDL_RenderPresent(renderer_);
}
