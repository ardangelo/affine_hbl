#include "World.hpp"


#include "game/generated/doorway_map.gen.hpp"
#include "game/generated/demo_assets.gen.hpp"

namespace {
int32_t directionStep(int32_t value) {
    return (value > 0) - (value < 0);
}
}

namespace {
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
__attribute__((noinline)) void buildLightingOutputImpl(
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
        if (previousLighting != nullptr &&
            __builtin_memcmp(
                &line,
                &previousLighting->rows[row],
                sizeof(line)) == 0)
            continue;
        if (row != 0) {
            const auto& previous =
                lighting.rows[row - 1];
            if (line.front.group ==
                    previous.front.group &&
                line.front.lightLevel ==
                    previous.front.lightLevel &&
                line.back.group ==
                    previous.back.group &&
                line.back.lightLevel ==
                    previous.back.lightLevel) {
                copyPaletteLine(
                    paletteLine,
                    palette.rows[row - 1].colors);
                copyEffectLine(
                    effect, effects.rows[row - 1]);
                continue;
            }
        }
        const uint16_t* full =
            &generated::assets::shadePalette[
                uint16_t(LightingLevelCount - 1) *
                LightingPaletteColors];
        copyPaletteLine(paletteLine, full);
        effect = {};

        const bool frontValid =
            line.front.group <
            bsp::LightingGroupCount;
        const bool backValid =
            line.back.group <
            bsp::LightingGroupCount;
        if (!frontValid && !backValid) continue;
        if (frontValid && backValid &&
            line.front.group == line.back.group) {
            const uint8_t bright =
                line.front.lightLevel >
                        line.back.lightLevel
                    ? line.front.lightLevel
                    : line.back.lightLevel;
            const uint8_t dark =
                line.front.lightLevel <
                        line.back.lightLevel
                    ? line.front.lightLevel
                    : line.back.lightLevel;
            const uint8_t group =
                line.front.group;
            const uint8_t offset = uint8_t(
                generated::assets::
                    lightingGroupOffsets[group] - 1);
            const uint8_t count =
                generated::assets::
                    lightingGroupCounts[group];
            const uint16_t* source =
                &generated::assets::shadePalette[
                    uint16_t(bright) *
                        LightingPaletteColors +
                    offset];
            for (uint8_t color = 0;
                 color < count; ++color)
                paletteLine.colors[
                    uint8_t(offset + color)] =
                    source[color];
            if (bright != dark) {
                effect.blendControl =
                    line.front.lightLevel <
                            line.back.lightLevel
                        ? 0x00c4 : 0x00c8;
                effect.blendAlpha = 0;
                effect.blendY =
                    generated::assets::residualEffect[
                        uint16_t(group) *
                            LightingLevelCount *
                            LightingLevelCount +
                        uint16_t(bright) *
                            LightingLevelCount +
                        dark];
            }
            continue;
        }

        const LayerLighting entries[2] = {
            line.front, line.back};
        for (uint8_t depth = 0; depth < 2;
             ++depth) {
            const auto& entry = entries[depth];
            if (entry.group >=
                bsp::LightingGroupCount)
                continue;
            const uint8_t offset = uint8_t(
                generated::assets::
                    lightingGroupOffsets[
                        entry.group] - 1);
            const uint8_t count =
                generated::assets::
                    lightingGroupCounts[
                        entry.group];
            const uint8_t level =
                entry.lightLevel <
                    LightingLevelCount
                ? entry.lightLevel
                : uint8_t(
                    LightingLevelCount - 1);
            const uint16_t* source =
                &generated::assets::shadePalette[
                    uint16_t(level) *
                        LightingPaletteColors +
                    offset];
            for (uint8_t color = 0;
                 color < count; ++color)
                paletteLine.colors[
                    uint8_t(offset + color)] =
                    source[color];
        }

    }
}


void initializeFrameConstants(RenderFrame& frame) {
    if (frame.window[0].win0V == 0x00a0 &&
        frame.window[0].win1V == 0x00a0)
        return;
    for (uint16_t row = 0; row < 160; ++row) {
        frame.window[row].win0V = 0x00a0;
        frame.window[row].win1V = 0x00a0;
    }
    frame.affine[160] = {};
    frame.window[160] = {};
    frame.flags[160] = 0;
}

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
