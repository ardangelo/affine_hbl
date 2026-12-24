#pragma once

#include <cstddef>
#include <cstdint>

#include "BSP.hpp"
#include "math/Angle.hpp"
#include "math/Fp.hpp"

struct Camera;
struct RenderFrame;

using MobjId = uint8_t;
inline constexpr MobjId InvalidMobjId = 0xff;
inline constexpr uint8_t MaxMobjs = bsp::MaxMapThings;
inline constexpr uint8_t MaxVisiblePrimitives = 32;
inline constexpr uint8_t MaxObjEntries = 128;
inline constexpr uint8_t MaxObjAffineMatrices = 32;
inline constexpr uint16_t ObjScanlineCycles = 1210;
// A full strip uses three abutting squares. One intersects each row.
inline constexpr unsigned WallWordCapacity = 4 * 3 * 128;
inline constexpr unsigned WallSlots = 6;
inline constexpr unsigned WallCycles = 2 * (10 + 2 * 64);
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

struct ObjPrimitiveMeta {
    int32_t lambdaQ16;
    int32_t centerXQ8;
    int32_t centerYQ8;
    uint8_t entryIndex;
    uint8_t reserved[3];
};

// One writable BG aperture shared by the two portal destinations. Stage
// its tiles alongside the OBJ page for the same frame, in EWRAM.
struct PortalFrame {
    uint16_t firstTile, tileCount;
    uint32_t words[48 * 16];
};

struct ObjFrame {
    OamEntry oam[MaxObjEntries];
    ObjPrimitiveMeta primitives[MaxVisiblePrimitives];
    uint8_t primitiveCount;  // Actor primitives requiring a depth test.
    uint8_t matrixCount;     // One matrix per entry, including room planes and side walls.
    uint16_t spriteCycleBound;
    uint32_t wallWordCount;
    uint32_t wallWords[WallWordCapacity];
    PortalFrame portal;
};

struct SpriteDiagnostics {
    uint16_t activeMobjs;
    uint16_t visibleObjects;
    uint16_t visiblePrimitives;
    uint16_t droppedObjects;
    uint16_t clippedPrimitives;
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
static_assert(sizeof(SpriteDiagnostics) == 10);
static_assert(sizeof(MapDepthFrame) == sizeof(MapDepthLine) * 161);

bool projectWorldPoint(const Camera&, WorldX x, MapCoord y, MapCoord z,
                       ProjectedPoint&);
uint8_t billboardRotation(const Camera&, const Mobj&);
void buildObjFrame(const bsp::MapData&, const Camera&,
                   const Mobj (&)[MaxMobjs], ObjFrame&, SpriteDiagnostics&);
void finalizeObjPriorities(const RenderFrame&, const MapDepthFrame&, ObjFrame&);

// Reserve the last layer during planning. It must be published after
// the sidewall strips so those strips occlude its overscan.
struct PortalBackdrop {
    OamEntry obj;
    int16_t pa, pd;
    void emit(ObjFrame&) const;
};

// BG3 can carry C directly while A remains on BG2. In this case C's
// sidewalls are required even if D's backdrop does not fit.
inline constexpr int JoinedBackdropCycles = 10 + 2 * 64;
struct PortalSpan {
    bsp::SidedefId surface = bsp::InvalidId;
    uint16_t first = 0, end = 0;
    bool thirdRoomOnBg = false;
    // Nonempty after B and C have committed their shared strip.
    uint8_t seamStart = 0, seamEnd = 0, wallStart = 0;
};

void drawPortal(PortalFrame&, const Camera&, const PortalSpan&, RenderFrame&, int32_t offset);
bool appendDoorJambs(ObjFrame&, const Camera&, const bsp::Opening& front,
                     const bsp::Opening& back, int first, int last);
bool appendPortalPlanes(ObjFrame&, const Camera&, const PortalSpan&, PortalBackdrop&);
// Returns true only when the live room and its walls fit together.
bool appendWalls(ObjFrame&, const Camera&, bsp::SectorId, const PortalSpan& = {});
