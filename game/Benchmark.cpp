#include "Benchmark.hpp"

#ifdef RENDER_BENCHMARK
#include "system/System.hpp"

extern Sys sys;

extern "C" {
EWRAM_DATA RendererBenchmarkSample rendererBenchmarkSamples[512]{};
EWRAM_DATA uint16_t rendererBenchmarkSampleCount = 0;
EWRAM_DATA uint16_t rendererBenchmarkOverflow = 0;
EWRAM_DATA RendererBenchmarkControl rendererBenchmarkControl{};
}

namespace {
RendererBenchmarkSample* activeSample;
uint32_t renderStart;
uint32_t rasterStart;

uint32_t timerCycles() {
#ifdef SYS_GBA
    uint16_t highBefore;
    uint16_t low;
    uint16_t highAfter;
    do {
        highBefore = sys.timer1Data.read();
        low = sys.timer0Data.read();
        highAfter = sys.timer1Data.read();
    } while (highBefore != highAfter);
    return uint32_t(highBefore) << 16 | low;
#else
    return 0;
#endif
}
}

void beginRendererBenchmark(World& world) {
    if (rendererBenchmarkControl.apply != 0) {
        world.SetBenchmarkPose(
            WorldX::fromRaw(rendererBenchmarkControl.xQ8),
            MapCoord::fromRaw(rendererBenchmarkControl.yQ8),
            MapCoord::fromRaw(rendererBenchmarkControl.zQ8),
            SignedAngle{rendererBenchmarkControl.pitchRaw},
            Angle{rendererBenchmarkControl.fovRaw});
        rendererBenchmarkControl.apply = 0;
    }
    if (rendererBenchmarkSampleCount >= 512) {
        rendererBenchmarkOverflow = 1;
        activeSample = nullptr;
        return;
    }
    activeSample = &rendererBenchmarkSamples[rendererBenchmarkSampleCount++];
    const auto& camera = world.camera;
    *activeSample = {};
    activeSample->sequence = rendererBenchmarkSampleCount;
    activeSample->xQ8 = camera.x.raw();
    activeSample->yQ8 = camera.y.raw();
    activeSample->zQ8 = camera.z.raw();
    activeSample->pitchRaw = camera.projection.pitch.raw();
    activeSample->fovRaw = camera.projection.verticalFov.raw();
    renderStart = timerCycles();
}

void beginRasterBenchmark() {
    if (activeSample != nullptr) rasterStart = timerCycles();
}

void endRasterBenchmark() {
    if (activeSample != nullptr)
        activeSample->rasterCycles = timerCycles() - rasterStart;
}

void endRendererBenchmark(const World& world) {
    if (activeSample == nullptr) return;
    activeSample->renderCycles = timerCycles() - renderStart;
    const auto& diagnostics = world.diagnostics;
    activeSample->currentSector = diagnostics.currentSector;
    activeSample->primaryHits = diagnostics.primaryHits;
    activeSample->secondaryHits = diagnostics.secondaryHits;
    activeSample->emptyRows = diagnostics.emptyRows;
    activeSample->rejectedHits = diagnostics.rejectedHits;
    activeSample->compositionConflicts = diagnostics.compositionConflicts;
    activeSample->stackTransitions = diagnostics.stackTransitions;
    activeSample = nullptr;
}
#endif
