#include "World.hpp"


#include "game/generated/doorway_map.gen.hpp"
#include "game/generated/demo_assets.gen.hpp"

namespace {
void increment(uint16_t& value) { if (value != 0xffffu) ++value; }
int32_t directionStep(int32_t value) {
    return (value > 0) - (value < 0);
}
}

namespace {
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
                paletteLine =
                    palette.rows[row - 1];
                effect = effects.rows[row - 1];
                continue;
            }
        }
        const uint16_t* full =
            &generated::assets::shadePalette[
                uint16_t(LightingLevelCount - 1) *
                LightingPaletteColors];
        __builtin_memcpy(
            &paletteLine, full,
            sizeof(paletteLine));
        effect = {};

        const bool frontValid =
            line.front.group <
            bsp::LightingGroupCount;
        const bool backValid =
            line.back.group <
            bsp::LightingGroupCount;
        if (!frontValid && !backValid) continue;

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

        if (!frontValid || !backValid ||
            line.front.group != line.back.group ||
            line.front.lightLevel ==
                line.back.lightLevel)
            continue;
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
        const uint8_t group = line.front.group;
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
}
}

void buildLightingOutput(
        const LightingFrame& lighting,
        PaletteFrame& palette,
        EffectFrame& effects) {
    buildLightingOutputImpl(
        lighting, nullptr, palette, effects);
}

void updateLightingOutput(
        const LightingFrame& lighting,
        const LightingFrame& previousLighting,
        PaletteFrame& palette,
        EffectFrame& effects) {
    buildLightingOutputImpl(
        lighting, &previousLighting,
        palette, effects);
}

void World::Render(RenderFrame& frame, LightingFrame& lighting) {
    const uint16_t transitionCount = diagnostics.stackTransitions;
    const uint16_t nextFrame = uint16_t(diagnostics.frame + 1);
    diagnostics = {};
    diagnostics.frame = nextFrame;
    diagnostics.currentSector = currentSector_;
    diagnostics.stackTransitions = transitionCount;
    diagnostics.verticalFov = camera.projection.verticalFov.raw();
    diagnostics.pitch = camera.projection.pitch.raw();
    bsp::SectorId renderSector = currentSector_;
    const bsp::SectorId viewSector = locateSector(
        generated::doorway::map,
        camera.y + MapCoord::fromRaw(directionStep(camera.projection.forwardY)),
        camera.z + MapCoord::fromRaw(directionStep(camera.projection.forwardZ)));
    if (viewSector != bsp::InvalidId && viewSector != currentSector_)
        renderSector = viewSector;
    diagnostics.rejectedHits =
        rasterizeView(generated::doorway::map, camera, renderSector, frame, lighting);

    for (uint16_t row = 0; row < 160; ++row) {
        auto& window = frame.window[row];
        window.win0V = window.win1V = 0x00a0;
        const uint8_t visible = frame.flags[row];
        if (visible == 3) {
            const bool contained =
                renderLeft(frame, row, 1) >= renderLeft(frame, row, 0) &&
                renderRight(frame, row, 1) <= renderRight(frame, row, 0);
            if (contained) {
                window.winIn = 0x242c;
                increment(diagnostics.primaryHits);
                increment(diagnostics.secondaryHits);
            } else {
                window.winIn = 0x2400;
                frame.flags[row] = 1;
                lighting.rows[row].back = {InvalidLightingGroup, 0};
                increment(diagnostics.primaryHits);
                increment(diagnostics.compositionConflicts);
            }
        } else if (visible == 1) {
            window.winIn = 0x2400;
            increment(diagnostics.primaryHits);
        } else if (visible == 2) {
            window.winIn = 0x0028;
            increment(diagnostics.secondaryHits);
        } else {
            window.winIn = 0;
            increment(diagnostics.emptyRows);
        }
    }
}
