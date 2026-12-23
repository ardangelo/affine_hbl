#include "World.hpp"
#include "system/Optimize.hpp"

#include "game/generated/doorway_map.gen.hpp"
#include "game/generated/demo_assets.gen.hpp"

namespace {
int32_t directionStep(int32_t value) {
    return (value > 0) - (value < 0);
}

inline uint32_t lightKey(const LightingLine& line) {
    // LightingLine is exactly one aligned word with no padding.
    return __builtin_bit_cast(uint32_t, line);
}
__attribute__((always_inline)) inline void copyPaletteLine(
        PaletteLine& destination,
        const uint16_t* source) {
    destination.colors[0] = source[0];
    destination.colors[1] = source[1];
    destination.colors[2] = source[2];
    destination.colors[3] = source[3];
    destination.colors[4] = source[4];
    destination.colors[5] = source[5];
    destination.colors[6] = source[6];
    destination.colors[7] = source[7];
    destination.colors[8] = source[8];
    destination.colors[9] = source[9];
    destination.colors[10] = source[10];
}
__attribute__((always_inline)) inline void copyEffectLine(
        EffectLine& destination,
        const EffectLine& source) {
    destination.blendControl =
        source.blendControl;
    destination.blendAlpha =
        source.blendAlpha;
    destination.blendY = source.blendY;
}
}
__attribute__((noinline)) GBA_OPTIMIZE("O2", "no-tree-loop-distribute-patterns")
void buildLightingOutputImpl(
        const LightingFrame& lighting,
        const LightingFrame* previousLighting,
        PaletteFrame& palette,
        EffectFrame& effects) {
    static_assert(
        generated::assets::paletteColorCount ==
        LightingPaletteColors);
    for (uint16_t row = 0; row < 161; ++row) {
        auto& paletteLine = palette.rows[row];
        auto& effect = effects.rows[row];
        const auto& line = lighting.rows[row];
        const uint32_t key = lightKey(line);
        if (previousLighting && key == lightKey(previousLighting->rows[row]))
            continue;
        if (row && key == lightKey(lighting.rows[row - 1])) {
            copyPaletteLine(paletteLine, palette.rows[row - 1].colors);
            copyEffectLine(effect, effects.rows[row - 1]);
            continue;
        }
        using namespace generated::assets;
        constexpr unsigned split = lightingGroupCounts[0];
        static_assert(lightingGroupCount == 2 && lightingGroupOffsets[0] == 1 &&
                      lightingGroupOffsets[1] == 1 + split &&
                      split + lightingGroupCounts[1] == LightingPaletteColors);
        // Resolve both groups before writing the palette. Each output
        // color is written once, even when both layers use the same group.
        constexpr unsigned full = LightingLevelCount - 1;
        unsigned levels[lightingGroupCount] = {full, full};
        effect = {};
        const auto a = line.front, b = line.back;
        if (a.group == b.group && a.group < lightingGroupCount) {
            const bool frontDarker = a.lightLevel < b.lightLevel;
            const unsigned bright = frontDarker ? b.lightLevel : a.lightLevel;
            const unsigned dark = frontDarker ? a.lightLevel : b.lightLevel;
            levels[a.group] = bright;
            if (bright != dark) {
                effect.blendControl = frontDarker ? 0x00c4 : 0x00c8;
                effect.blendY = residualEffect[(a.group * LightingLevelCount + bright) *
                                               LightingLevelCount + dark];
            }
        } else {
            if (a.group < lightingGroupCount)
                levels[a.group] = a.lightLevel < full ? a.lightLevel : full;
            if (b.group < lightingGroupCount)
                levels[b.group] = b.lightLevel < full ? b.lightLevel : full;
        }
        const auto* floor = shadePalette + levels[0] * LightingPaletteColors;
        const auto* wall = shadePalette + levels[1] * LightingPaletteColors;
#pragma GCC unroll 11
        for (unsigned i = 0; i < split; ++i)
            paletteLine.colors[i] = floor[i];
#pragma GCC unroll 11
        for (unsigned i = split; i < LightingPaletteColors; ++i)
            paletteLine.colors[i] = wall[i];
    }
}

