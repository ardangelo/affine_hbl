#include "game/generated/demo_assets.gen.hpp"
#include "Game.hpp"
#include "VistaPalette.hpp"
#include "system/Optimize.hpp"
#include "Benchmark.hpp"
#ifdef SYS_GBA
#undef IWRAM_DATA
#undef EWRAM_DATA
#include <gba_interrupt.h>
#endif


#ifdef SYS_GBA
namespace {
volatile uint32_t refreshCount;
bool displayReady;
uint8_t programmedObjIndex = 0xff;
uint8_t previousCount;

IWRAM_CODE void programFrameStart(const RenderFrame& frame,
                                  const PaletteFrame& palette,
                                  const EffectFrame& effects) {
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
    sys.bg2Control.writeRaw(palette.controls[0].front);
    sys.bg3Control.writeRaw(palette.controls[0].back);
    const auto& effect = effects.rows[0];
    sys.blendControl.writeRaw(effect.blendControl);
    sys.blendAlpha.writeRaw(effect.blendAlpha);
    sys.blendY.writeRaw(effect.blendY);
}

IWRAM_CODE GBA_OPTIMIZE("Os") void programDisplayedFrame() {
    if (!displayReady) return;
    const uint8_t displayIndex = frames::displayIndex;
    if (programmedObjIndex != displayIndex) {
        const auto& objects = frames::objBuffers[displayIndex];
        uploadOam(GBA::oam(), objects, previousCount);
        // DMA3 is idle during VBlank. Upload the completed page before
        // rearming the window stream. A repeated frame needs no copy.
        const unsigned words = objects.wallWordCount + objects.fragmentWords;
        if (words) {
            sys.dma3Control.writeRaw(0);
            sys.dma3Source.writeRaw(uint32_t(reinterpret_cast<uintptr_t>(objects.words)));
            sys.dma3Destination.writeRaw(uint32_t(reinterpret_cast<uintptr_t>(GBA::objVram())) +
                                         sizeof(generated::assets::objTiles));
            sys.dma3Control.writeRaw(tonc::DMA_NOW_16 | (words * 2));
        }
        const auto& portal = objects.portal;
        if (portal.tileCount) {
            sys.dma3Control.writeRaw(0);
            sys.dma3Source.writeRaw(uint32_t(reinterpret_cast<uintptr_t>(portal.words)));
            sys.dma3Destination.writeRaw(uint32_t(reinterpret_cast<uintptr_t>(
                GBA::charBase0() + portal.firstTile * 32)));
            sys.dma3Control.writeRaw(tonc::DMA_NOW_16 | (portal.tileCount * 32));
        }
        const auto& shades = frames::paletteBuffers[frames::paletteDisplayIndex];
        for (unsigned i = 0; i < 3; ++i) {
            auto* dst = GBA::palette() + (5 + i) * 16;
            const auto* src = gateShades.colors[shades.gateLevels[i]];
            for (unsigned j = 0; j < 16; ++j) dst[j] = src[j];
        }
        previousCount = objects.entryCount;
        programmedObjIndex = displayIndex;
    }
    sys.dma0Control.writeRaw(0);
    sys.dma3Control.writeRaw(0);
    sys.dma1Control.writeRaw(0);
    sys.dma2Control.writeRaw(0);
    const auto& display = frames::buffers[displayIndex];
    const uint8_t paletteIndex =
        frames::paletteDisplayIndex;
    const auto& palette =
        frames::paletteBuffers[paletteIndex];
    const auto& effects =
        frames::effectBuffers[paletteIndex];
    programFrameStart(display, palette, effects);
    sys.dma0Source.writeRaw(uint32_t(
        reinterpret_cast<uintptr_t>(&display.affine[1])));
    sys.dma0Destination.writeRaw(uint32_t(tonc::Bg2Pa::address));
    sys.dma0Control.writeRaw(tonc::DMA_HBLANK_STREAM | 16u);
    sys.dma1Source.writeRaw(uint32_t(
        reinterpret_cast<uintptr_t>(&palette.controls[1])));
    sys.dma1Destination.writeRaw(uint32_t(tonc::Bg2Control::address));
    sys.dma1Control.writeRaw(
        tonc::DMA_HBLANK_STREAM | 2u);
    sys.dma2Source.writeRaw(uint32_t(
        reinterpret_cast<uintptr_t>(&effects.rows[1])));
    sys.dma2Destination.writeRaw(uint32_t(tonc::BlendControl::address));
    sys.dma2Control.writeRaw(tonc::DMA_HBLANK_STREAM | 3u);
    sys.dma3Source.writeRaw(uint32_t(
        reinterpret_cast<uintptr_t>(&display.window[1])));
    sys.dma3Destination.writeRaw(uint32_t(tonc::Win0H::address));
    sys.dma3Control.writeRaw(tonc::DMA_HBLANK_STREAM | 5u);
}

IWRAM_CODE void onVBlank() {
    ++refreshCount;
    programDisplayedFrame();
}
}
#endif

