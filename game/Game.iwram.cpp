#include "Game.hpp"
#ifdef SYS_GBA
#undef IWRAM_DATA
#undef EWRAM_DATA
#include <gba_interrupt.h>
#endif


#ifdef SYS_GBA
namespace {
IWRAM_CODE void programLine(const RenderLine& line) {
    sys.bg2Pa.writeRaw(uint16_t(line.layers[0].PA));
    sys.bg2X.writeRaw(uint32_t(line.layers[0].X));
    sys.bg2Y.writeRaw(uint32_t(line.layers[0].Y));
    sys.bg3Pa.writeRaw(uint16_t(line.layers[1].PA));
    sys.bg3X.writeRaw(uint32_t(line.layers[1].X));
    sys.bg3Y.writeRaw(uint32_t(line.layers[1].Y));
    sys.win0H.writeRaw(line.win0H);
    sys.win1H.writeRaw(line.win1H);
    sys.winIn.writeRaw(line.winIn);
}
}
#endif

namespace isr {

IWRAM_CODE void handler() {
#ifdef SYS_GBA
#ifdef PROFILE_HBLANK
    sys.timer0Data.writeRaw(0);
    sys.timer0Control.writeRaw(0x0080);
#endif
    const int row = hblankPublishedRow(sys.vcount.read());
    if (row >= 0) programLine(frames::published.lines[row]);
#ifdef PROFILE_HBLANK
    const uint16_t elapsed = sys.timer0Data.read();
    sys.timer0Control.writeRaw(0);
    if (elapsed > hblankMaxBodyCycles) hblankMaxBodyCycles = elapsed;
#endif
#endif
}

IWRAM_CODE void install() {
#ifdef SYS_GBA
    irqInit();
    irqSet(IRQ_HBLANK, handler);
    irqEnable(IRQ_VBLANK | IRQ_HBLANK);
#endif
}
}

IWRAM_CODE uint32_t TicTimer::GetTime() {
#ifdef SYS_GBA
    const uint16_t current = sys.timer3Data.read();
#else
    const uint16_t current = sys.Timer3Count();
#endif
    const uint16_t elapsed = uint16_t(current - lastTimerCount_);
    lastTimerCount_ = current;
    lastTics_ += elapsed;
    return lastTics_;
}

IWRAM_CODE void Game::Render() {
    world.Render(frames::build);
    rendererDiagnostics = world.diagnostics;
    frameReady_ = true;
}

IWRAM_CODE void Game::FlipAffineBuffer() {
    sys.VBlankIntrWait();
    if (!frameReady_) return;
#ifdef SYS_GBA
    sys.dma3Source.writeRaw(uint32_t(reinterpret_cast<uintptr_t>(&frames::build)));
    sys.dma3Destination.writeRaw(uint32_t(reinterpret_cast<uintptr_t>(&frames::published)));
    sys.dma3Control.writeRaw(0x84000000u | (sizeof(RenderFrame) / sizeof(uint32_t)));
    while (sys.dma3Control.read() & 0x80000000u) {}
    programLine(frames::published.lines[0]);
#else
    frames::published = frames::build;
    sys.PublishFrame(frames::published);
#endif
    frameReady_ = false;
}
