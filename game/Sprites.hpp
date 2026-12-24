#pragma once

#include <cstddef>
#include <cstdint>

#include "BSP.hpp"
#include "math/Angle.hpp"
#include "math/Fp.hpp"

struct Camera;
struct RenderFrame;
struct LightingFrame;

using MobjId = uint8_t;
inline constexpr MobjId InvalidMobjId = 0xff;
inline constexpr uint8_t MaxMobjs = bsp::MaxMapThings;
inline constexpr uint8_t MaxObjEntries = 128;
inline constexpr uint8_t MaxObjAffineMatrices = 32;
inline constexpr uint16_t ObjScanlineCycles = 1210;
// A full strip uses three abutting squares. One intersects each row.
inline constexpr unsigned WallWordCapacity = 4 * 3 * 128;
inline constexpr unsigned FragmentWords = 1536;
inline constexpr uint16_t WallShadowColor = 0x0842;
inline constexpr int32_t ObjNearDepthQ8 = 64;

struct Mobj {
    WorldX x;
    MapCoord y, z;
    WorldX velocityX;
    MapCoord velocityY, velocityZ;
    bsp::ThingTypeId type;
    bsp::SpriteStateId state;
    bsp::SectorId sector;
    Angle facing{};
    uint8_t stateTics;
    uint8_t active;
};

struct ProjectedPoint {
    int32_t xQ8;
    int32_t yQ8;
    int32_t depthQ8;
};

struct ObjAffine {
    int16_t pa, pb, pc, pd;
};

struct OamEntry {
    uint16_t attr0, attr1, attr2;
    int16_t affine;
};

// One writable BG aperture shared by the two portal destinations. Stage
// its tiles alongside the OBJ page for the same frame, in EWRAM.
struct PortalFrame {
    uint16_t firstTile, tileCount;
    uint32_t words[48 * 16];
};

struct ObjFrame {
    OamEntry oam[MaxObjEntries];
    uint8_t actorCount, entryCount, matrixCount;
    uint16_t wallCycles; // Each abutting strip charges every row once.
    uint16_t wallWordCount, fragmentWords;
    uint32_t words[WallWordCapacity + FragmentWords];
    // One row interval per opening in the ordered Doorway chain.
    struct Entrance {
        uint8_t first, end;
        enum Route : uint8_t { Closed, Full, Front, Joined, Vista } route;
    } entrances[3];
    bsp::SectorId root;
    int jambRatio, jambStep;
    PortalFrame portal;
};

// GBA matrices are interleaved with attributes, independently of
// the order in which objects are selected on a scanline.
__attribute__((always_inline)) inline unsigned internMatrix(ObjFrame& frame, ObjAffine m) {
    for (unsigned i = 0; i < frame.matrixCount; ++i) {
        const auto* p = frame.oam + 4 * i;
        if (p[0].affine == m.pa && p[1].affine == m.pb && p[2].affine == m.pc &&
            p[3].affine == m.pd)
            return i;
    }
    if (frame.matrixCount == MaxObjAffineMatrices) return MaxObjAffineMatrices;
    const unsigned id = frame.matrixCount++;
    auto* p = frame.oam + 4 * id;
    p[0].affine = m.pa;
    p[1].affine = m.pb;
    p[2].affine = m.pc;
    p[3].affine = m.pd;
    return id;
}

inline void uploadOam(volatile uint16_t* dst, const ObjFrame& frame, unsigned previous) {
    const auto* src = reinterpret_cast<const uint16_t*>(frame.oam);
    const unsigned end = 4u * frame.entryCount;
    for (unsigned h = 0; h < end; ++h)
        dst[h] = src[h];
    for (unsigned h = end + 3; h < 16u * frame.matrixCount; h += 4)
        dst[h] = src[h];
    for (unsigned i = frame.entryCount; i < previous; ++i)
        dst[i * 4] = 0x0200;
}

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

struct MapDepthLine {
    int32_t frontQ16;
    int32_t backQ16;
};

struct MapDepthFrame {
    MapDepthLine rows[161];
};

static_assert(sizeof(OamEntry) == 8);
static_assert(offsetof(OamEntry, affine) == 6);
static_assert(sizeof(ObjAffine) == 8);
static_assert(sizeof(SpriteDiagnostics) == 30);
static_assert(sizeof(MapDepthFrame) == sizeof(MapDepthLine) * 161);

bool projectWorldPoint(const Camera&, WorldX x, MapCoord y, MapCoord z, ProjectedPoint&);
uint8_t billboardRotation(const Camera&, const Mobj&);
void emitActors(const bsp::MapData&, const Camera&, const Mobj (&)[MaxMobjs], const RenderFrame&,
                const LightingFrame&, const MapDepthFrame&, ObjFrame&, SpriteDiagnostics&,
                bool shadows = true);

struct PortalSpan {
    bsp::SidedefId surface = bsp::InvalidId;
    uint16_t first = 0, end = 0;
    // Nonempty after B and C have committed their shared strip.
    uint8_t seamStart = 0, seamEnd = 0, wallStart = 0;
};

void drawPortal(PortalFrame&, const Camera&, const PortalSpan&, RenderFrame&);
// A joined strip must fit completely before BG3 can be reassigned.
bool appendWalls(ObjFrame&, const Camera&, bsp::SectorId, const PortalSpan& = {});
