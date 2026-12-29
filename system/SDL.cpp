#include "SDL.hpp"

#include <cstdlib>
#include <thread>

#include "game/render/SoftwareRenderer.hpp"
#include "game/World.hpp"
#ifdef SHOP_GAME
#include "build/sdl/fire.hpp"
#include "game/shop/Encounter.hpp"
#endif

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
    : nextVBlank_(std::chrono::steady_clock::now() + std::chrono::nanoseconds(16666667)) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) return;
#ifdef SHOP_GAME
    // Audio is optional on machines with a display but no output device.
    if (SDL_InitSubSystem(SDL_INIT_AUDIO)==0) {
        SDL_AudioSpec spec{};
        spec.freq=fire::rate;
        spec.format=AUDIO_S16SYS;
        spec.channels=1;
        spec.samples=256;
        audio_=SDL_OpenAudioDevice(nullptr,0,&spec,nullptr,0);
        if (audio_) SDL_PauseAudioDevice(audio_,0);
    }
#endif
    window_ = SDL_CreateWindow("Last Copy", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               720, 480, SDL_WINDOW_RESIZABLE);
    if (!window_) return;
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer_) renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    if (renderer_) texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STREAMING, screenWidth, screenHeight);
}
SDL::~SDL() {
    if (audio_) SDL_CloseAudioDevice(audio_);
    if (texture_) SDL_DestroyTexture(texture_);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}
#ifdef SHOP_GAME
void SDL::weaponAudio(const shop::Session& session) {
    if (!audio_) return;
    const auto& s=session.viewed();
    if (session.mode!=shop::Running || s.ticks<tick_) SDL_ClearQueuedAudio(audio_);
    // Pause and resume can redraw the very same contact several times.
    if (s.ticks>tick_ && session.mode==shop::Running) {
        unsigned clip=s.shots>shots_ ? unsigned(s.weapon) : 0;
        if (const auto cue=shop::reloadCue(s.weapon,s.reload))
            clip=4*s.weapon+cue; // Four reports followed by four contacts per weapon.
        if (clip) {
            const unsigned start=fire::offset[clip];
            const unsigned length=fire::offset[clip+1]-start;
            SDL_ClearQueuedAudio(audio_);
            SDL_QueueAudio(audio_,fire::pcm+start,length*sizeof(int16_t));
        }
    }
    tick_=s.ticks;
    shots_=s.shots;
}
#endif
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
void SDL::PublishFrame(const RenderFrame& frame, const PaletteFrame& palette,
                       const ObjFrame& objects) {
    renderSoftwareFrame(frame, palette, objects, pixels_);
    if (!renderer_ || !texture_) return;
    SDL_UpdateTexture(texture_, nullptr, pixels_, screenWidth * sizeof(uint32_t));
    SDL_RenderClear(renderer_); SDL_RenderCopy(renderer_, texture_, nullptr, nullptr); SDL_RenderPresent(renderer_);
}
