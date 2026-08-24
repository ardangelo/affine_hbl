#include "Game.hpp"
#ifdef SYS_GBA
#undef IWRAM_DATA
#undef EWRAM_DATA
#include <gba_interrupt.h>
#endif


#ifdef SYS_GBA
namespace {
bool displayReady;

IWRAM_CODE void programFrameStart(const RenderFrame& frame) {
    const auto& affine = frame.affine[0];
    sys.bg2Pa.writeRaw(uint16_t(affine.bg2Pa));
    sys.bg2Pb.writeRaw(uint16_t(affine.bg2Pb));
    sys.bg2Pc.writeRaw(uint16_t(affine.bg2Pc));
    sys.bg2Pd.writeRaw(uint16_t(affine.bg2Pd));
    sys.bg2X.writeRaw(uint32_t(affine.bg2X));
    sys.bg2Y.writeRaw(uint32_t(affine.bg2Y));
    sys.bg3Pa.writeRaw(uint16_t(affine.bg3Pa));
    sys.bg3Pb.writeRaw(uint16_t(affine.bg3Pb));
    sys.bg3Pc.writeRaw(uint16_t(affine.bg3Pc));
    sys.bg3Pd.writeRaw(uint16_t(affine.bg3Pd));
    sys.bg3X.writeRaw(uint32_t(affine.bg3X));
    sys.bg3Y.writeRaw(uint32_t(affine.bg3Y));
    const auto& window = frame.window[0];
    sys.win0H.writeRaw(window.win0H);
    sys.win1H.writeRaw(window.win1H);
    sys.win0V.writeRaw(window.win0V);
    sys.win1V.writeRaw(window.win1V);
    sys.winIn.writeRaw(window.winIn);
}

IWRAM_CODE void programDisplayedFrame() {
    if (!displayReady) return;
    sys.dma0Control.writeRaw(0);
    sys.dma3Control.writeRaw(0);
    const auto& display = frames::buffers[frames::displayIndex];
    programFrameStart(display);
    sys.dma0Source.writeRaw(uint32_t(
        reinterpret_cast<uintptr_t>(&display.affine[1])));
    sys.dma0Destination.writeRaw(uint32_t(tonc::Bg2Pa::address));
    sys.dma0Control.writeRaw(tonc::DMA_HBLANK_STREAM | 16u);
    sys.dma3Source.writeRaw(uint32_t(
        reinterpret_cast<uintptr_t>(&display.window[1])));
    sys.dma3Destination.writeRaw(uint32_t(tonc::Win0H::address));
    sys.dma3Control.writeRaw(tonc::DMA_HBLANK_STREAM | 5u);
}

IWRAM_CODE void onVBlank() {
    programDisplayedFrame();
}
}
#endif

namespace isr {
IWRAM_CODE void install() {
#ifdef SYS_GBA
    irqInit();
    irqSet(IRQ_VBLANK, onVBlank);
    irqEnable(IRQ_VBLANK);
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
    world.Render(frames::buffers[frames::buildIndex]);
    rendererDiagnostics = world.diagnostics;
    frameReady_ = true;
}

IWRAM_CODE void Game::FlipAffineBuffer() {
    sys.VBlankIntrWait();
    if (!frameReady_) return;
    swapFrameIndices(frames::buildIndex, frames::displayIndex);
#ifdef SYS_GBA
    displayReady = true;
    programDisplayedFrame();
#else
    const auto& display = frames::buffers[frames::displayIndex];
    sys.PublishFrame(display);
#endif
    frameReady_ = false;
}
