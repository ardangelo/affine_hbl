#include "Game.hpp"

#include "game/generated/demo_assets.gen.hpp"

EWRAM_DATA RenderFrame frames::build{};
IWRAM_DATA RenderFrame frames::published{};
extern "C" { EWRAM_DATA RendererDiagnostics rendererDiagnostics{}; }
#ifdef PROFILE_HBLANK
IWRAM_DATA volatile uint16_t isr::hblankMaxBodyCycles = 0;
#endif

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

Game::Game() : ticTimer_{}, lastTicSimulated_{0}, events_{}, frameReady_(false), world{} {
#ifdef SYS_GBA
    sys.irqMaster.writeRaw(0);
    sys.dispControl.writeRaw(tonc::DCNT_MODE2 | tonc::DCNT_BG2 | tonc::DCNT_BG3 |
                             tonc::DCNT_WIN0 | tonc::DCNT_WIN1);
    sys.bg2Control.writeRaw(tonc::BG_AFF_128x128 | tonc::BG_CBB0 | tonc::BG_SBB8 | tonc::BG_8BPP);
    sys.bg3Control.writeRaw(tonc::BG_AFF_128x128 | tonc::BG_CBB0 | tonc::BG_SBB8 | tonc::BG_8BPP | 1u);
    sys.bg2Pb.writeRaw(0); sys.bg2Pc.writeRaw(0); sys.bg2Pd.writeRaw(0);
    sys.bg3Pb.writeRaw(0); sys.bg3Pc.writeRaw(0); sys.bg3Pd.writeRaw(0);
    sys.winOut.writeRaw(0);
    sys.win0V.writeRaw(0x00a0);
    sys.win1V.writeRaw(0x00a0);
    for (uint16_t i = 0; i < 256; ++i) GBA::palette()[i] = generated::assets::palette[i];
    static_assert(sizeof(generated::assets::tiles) % 2 == 0);
    for (uint16_t i = 0; i < sizeof(generated::assets::tiles); i += 2)
        GBA::charBase0()[i / 2] = uint16_t(generated::assets::tiles[i] |
                                           uint16_t(generated::assets::tiles[i + 1]) << 8);
    static_assert(sizeof(generated::assets::tilemap) % 2 == 0);
    for (uint16_t i = 0; i < sizeof(generated::assets::tilemap); i += 2)
        GBA::screenBase8()[i / 2] = uint16_t(generated::assets::tilemap[i] |
                                             uint16_t(generated::assets::tilemap[i + 1]) << 8);
    isr::install();
#endif
    lastTicSimulated_ = GetTime();
}

uint32_t Game::GetTime() { return ticTimer_.GetTime(); }

void Game::Simulate() {
    const uint32_t now = GetTime();
    while (lastTicSimulated_ != now) {
        sys.PumpEvents(events_);
        while (!events_.empty()) world.Respond(events_.pop());
        world.Tick();
        ++lastTicSimulated_;
    }
}
