#include "game/World.hpp"
#ifdef SHOP_GAME
#include "game/shop/Corner.hpp"
#endif
#include "system/RenderCode.hpp"
#include "system/Optimize.hpp"

#include "game/level/Reverse.hpp"

#ifndef SHOP_LONGPLAY
namespace {
int32_t directionStep(int32_t value) { return (value > 0) - (value < 0); }

// The inspection window walk follows rasterizeView before the actor overlay loads.
#if defined(SYS_GBA) && defined(SHOP_ELBOW)
__attribute__((noinline,section(".iwram0"))) GBA_OPTIMIZE("Os")
#else
__attribute__((always_inline)) inline
#endif
void finishWindows(RenderFrame& frame, LightingFrame& lighting, MapDepthFrame& depth,
                   RendererDiagnostics& diagnostics) {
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
                int32_t(uint8_t(back >> 8)) - int32_t(uint8_t(front >> 8));
            const int32_t rightDelta = int32_t(uint8_t(front)) - int32_t(uint8_t(back));
            const bool contained = (leftDelta | rightDelta) >= 0;
            if (contained) {
                window.winIn = 0x343c;
                ++primaryHits;
                ++secondaryHits;
            } else {
                window.winIn = 0x3400;
                frame.flags[row] = 1;
                lighting.rows[row].back = {InvalidLightingGroup, 0, 0, 0};
                depth.rows[row].backQ16 = 0;
                ++primaryHits;
                ++compositionConflicts;
            }
        } else if (visible == 1) {
            window.winIn = 0x3400;
            window.win0H = 0;
            lighting.rows[row].back = {InvalidLightingGroup, 0, 0, 0};
            depth.rows[row].backQ16 = 0;
            ++primaryHits;
        } else if (visible == 2) {
            window.winIn = 0x0038;
            window.win1H = 0;
            lighting.rows[row].front = {InvalidLightingGroup, 0, 0, 0};
            depth.rows[row].frontQ16 = 0;
            ++secondaryHits;
        } else {
            window.winIn = 0x0010;
            window.win0H = 0;
            window.win1H = 0;
            lighting.rows[row] = {{InvalidLightingGroup, 0, 0, 0},
                                  {InvalidLightingGroup, 0, 0, 0}};
            depth.rows[row] = {0, 0};
            ++emptyRows;
        }
    }
    diagnostics.primaryHits = primaryHits;
    diagnostics.secondaryHits = secondaryHits;
    diagnostics.emptyRows = emptyRows;
    diagnostics.compositionConflicts = compositionConflicts;
}

} // namespace
#endif


#if defined(SYS_GBA) && defined(SHOP_ELBOW) && !defined(SHOP_LONGPLAY)
__attribute__((target("thumb")))
#endif
GBA_OPTIMIZE("Os")
void World::Render(RenderFrame& frame, LightingFrame& lighting, MapDepthFrame& depth,
                   ObjFrame* objects, GeometryReuse* reuse, bool shadowsEnabled) {
    ++diagnostics.frame;
    diagnostics.currentSector = currentSector_;
    diagnostics.reserved = 0;
    diagnostics.verticalFov = camera.projection.verticalFov.raw();
    diagnostics.pitch = camera.projection.pitch.raw();
#ifdef SHOP_GAME
    if (objects) { objects->roomLighting=false; objects->wash=0; }
    if (objects && spritePlan.subject != InvalidMobjId &&
        shop::renderCorner(*this, frame, lighting, depth, *objects, shadowsEnabled)) {
        if (reuse) reuse->valid = false;
        objects->cycleTick = cycleTick_;
        return;
    }
#endif
#ifndef SHOP_LONGPLAY
    renderInspection(frame,lighting,depth,objects,reuse,shadowsEnabled);
#endif
}

