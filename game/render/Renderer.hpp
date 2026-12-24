#pragma once

#include "Frame.hpp"
#include "Projection.hpp"
#include "Sprites.hpp"
#include "game/level/Sector.hpp"

bool clipAffineRows(uint8_t& first, uint8_t& last,
                    int64_t intercept, int64_t step, bool strictPositive);
uint16_t rasterizeView(const bsp::MapData&, const Camera&, bsp::SectorId,
                       RenderFrame&, LightingFrame&, MapDepthFrame&, ObjFrame* = nullptr);
struct RendererDiagnostics {
    uint16_t frame;
    uint16_t currentSector;
    uint16_t primaryHits;
    uint16_t secondaryHits;
    uint16_t emptyRows;
    uint16_t rejectedHits;
    uint16_t compositionConflicts;
    uint16_t stackTransitions;
    uint16_t verticalFov;
    int16_t pitch;
    uint16_t reserved;
};
static_assert(sizeof(RendererDiagnostics) == 22);

// One record per persistent frame set. Geometry no longer depends
// on actors. Rebuild only their OAM and tile suffix for a stationary eye.
struct GeometryReuse {
    bool valid = false;
    uint8_t wallMatrices;
    bsp::SectorId sector;
    int x, y, z;
    RendererDiagnostics stats;
};

struct PortalSpan {
    bsp::SidedefId surface = bsp::InvalidId;
    uint16_t first = 0, end = 0;
    // Nonempty after B and C have committed their shared strip.
    uint8_t seamStart = 0, seamEnd = 0, wallStart = 0;
};

void drawPortal(PortalFrame&, const Camera&, const PortalSpan&, RenderFrame&);
// A joined strip must fit completely before BG3 can be reassigned.
bool appendWalls(ObjFrame&, const Camera&, bsp::SectorId, const PortalSpan& = {});
