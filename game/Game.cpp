#include "system/Optimize.hpp"
#include "system/Video.hpp"
#include "Game.hpp"
#ifdef SHOP_GAME
#include "system/Hud.hpp"
#include "shop/Corner.hpp"
#endif

#ifndef SHOP_LONGPLAY
EWRAM_BSS RenderFrame frames::buffers[2]{};
#endif
// The flat room needs less resident code. Keep both lighting pages
// outside its now smaller recycled load image.
EWRAM_BSS LightingFrame frames::lightingBuffers[2]{};
#ifdef SYS_GBA
#if defined(SHOP_ELBOW) && defined(SHOP_GAME) && !defined(SHOP_LONGPLAY)
static_assert(sizeof(frames::Pages) == generated::assets::shopPageBytes);
#endif
EWRAM_DATA frames::Storage frames::storage{{}};
#else
frames::Storage frames::storage{};
#endif
EWRAM_BSS uint8_t frames::paletteLightingReadyMask = 0;
EWRAM_BSS uint8_t frames::buildIndex = 0;
EWRAM_DATA uint8_t frames::displayIndex = 1;
EWRAM_DATA uint8_t frames::paletteDisplayIndex = 1;
extern "C" {
EWRAM_BSS RendererDiagnostics rendererDiagnostics{};
EWRAM_BSS SpriteDiagnostics spriteDiagnostics{};
}

Game::Game() {
    video::initialize();
#ifdef SHOP_GAME
    hud::load();
    shop::prepareCorner();
    session.status.reset(world);
#endif
}

void Game::Simulate() {
    sys.PumpEvents(events_);
    while (!events_.empty()) input_.Respond(events_.pop());
    while (consumeTic()) {
#ifdef SHOP_GAME
        if (session.mode != shop::Inspect || input_.startPressed()) {
            session.input(world, input_.held(), input_.takePressed());
            continue;
        }
#endif
        world.Tick(input_.command());
    }
}
