#include "Game.hpp"

#include "game/generated/demo_assets.gen.hpp"

EWRAM_DATA RenderFrame frames::buffers[2]{};
EWRAM_DATA LightingFrame frames::lightingBuffers[2]{};
EWRAM_DATA ObjFrame frames::objBuffers[2]{};
EWRAM_DATA MapDepthFrame frames::depthBuffers[2]{};
EWRAM_DATA LightingFrame frames::paletteLightingBuffers[2]{};
EWRAM_DATA uint8_t frames::paletteLightingReadyMask = 0;
EWRAM_DATA PaletteFrame frames::paletteBuffers[2]{};
EWRAM_DATA EffectFrame frames::effectBuffers[2]{};
EWRAM_DATA uint8_t frames::buildIndex = 0;
EWRAM_DATA uint8_t frames::displayIndex = 1;
EWRAM_DATA uint8_t frames::paletteDisplayIndex = 1;
extern "C" {
EWRAM_DATA RendererDiagnostics rendererDiagnostics{};
EWRAM_DATA SpriteDiagnostics spriteDiagnostics{};
}

TicTimer::TicTimer() {
#ifdef SYS_GBA
    sys.timer2Data.writeRaw(uint16_t(-546));
    sys.timer2Control.writeRaw(0x0083);
    sys.timer3Data.writeRaw(0);
    sys.timer3Control.writeRaw(0x0084);
    lastTimerCount_ = sys.timer3Data.read();
#else
    lastTimerCount_ = sys.Timer3Count();
#endif
}

Game::Game()
    : ticTimer_{}, lastTicSimulated_{0}, events_{}, pendingPaletteIndex_(0),
      paletteDisplayReady_(false), world{} {
#ifdef SYS_GBA
    sys.irqMaster.writeRaw(0);
    sys.dispControl.writeRaw(tonc::DCNT_MODE2 | tonc::DCNT_BG2 | tonc::DCNT_BG3 |
                             tonc::DCNT_WIN0 | tonc::DCNT_WIN1);
    sys.bg2Control.writeRaw(tonc::BG_AFF_128x128 | tonc::BG_CBB0 |
                            tonc::BG_SBB8 | tonc::BG_8BPP | 1u);
    sys.bg3Control.writeRaw(tonc::BG_AFF_128x128 | tonc::BG_CBB0 |
                            tonc::BG_SBB8 | tonc::BG_8BPP | 2u);
    sys.bg2Pb.writeRaw(0); sys.bg2Pc.writeRaw(0); sys.bg2Pd.writeRaw(0);
    sys.bg3Pb.writeRaw(0); sys.bg3Pc.writeRaw(0); sys.bg3Pd.writeRaw(0);
    sys.winOut.writeRaw(0x0010);
    sys.win0V.writeRaw(0x00a0);
    sys.win1V.writeRaw(0x00a0);
    sys.blendControl.writeRaw(0);
    sys.blendAlpha.writeRaw(0);
    sys.blendY.writeRaw(0);
    for (uint16_t i = 0; i < 256; ++i) GBA::palette()[i] = generated::assets::palette[i];
    // Palette index zero still punches through each BG. This is the
    // backdrop seen only when no layer or OBJ covers a pixel.
    GBA::palette()[0] = WallShadowColor;
    static_assert(sizeof(generated::assets::tiles) % 2 == 0);
    for (uint16_t i = 0; i < sizeof(generated::assets::tiles); i += 2)
        GBA::charBase0()[i / 2] = uint16_t(generated::assets::tiles[i] |
                                           uint16_t(generated::assets::tiles[i + 1]) << 8);
    static_assert(sizeof(generated::assets::tilemap) % 2 == 0);
    for (uint16_t i = 0; i < sizeof(generated::assets::tilemap); i += 2)
        GBA::screenBase8()[i / 2] = uint16_t(generated::assets::tilemap[i] |
                                             uint16_t(generated::assets::tilemap[i + 1]) << 8);
    for (uint16_t i = 0; i < 256; ++i)
        GBA::objPalette()[i] = generated::assets::objPalette[i];
    for (uint16_t i = 0;
         i < sizeof(generated::assets::objTiles) / sizeof(uint16_t); ++i)
        GBA::objVram()[i] = generated::assets::objTiles[i];
    for (uint16_t entry = 0; entry < MaxObjEntries; ++entry) {
        GBA::oam()[entry * 4] = 0x0200;
        GBA::oam()[entry * 4 + 1] = 0;
        GBA::oam()[entry * 4 + 2] = 0;
        GBA::oam()[entry * 4 + 3] = 0;
    }
    sys.dispControl.writeRaw(tonc::DCNT_MODE2 | tonc::DCNT_OBJ_1D |
                             tonc::DCNT_BG2 | tonc::DCNT_BG3 | tonc::DCNT_OBJ |
                             tonc::DCNT_WIN0 | tonc::DCNT_WIN1);
    isr::install();
#endif
    lastTicSimulated_ = GetTime();
}

uint32_t Game::GetTime() { return ticTimer_.GetTime(); }

void Game::Simulate() {
    sys.PumpEvents(events_);
    while (!events_.empty()) world.Respond(events_.pop());
    const uint32_t now = GetTime();
    if (!world.MoveCamera(World::CameraStep::Refresh)) lastTicSimulated_ = now;
    while (lastTicSimulated_ != now) {
        world.TickObjects();
        ++lastTicSimulated_;
    }
    world.BuildSprites(frames::objBuffers[frames::buildIndex]);
    spriteDiagnostics = world.spriteDiagnostics;
}