void initializeFrameConstants(RenderFrame&);

void World::Render(RenderFrame& frame, LightingFrame& lighting,
                   MapDepthFrame& depth, ObjFrame* objects) {
    initializeFrameConstants(frame);
    const uint16_t transitionCount =
        diagnostics.stackTransitions;
    const uint16_t nextFrame = uint16_t(diagnostics.frame + 1);
    diagnostics.frame = nextFrame;
    diagnostics.currentSector = currentSector_;
    diagnostics.stackTransitions = transitionCount;
    diagnostics.reserved = 0;
    diagnostics.verticalFov = camera.projection.verticalFov.raw();
    diagnostics.pitch = camera.projection.pitch.raw();
    const int32_t probeY =
        camera.y.raw() +
        directionStep(camera.projection.forwardY);
    const int32_t probeZ =
        camera.z.raw() +
        directionStep(camera.projection.forwardZ);
    if (!renderSectorCacheValid_ ||
        probeY != renderProbeY_ ||
        probeZ != renderProbeZ_ ||
        currentSector_ != renderProbeCurrentSector_) {
        const bsp::SectorId viewSector = locateSector(
            generated::doorway::map,
            MapCoord::fromRaw(probeY),
            MapCoord::fromRaw(probeZ));
        renderSectorCache_ =
            viewSector != bsp::InvalidId &&
            viewSector != currentSector_
            ? viewSector
            : currentSector_;
        renderProbeY_ = probeY;
        renderProbeZ_ = probeZ;
        renderProbeCurrentSector_ = currentSector_;
        renderSectorCacheValid_ = true;
    }
    const bsp::SectorId renderSector = renderSectorCache_;
    diagnostics.rejectedHits = rasterizeView(
        generated::doorway::map, camera, renderSector, frame, lighting, depth, objects);

    uint16_t primaryHits = 0;
    uint16_t secondaryHits = 0;
    uint16_t emptyRows = 0;
    uint16_t compositionConflicts = 0;
    for (uint16_t row = 0; row < 160; ++row) {
        auto& window = frame.window[row];
        const uint8_t visible = frame.flags[row];
        if (visible == 3) {
            const uint16_t front = window.win1H;
            const uint16_t back = window.win0H;
            const int32_t leftDelta =
                int32_t(uint8_t(back >> 8)) -
                int32_t(uint8_t(front >> 8));
            const int32_t rightDelta =
                int32_t(uint8_t(front)) -
                int32_t(uint8_t(back));
            const bool contained =
                (leftDelta | rightDelta) >= 0;
            if (contained) {
                window.winIn = 0x343c;
                ++primaryHits;
                ++secondaryHits;
            } else {
                window.winIn = 0x3400;
                frame.flags[row] = 1;
                lighting.rows[row].back =
                    {InvalidLightingGroup, 0};
                depth.rows[row].backQ16 = 0;
                ++primaryHits;
                ++compositionConflicts;
            }
        } else if (visible == 1) {
            window.winIn = 0x3400;
            window.win0H = 0;
            lighting.rows[row].back =
                {InvalidLightingGroup, 0};
            depth.rows[row].backQ16 = 0;
            ++primaryHits;
        } else if (visible == 2) {
            window.winIn = 0x0038;
            window.win1H = 0;
            lighting.rows[row].front =
                {InvalidLightingGroup, 0};
            depth.rows[row].frontQ16 = 0;
            ++secondaryHits;
        } else {
            window.winIn = 0x0010;
            window.win0H = 0;
            window.win1H = 0;
            lighting.rows[row] = {
                {InvalidLightingGroup, 0},
                {InvalidLightingGroup, 0}
            };
            depth.rows[row] = {0, 0};
            ++emptyRows;
        }
    }
    diagnostics.primaryHits = primaryHits;
    diagnostics.secondaryHits = secondaryHits;
    diagnostics.emptyRows = emptyRows;
    diagnostics.compositionConflicts =
        compositionConflicts;
}
