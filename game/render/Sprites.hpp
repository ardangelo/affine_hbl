#pragma once

#include "game/generated/diagnostics.gen.hpp"
#include "Frame.hpp"
#include "Objects.hpp"
#include "game/play/Mobj.hpp"

struct Camera;

// Reserve space for a presentation overlay. These two slots get first
// choice of resources, but still participate in normal depth ordering.
struct SpritePlan {
    MobjId subject = InvalidMobjId, focus = InvalidMobjId;
    uint8_t overlayEntries = 0;
    uint16_t overlayCycles = 0;
    int16_t subjectLiftQ8 = 0; // Bottom of a cropped pose relative to the feet.
};

inline constexpr int32_t ObjNearDepthQ8 = 64;

struct ProjectedPoint {
    int32_t xQ8;
    int32_t yQ8;
    int32_t depthQ8;
};

bool projectWorldPoint(const Camera&, WorldX x, MapCoord y, MapCoord z, ProjectedPoint&);
uint8_t billboardRotation(const Camera&, const Mobj&);
void emitActors(const bsp::MapData&, const Camera&, const Mobj (&)[MaxMobjs], const RenderFrame&,
                const LightingFrame&, const MapDepthFrame&, ObjFrame&, SpriteDiagnostics&,
                bool shadows = true, SpritePlan plan = {});