namespace isr {
// Only registration runs from EWRAM. The VBlank handler stays in IWRAM.
GBA_COLD_CODE void install() {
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

namespace {
bool lightingFramesEqual(
        const LightingFrame& first,
        const LightingFrame& second) {
#ifdef SYS_GBA
    const auto* firstWords =
        reinterpret_cast<const uint32_t*>(&first);
    const auto* secondWords =
        reinterpret_cast<const uint32_t*>(&second);
    constexpr uint16_t wordCount =
        sizeof(LightingFrame) /
        sizeof(uint32_t);
    for (uint16_t index = 0;
         index + 4 <= wordCount;
         index += 4) {
        const uint32_t different =
            (firstWords[index] ^
             secondWords[index]) |
            (firstWords[index + 1] ^
             secondWords[index + 1]) |
            (firstWords[index + 2] ^
             secondWords[index + 2]) |
            (firstWords[index + 3] ^
             secondWords[index + 3]);
        if (different != 0) return false;
    }
    return firstWords[wordCount - 1] ==
        secondWords[wordCount - 1];
#else
    return __builtin_memcmp(
        &first, &second,
        sizeof(first)) == 0;
#endif
}
__attribute__((always_inline)) inline void copyLightingFrame(
        LightingFrame& destination,
        const LightingFrame& source) {
#ifdef SYS_GBA
    static_assert(sizeof(LightingFrame) == 644);
    auto* output =
        reinterpret_cast<uint32_t*>(&destination);
    const auto* input =
        reinterpret_cast<const uint32_t*>(&source);
    uint32_t blocks = 20;
    asm volatile(
        "1:\n\t"
        "ldmia %[input]!, {r3-r10}\n\t"
        "stmia %[output]!, {r3-r10}\n\t"
        "subs %[blocks], %[blocks], #1\n\t"
        "bne 1b"
        : [output] "+r"(output),
          [input] "+r"(input),
          [blocks] "+r"(blocks)
        :
        : "r3", "r4", "r5", "r6",
          "r7", "r8", "r9", "r10",
          "cc", "memory");
    *output = *input;
#else
    destination = source;
#endif
}
}
IWRAM_CODE GBA_OPTIMIZE("Os") void Game::Render() {
#ifdef RENDER_BENCHMARK
    beginRendererBenchmark(world);
#endif
    const uint8_t buildIndex =
        frames::buildIndex;
    auto& lighting =
        frames::lightingBuffers[buildIndex];
    world.Render(frames::buffers[buildIndex], lighting,
                 frames::depthBuffers[buildIndex], &frames::objBuffers[buildIndex],
                 &geometry_[buildIndex]);
    spriteDiagnostics = world.spriteDiagnostics;
    if (paletteDisplayReady_ &&
        lightingFramesEqual(
            lighting,
            frames::lightingBuffers[
                frames::displayIndex])) {
        pendingPaletteIndex_ =
            frames::paletteDisplayIndex;
    } else {
        pendingPaletteIndex_ =
            uint8_t(
                frames::paletteDisplayIndex ^
                1u);
        const uint8_t paletteBit =
            uint8_t(1u << pendingPaletteIndex_);
        auto& palette =
            frames::paletteBuffers[
                pendingPaletteIndex_];
        auto& effects =
            frames::effectBuffers[
                pendingPaletteIndex_];
        if ((frames::paletteLightingReadyMask &
             paletteBit) != 0) {
            updateLightingOutput(
                lighting,
                frames::paletteLightingBuffers[
                    pendingPaletteIndex_],
                palette, effects);
        } else {
            buildLightingOutput(
                lighting, palette, effects);
        }
        copyLightingFrame(
            frames::paletteLightingBuffers[
                pendingPaletteIndex_],
            lighting);
        frames::paletteLightingReadyMask |=
            paletteBit;
    }
    rendererDiagnostics =
        world.diagnostics;
#ifdef RENDER_BENCHMARK
    endRendererBenchmark(world);
#endif
}

#ifndef RENDER_BENCHMARK
IWRAM_CODE
#else
GBA_COLD_CODE
#endif
void Game::FlipAffineBuffer() {
    // Both phases can spend the same two-refresh budget. If rendering
    // crossed a VBlank, it already used the first interval.
    const unsigned period = world.paceAt30 ? 2 : 1;
#ifdef SYS_GBA
    do {
        sys.VBlankIntrWait();
    } while (refreshCount - lastPublication_ < period);
    const uint32_t now = refreshCount;
    elapsedRefreshes_ = paletteDisplayReady_ ? uint8_t(now - lastPublication_) : period;
    lastPublication_ = now;
#else
    for (unsigned i = 0; i < period; ++i) sys.VBlankIntrWait();
    elapsedRefreshes_ = period;
#endif
    swapFrameIndices(frames::buildIndex, frames::displayIndex);
    frames::paletteDisplayIndex =
        pendingPaletteIndex_;
    paletteDisplayReady_ = true;
#ifdef SYS_GBA
    displayReady = true;
    programDisplayedFrame();
#else
    const uint8_t displayIndex = frames::displayIndex;
    sys.PublishFrame(frames::buffers[displayIndex],
                     frames::paletteBuffers[frames::paletteDisplayIndex],
                     frames::effectBuffers[frames::paletteDisplayIndex],
                     frames::objBuffers[displayIndex]);
#endif
}
