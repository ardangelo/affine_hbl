#include "system/Optimize.hpp"
#include "Game.hpp"
#include "TileStream.hpp"
#include "VistaPalette.hpp"

#include "game/generated/demo_assets.gen.hpp"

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
    static_assert(generated::assets::affineMapSize == 64);
    constexpr auto mapSize = tonc::BG_AFF_64x64;
    sys.bg2Control.writeRaw(mapSize | tonc::BG_CBB0 |
                            tonc::BG_SBB30 | tonc::BG_8BPP | 1u);
    sys.bg3Control.writeRaw(mapSize | tonc::BG_CBB0 |
                            tonc::BG_SBB30 | tonc::BG_8BPP | 2u);
    sys.bg2Pb.writeRaw(0); sys.bg2Pc.writeRaw(0); sys.bg2Pd.writeRaw(0);
    sys.bg3Pb.writeRaw(0); sys.bg3Pc.writeRaw(0); sys.bg3Pd.writeRaw(0);
    sys.winOut.writeRaw(0x0010);
    sys.win0V.writeRaw(0x00a0);
    sys.win1V.writeRaw(0x00a0);
    sys.blendControl.writeRaw(0);
    sys.blendAlpha.writeRaw(0);
    sys.blendY.writeRaw(0);
    for (uint16_t i = 0; i < 256; ++i) GBA::palette()[i] = backgroundColor(i);
    // Palette index zero still punches through each BG. This is the
    // backdrop seen only when no layer or OBJ covers a pixel.
    GBA::palette()[0] = WallShadowColor;
    unpackTiles(GBA::charBase0() + 0 * 8192, generated::assets::packedBG0);
    unpackTiles(GBA::charBase0() + 1 * 8192, generated::assets::packedBG1);
    unpackTiles(GBA::charBase0() + 2 * 8192, generated::assets::packedBG2);
    unpackTiles(GBA::charBase0() + 3 * 8192, generated::assets::packedBG3);
    unpackTiles(GBA::screenBase30(), generated::assets::packedMap);
    unpackTiles(GBA::objVram(), generated::assets::packedObj);
    for (uint16_t i = 0; i < 256; ++i)
        GBA::objPalette()[i] = generated::assets::objPalette[i];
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
    // Keep camera speed independent of frame pacing. Use refresh-sized
    // steps so sector crossings and pitch are identical at both rates.
    for (unsigned i = 0; i < elapsedRefreshes_; ++i) {
        if (!world.MoveCamera(World::CameraStep::Refresh)) {
            lastTicSimulated_ = now;
            break;
        }
    }
    while (lastTicSimulated_ != now) {
        world.TickObjects();
        ++lastTicSimulated_;
    }
}
