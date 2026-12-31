#include "Game.hpp"
#ifdef SHOP_GAME
#include "system/Hud.hpp"
#endif
#include <new>
#include "Benchmark.hpp"
#include "system/Optimize.hpp"
#include "system/Video.hpp"

#if defined(SHOP_ELBOW) && defined(SHOP_GAME) && defined(SYS_GBA) && !defined(SHOP_LONGPLAY)
#include "system/RenderCode.hpp"
extern "C" const unsigned __load_start_iwram8[], __load_stop_iwram8[];
#endif
#if defined(SHOP_ELBOW) && defined(SHOP_GAME) && defined(SYS_GBA)
void foldedLighting(const LightingFrame&,PaletteFrame&);
#endif
namespace {
bool lightingFramesEqual(const LightingFrame& first, const LightingFrame& second) {
#ifdef SYS_GBA
    const auto* firstWords = reinterpret_cast<const uint32_t*>(&first);
    const auto* secondWords = reinterpret_cast<const uint32_t*>(&second);
    constexpr uint16_t wordCount = sizeof(LightingFrame) / sizeof(uint32_t);
    for (uint16_t index = 0; index + 4 <= wordCount; index += 4) {
        const uint32_t different = (firstWords[index] ^ secondWords[index]) |
                                   (firstWords[index + 1] ^ secondWords[index + 1]) |
                                   (firstWords[index + 2] ^ secondWords[index + 2]) |
                                   (firstWords[index + 3] ^ secondWords[index + 3]);
        if (different != 0) return false;
    }
    return firstWords[wordCount - 1] == secondWords[wordCount - 1];
#else
    return __builtin_memcmp(&first, &second, sizeof(first)) == 0;
#endif
}
__attribute__((always_inline)) inline void copyLightingFrame(LightingFrame& destination,
                                                             const LightingFrame& source) {
#ifdef SYS_GBA
    static_assert(sizeof(LightingFrame) == 644);
    auto* output = reinterpret_cast<uint32_t*>(&destination);
    const auto* input = reinterpret_cast<const uint32_t*>(&source);
    uint32_t blocks = 20;
    asm volatile("1:\n\t"
                 "ldmia %[input]!, {r3-r10}\n\t"
                 "stmia %[output]!, {r3-r10}\n\t"
                 "subs %[blocks], %[blocks], #1\n\t"
                 "bne 1b"
                 : [output] "+r"(output), [input] "+r"(input), [blocks] "+r"(blocks)
                 :
                 : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "cc", "memory");
    *output = *input;
#else
    destination = source;
#endif
}
} // namespace
IWRAM_CODE GBA_OPTIMIZE("Os") void Game::Render() {
#ifdef SHOP_TEAM
    auto& world=session.view(this->world);
#endif
#ifdef RENDER_BENCHMARK
    beginRendererBenchmark(world);
#endif
    const uint8_t buildIndex = frames::buildIndex;
    auto& lighting = frames::lightingBuffers[buildIndex];
    world.Render(frames::buffers[buildIndex], lighting, frames::storage.live.depth[buildIndex],
                 &frames::storage.live.objects[buildIndex], &geometry_[buildIndex], input_.shadows);
    spriteDiagnostics = world.spriteDiagnostics;
#if defined(SHOP_ELBOW) && defined(SHOP_GAME) && defined(SYS_GBA) && !defined(SHOP_LONGPLAY)
    if (frames::storage.live.objects[buildIndex].roomLighting) {
        pendingPaletteIndex_=uint8_t(frames::paletteDisplayIndex^1u);
        foldedLighting(lighting,frames::storage.live.palettes[pendingPaletteIndex_]);
        frames::paletteLightingReadyMask&=~(1u<<pendingPaletteIndex_);
    } else
#endif
    updatePalette(lighting);
    rendererDiagnostics = world.diagnostics;
#ifdef SHOP_GAME
    if (session.mode != shop::Inspect) {
        session.viewed().project(world);
        hud::draw(frames::storage.live.objects[buildIndex], session);
    }
#endif
#ifdef RENDER_BENCHMARK
    endRendererBenchmark(world);
#endif
}

#if defined(SHOP_ELBOW) && defined(SHOP_GAME) && defined(SYS_GBA) && !defined(SHOP_LONGPLAY)
GBA_COLD_CODE
#else
__attribute__((always_inline)) inline
#endif
void Game::updatePalette(const LightingFrame& lighting) {
    if (paletteDisplayReady_ &&
        lightingFramesEqual(lighting, frames::lightingBuffers[frames::displayIndex])) {
        pendingPaletteIndex_ = frames::paletteDisplayIndex;
    } else {
        pendingPaletteIndex_ = uint8_t(frames::paletteDisplayIndex ^ 1u);
        auto& palette = frames::storage.live.palettes[pendingPaletteIndex_];
#if defined(SHOP_LONGPLAY) && defined(SYS_GBA)
        // The folded landings are the only Longplay receivers. Keep the
        // display-page reuse above, and resolve dirty pages in one pass.
        foldedLighting(lighting,palette);
#else
        const uint8_t paletteBit = uint8_t(1u << pendingPaletteIndex_);
        static_assert(sizeof(palette.reserved) >= sizeof(LightingFrame) + alignof(LightingFrame) - 1);
        auto* bytes = palette.reserved;
        auto* aligned = bytes + (-reinterpret_cast<uintptr_t>(bytes) & (alignof(LightingFrame) - 1));
#if defined(SHOP_ELBOW) && defined(SHOP_GAME) && defined(SYS_GBA) && !defined(SHOP_LONGPLAY)
        // Actor composition has finished. Only a dirty inspection palette
        // needs this pass, and the next geometry/actor load replaces it.
        renderCode::load(__load_start_iwram8, __load_stop_iwram8);
#endif
        LightingFrame* history;
        if ((frames::paletteLightingReadyMask & paletteBit) != 0) {
            history = std::launder(reinterpret_cast<LightingFrame*>(aligned));
            updateLightingOutput(lighting, *history, palette);
        } else {
            history = ::new (aligned) LightingFrame;
            buildLightingOutput(lighting, palette);
        }
        copyLightingFrame(*history, lighting);
        frames::paletteLightingReadyMask |= paletteBit;
#endif
    }
}

GBA_COLD_CODE
void Game::FlipAffineBuffer() {
    // Both phases can spend the same two-refresh budget. If rendering
    // crossed a VBlank, it already used the first interval.
#ifdef UNCAPPED
    constexpr unsigned period = 1;
#else
    constexpr unsigned period = 2;
#endif
    clock_.advance(video::waitForPublication(period));
    swapFrameIndices(frames::buildIndex, frames::displayIndex);
    frames::paletteDisplayIndex = pendingPaletteIndex_;
    paletteDisplayReady_ = true;
    video::publish();
}
