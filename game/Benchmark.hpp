#pragma once

#include <cstdint>

#include "World.hpp"

#ifdef RENDER_BENCHMARK
struct alignas(4) RendererBenchmarkSample {
    uint32_t sequence;
    uint32_t renderCycles;
    uint32_t rasterCycles;
    int32_t xQ8;
    int32_t yQ8;
    int32_t zQ8;
    int16_t pitchRaw;
    uint16_t fovRaw;
    uint16_t currentSector;
    uint16_t primaryHits;
    uint16_t secondaryHits;
    uint16_t emptyRows;
    uint16_t rejectedHits;
    uint16_t compositionConflicts;
    uint16_t stackTransitions;
    uint16_t reserved;
};
static_assert(sizeof(RendererBenchmarkSample) == 44);

struct alignas(4) RendererBenchmarkControl {
    int32_t xQ8;
    int32_t yQ8;
    int32_t zQ8;
    int16_t pitchRaw;
    uint16_t fovRaw;
    uint16_t apply;
    uint16_t reserved;
};
static_assert(sizeof(RendererBenchmarkControl) == 20);

extern "C" {
extern RendererBenchmarkSample rendererBenchmarkSamples[512];
extern uint16_t rendererBenchmarkSampleCount;
extern uint16_t rendererBenchmarkOverflow;
extern RendererBenchmarkControl rendererBenchmarkControl;
}

void beginRendererBenchmark(const World& world);
void beginRasterBenchmark();
void endRasterBenchmark();
void endRendererBenchmark(const World& world);
#endif
