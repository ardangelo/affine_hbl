#include "World.hpp"
#include "system/RenderCode.hpp"
#include "Lighting.hpp"
#include "register.hpp"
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

// Each bank starts at the near light of its own room. Only the remaining
// distance attenuation needs the shared hardware darkening coefficient.
struct Falloff {
    uint8_t values[4][2][32]{};
    constexpr Falloff() {
        for (unsigned room = 0; room < 4; ++room)
            for (unsigned group = 0; group < 2; ++group) {
                const auto peak = lighting::level(generated::doorway::sectors[room].lightLevel,
                                                   0, !group);
                for (unsigned level = 0; level < peak; ++level)
                    values[room][group][level] = ((peak - level) * 16 + peak / 2) / peak;
            }
    }
    unsigned operator()(LayerLighting row) const {
        return row.group < 2 ? values[row.room][row.group][row.lightLevel] : 0;
    }
};
constexpr Falloff falloff;
}
__attribute__((noinline)) GBA_OPTIMIZE("Os", "no-tree-loop-distribute-patterns")
void buildLightingOutputImpl(
        const LightingFrame& lighting,
        const LightingFrame* previousLighting,
        PaletteFrame& palette,
        EffectFrame& effects) {
    // A rear lintel still uses the near palette with row attenuation.
    // A foreground gate replaces its own bank for this frame only.
    for (unsigned i = 0; i < 3; ++i)
        palette.gateLevels[i] = lighting::peak(generated::doorway::sectors[i].lightLevel);
    for (unsigned row = 0; row < 161; ++row) {
        const auto& line = lighting.rows[row];
        const uint32_t key = lightKey(line);
        // A-C gates are the only front ambient faces in block zero.
        // A gate has one shade for the frame, leaving BLDY to BG3.
        // Include clean rows since a gate can move without changing shade.
        const bool gate = line.front.group == uint8_t(bsp::LightingGroup::Ambient) &&
                          line.front.bank == 0 && line.front.room < 3;
        if (gate) palette.gateLevels[line.front.room] = line.front.lightLevel;
        if (previousLighting && key == lightKey(previousLighting->rows[row]))
            continue;
        // Resolve a run of identical dirty rows once. Stop at clean
        // rows so a moving boundary never rewrites an entire flat wall.
        const unsigned start = row;
        while (row < 160 && key == lightKey(lighting.rows[row + 1]) &&
               (!previousLighting || key != lightKey(previousLighting->rows[row + 1])))
            ++row;
        const auto a = line.front, b = line.back;
        constexpr auto base = tonc::BG_AFF_64x64 | tonc::BG_8BPP | tonc::BG_SBB30;
        const BackgroundControls control{uint16_t(base | (a.bank << 2) | 1),
                                         uint16_t(base | (b.bank << 2) | 2)};
        const unsigned front = gate ? 0 : falloff(a), back = falloff(b);
        const unsigned amount = front > back ? front : back;
        const unsigned targets = (2 * front > amount ? 4 : 0) | (2 * back > amount ? 8 : 0);
        // Semi-transparent OBJ overrides brightness on the receiving
        // pixel. Fold the row's falloff into its background coefficient.
        const unsigned shadow = (10 * (16 - amount) + 8) >> 4;
        const EffectLine effect{uint16_t(0xc00 | (amount ? 0xc0 | targets : 0)),
                                uint16_t(shadow << 8), uint16_t(amount)};
        for (unsigned i = start; i <= row; ++i) {
            palette.controls[i] = control;
            effects.rows[i] = effect;
        }
    }
}

void initializeFrameConstants(RenderFrame&);

GBA_OPTIMIZE("Os") void World::Render(RenderFrame& frame, LightingFrame& lighting,
                   MapDepthFrame& depth, ObjFrame* objects, GeometryReuse* reuse, bool shadowsEnabled) {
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
    if (reuse && objects && reuse->valid && reuse->sector == renderSector &&
        reuse->x == camera.x.raw() && reuse->y == camera.y.raw() && reuse->z == camera.z.raw() &&
        reuse->stats.verticalFov == diagnostics.verticalFov && reuse->stats.pitch == diagnostics.pitch) {
        diagnostics.primaryHits = reuse->stats.primaryHits;
        diagnostics.secondaryHits = reuse->stats.secondaryHits;
        diagnostics.emptyRows = reuse->stats.emptyRows;
        diagnostics.rejectedHits = reuse->stats.rejectedHits;
        diagnostics.compositionConflicts = reuse->stats.compositionConflicts;
        objects->matrixCount = reuse->wallMatrices;
        renderCode::actors();
        emitActors(generated::doorway::map, camera, mobjs_, frame, lighting, depth,
                   *objects, spriteDiagnostics, shadowsEnabled);
        return;
    }
    renderCode::geometry();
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
                    {InvalidLightingGroup, 0, 0, 0};
                depth.rows[row].backQ16 = 0;
                ++primaryHits;
                ++compositionConflicts;
            }
        } else if (visible == 1) {
            window.winIn = 0x3400;
            window.win0H = 0;
            lighting.rows[row].back =
                {InvalidLightingGroup, 0, 0, 0};
            depth.rows[row].backQ16 = 0;
            ++primaryHits;
        } else if (visible == 2) {
            window.winIn = 0x0038;
            window.win1H = 0;
            lighting.rows[row].front =
                {InvalidLightingGroup, 0, 0, 0};
            depth.rows[row].frontQ16 = 0;
            ++secondaryHits;
        } else {
            window.winIn = 0x0010;
            window.win0H = 0;
            window.win1H = 0;
            lighting.rows[row] = {
                {InvalidLightingGroup, 0, 0, 0},
                {InvalidLightingGroup, 0, 0, 0}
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
    if (reuse) {
        if (objects)
            *reuse = {true, objects->matrixCount, renderSector, camera.x.raw(), camera.y.raw(),
                      camera.z.raw(), diagnostics};
        else reuse->valid = false;
    }
    if (objects) renderCode::actors();
    if (objects)
        emitActors(generated::doorway::map, camera, mobjs_, frame, lighting, depth,
                   *objects, spriteDiagnostics, shadowsEnabled);
}
