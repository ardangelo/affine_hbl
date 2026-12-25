#pragma once

#include "Frame.hpp"
#include "Projection.hpp"
#include "Sprites.hpp"
#include "game/level/Sector.hpp"

#if __has_include("turn_profile.hpp")
#include "turn_profile.hpp"
#endif
#ifdef TURN_STAGED
struct DeferredView;
#endif
bool clipAffineRows(uint8_t& first, uint8_t& last,
                    int64_t intercept, int64_t step, bool strictPositive);
uint16_t rasterizeView(const bsp::MapData&, const Camera&, bsp::SectorId,
                       RenderFrame&, LightingFrame&, MapDepthFrame&,
#ifdef TURN_STAGED
                       ObjFrame* = nullptr, DeferredView* = nullptr);
#else
                       ObjFrame* = nullptr);
#endif

// One record per persistent frame set. Geometry no longer depends
// on actors. Rebuild only their OAM and tile suffix for a stationary eye.
struct GeometryReuse {
    bool valid = false;
    uint8_t wallMatrices;
    bsp::SectorId sector;
    int x, y, z;
    RendererDiagnostics stats;
    int8_t passage = -1;
    bool reverse = false;
#if __has_include("turn_profile.hpp")
    bool turnActorsOnly = false;
#else
    static constexpr bool turnActorsOnly = false;
#endif
};

struct PortalSpan {
    bsp::SidedefId surface = bsp::InvalidId;
    uint16_t first = 0, end = 0;
    // Nonempty after both adjacent rooms have committed their shared strip.
    uint8_t seamStart = 0, seamEnd = 0, wallStart = 0;
};

#ifdef TURN_STAGED
struct DeferredView {
    PortalSpan span;
    bsp::SectorId wallRoot;
};
#endif

void drawGraphPortals(ObjFrame&, const Camera&, const RenderFrame&);
void drawPortal(PortalFrame&, const Camera&, const PortalSpan&, RenderFrame&);
// A joined strip must fit completely before BG3 can be reassigned.
bool appendWalls(ObjFrame&, const Camera&, bsp::SectorId, const PortalSpan& = {});