#ifndef SHOP_LONGPLAY
// The folded game has already returned. The remaining camera setup and
// overlay dispatch run only once per inspection frame.
#if defined(SYS_GBA) && defined(SHOP_ELBOW)
GBA_COLD_CODE __attribute__((target("thumb"))) GBA_OPTIMIZE("Os")
#endif
void World::renderInspection(RenderFrame& frame, LightingFrame& lighting, MapDepthFrame& depth,
                             ObjFrame* objects, GeometryReuse* reuse, bool shadowsEnabled) {
    initializeFrameConstants(frame);
#if defined(SHOP_FOLDED) && defined(SHOP_GAME)
    Camera local = camera.reverse ? shop::reversed(camera) : camera;
    const auto& scene = local.reverse ? reverseView::map : level::runtime;
#else
    const auto& local = camera;
    const auto& scene = level::runtime;
#endif
    const int32_t probeY = camera.y.raw() + directionStep(camera.projection.forwardY);
    const int32_t probeZ = camera.z.raw() + (camera.reverse ? -1 : 1)*directionStep(camera.projection.forwardZ);
    if (!renderSectorCacheValid_ || probeY != renderProbeY_ || probeZ != renderProbeZ_ ||
        currentSector_ != renderProbeCurrentSector_) {
        const bsp::SectorId viewSector = locateSector(
            level::runtime, MapCoord::fromRaw(probeY), MapCoord::fromRaw(probeZ));
        renderSectorCache_ = viewSector != bsp::InvalidId && viewSector != currentSector_
                                 ? viewSector
                                 : currentSector_;
        renderProbeY_ = probeY;
        renderProbeZ_ = probeZ;
        renderProbeCurrentSector_ = currentSector_;
        renderSectorCacheValid_ = true;
    }
    bsp::SectorId renderSector = renderSectorCache_;
#if defined(SHOP_FOLDED) && defined(SHOP_GAME)
    if (local.reverse) renderSector = reverseView::room(renderSector);
#endif
    if (reuse && objects && reuse->valid && reuse->passage == camera.passage &&
        reuse->reverse == camera.reverse && reuse->sector == renderSector &&
        reuse->turnActorsOnly == turnActorsOnly &&
        reuse->x == camera.x.raw() && reuse->y == camera.y.raw() && reuse->z == camera.z.raw() &&
        reuse->stats.verticalFov == diagnostics.verticalFov &&
        reuse->stats.pitch == diagnostics.pitch) {
        diagnostics.primaryHits = reuse->stats.primaryHits;
        diagnostics.secondaryHits = reuse->stats.secondaryHits;
        diagnostics.emptyRows = reuse->stats.emptyRows;
        diagnostics.rejectedHits = reuse->stats.rejectedHits;
        diagnostics.compositionConflicts = reuse->stats.compositionConflicts;
        objects->matrixCount = reuse->wallMatrices;
    } else {
        renderCode::geometry();
        auto* background = objects;
        // The actor pass still uses the full depth and light rows. Closing
        // every entrance restricts it to the sector of the reference eye.
        if (turnActorsOnly && objects) {
            background = nullptr;
            objects->root = renderSector;
            objects->entryCount = objects->actorCount = objects->matrixCount = 0;
            objects->wallWordCount = objects->fragmentWords = objects->wallCycles = 0;
            objects->portal.view = PortalFrame::Empty;
            for (auto& entry : objects->entrances) entry = {};
        }
        diagnostics.rejectedHits = rasterizeView(scene, local, renderSector,
                                                 frame, lighting, depth, background);

        finishWindows(frame,lighting,depth,diagnostics);
        if (reuse) {
            if (objects) {
                *reuse = {true,           objects->matrixCount, renderSector, camera.x.raw(),
                          camera.y.raw(), camera.z.raw(),       diagnostics};
                reuse->passage = camera.passage;
                reuse->reverse = camera.reverse;
#if __has_include("turn_profile.hpp")
                reuse->turnActorsOnly = turnActorsOnly;
#endif
            } else
                reuse->valid = false;
        }
    }
    if (objects) {
        if constexpr (generated::assets::cycleIndex) objects->cycleTick = cycleTick_;
        renderCode::actors();
#ifdef TURN_CROWD
        auto plan = spritePlan;
        plan.history = &crowd;
        plan.turning = turnActorsOnly;
#else
        const auto& plan = spritePlan;
#endif
#if defined(SHOP_FOLDED) && defined(SHOP_GAME)
        const auto& pool = local.reverse ? shop::reversedActors(*this) : mobjs_;
#else
        const auto& pool = mobjs_;
#endif
        emitActors(scene, local, pool, frame, lighting, depth, *objects,
                   spriteDiagnostics, shadowsEnabled, plan);
    }
}
#endif
