#pragma once

#include "Frame.hpp"
#include "Objects.hpp"
#include "game/play/Mobj.hpp"

struct Camera;

inline constexpr int32_t ObjNearDepthQ8 = 64;

struct ProjectedPoint {
    int32_t xQ8;
    int32_t yQ8;
    int32_t depthQ8;
};

struct SpriteDiagnostics {
    uint16_t activeMobjs;
    uint16_t visibleObjects;
    uint16_t visiblePrimitives;
    uint16_t droppedObjects;
    uint16_t maskedObjects;
    uint16_t admittedObjects, fragmentBytes, peakCycles;
    uint16_t lineDrops, tileDrops, entryDrops, matrixDrops;
    uint16_t matrices, entries, shadows;
};

static_assert(sizeof(SpriteDiagnostics) == 30);

bool projectWorldPoint(const Camera&, WorldX x, MapCoord y, MapCoord z, ProjectedPoint&);
uint8_t billboardRotation(const Camera&, const Mobj&);
void emitActors(const bsp::MapData&, const Camera&, const Mobj (&)[MaxMobjs], const RenderFrame&,
                const LightingFrame&, const MapDepthFrame&, ObjFrame&, SpriteDiagnostics&,
                bool shadows = true);
