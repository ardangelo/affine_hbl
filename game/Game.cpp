#include "system/Optimize.hpp"
#include "system/Video.hpp"
#include "Game.hpp"

EWRAM_BSS RenderFrame frames::buffers[2]{};
EWRAM_BSS LightingFrame frames::lightingBuffers[2]{};
EWRAM_BSS ObjFrame frames::objBuffers[2]{};
EWRAM_BSS MapDepthFrame frames::depthBuffers[2]{};
EWRAM_BSS LightingFrame frames::paletteLightingBuffers[2]{};
EWRAM_BSS uint8_t frames::paletteLightingReadyMask = 0;
EWRAM_BSS PaletteFrame frames::paletteBuffers[2]{};
EWRAM_BSS EffectFrame frames::effectBuffers[2]{};
EWRAM_BSS uint8_t frames::buildIndex = 0;
EWRAM_DATA uint8_t frames::displayIndex = 1;
EWRAM_DATA uint8_t frames::paletteDisplayIndex = 1;
extern "C" {
EWRAM_BSS RendererDiagnostics rendererDiagnostics{};
EWRAM_BSS SpriteDiagnostics spriteDiagnostics{};
}

Game::Game() { video::initialize(); }

void Game::Simulate() {
    sys.PumpEvents(events_);
    while (!events_.empty()) input_.Respond(events_.pop());
    while (clock_.consume()) world.Tick(input_.command());
}
