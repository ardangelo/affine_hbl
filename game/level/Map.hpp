#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "math/Fp.hpp"

namespace bsp {
using VertexId = uint16_t;
using MaterialId = uint16_t;
using LinedefId = uint16_t;
using SidedefId = uint16_t;
using SegId = uint16_t;
using NodeId = uint16_t;
using SectorId = uint16_t;
using LayerId = uint16_t;
using SpritePatchId = uint16_t;
using SpriteFrameId = uint16_t;
using SpriteStateId = uint16_t;
using ThingTypeId = uint16_t;
inline constexpr uint16_t InvalidId = 0xffffu;
inline constexpr uint16_t MaxRenderSegments = 64;
inline constexpr uint16_t MaxSectorBoundaryEdges = 16;
#ifdef SHOP_LONGPLAY
// All three live guards and the player. Offscreen opponents persist in Status.
inline constexpr uint16_t MaxMapThings = 4;
#else
inline constexpr uint16_t MaxMapThings = 32;
#endif
enum class LightingGroup : uint8_t {
    Horizontal = 0,
    Ambient = 1,
    Count = 2,
};
inline constexpr uint8_t LightingGroupCount = uint8_t(LightingGroup::Count);

template<class T>
struct Span {
    const T* data{};
    uint16_t count{};
    constexpr const T& operator[](uint16_t index) const { return data[index]; }
    constexpr const T* begin() const { return data; }
    constexpr const T* end() const { return data + count; }
    constexpr uint16_t size() const { return count; }
};

struct Vertex { int32_t y, z; };
struct Material { uint32_t stableId; uint16_t u0, v0, u1, v1; };
struct Layer { uint32_t stableId; int32_t xOffset, xWidth, texelsPerUnit; };
struct AuthoredLinedef { uint32_t stableId; LinedefId canonical; };
struct Linedef {
    VertexId v0, v1;
    SectorId frontSector, backSector;
    uint16_t sidedefOffset;
    uint8_t sidedefCount;
    uint8_t reserved;
    uint32_t stableId;
};
struct Sidedef {
    LinedefId linedef;
    LayerId layer;
    MaterialId material;
    uint8_t side;
    uint8_t reserved;
    int32_t textureV0, textureV1;
    uint32_t stableId;
};
struct RenderSurface {
    LayerId layer;
    uint8_t side;
    uint8_t lightingGroup;
    int16_t xLeftQ8;
    int16_t xRightQ8;
    int16_t texelsPerUnitQ8;
    uint16_t materialU0;
    uint16_t materialV0;
    uint16_t materialV1;
    uint16_t vistaV;
    int32_t textureV0Q8;
    int32_t textureVDeltaQ8;
};
// Indexed by the same sector range as the polygon, in descending far-Z order.
struct ChainEdge {
    int32_t farZ, dy, dz;
    LinedefId linedef;
    SidedefId surface;
    SectorId destination;
};
struct Seg {
    VertexId v0, v1;
    LinedefId linedef;
    uint16_t authoredOrder;
    int32_t textureV0, textureV1;
};
struct BspNode {
    int32_t y, z;
    int16_t dy, dz;
    uint16_t segOffset;
    uint8_t segCount;
    uint8_t reserved;
    NodeId front, back;
};
// Approach masks use bit 0 for lower Z and bit 1 for higher Z.
struct Cover {
    LinedefId tread;
    uint8_t coverSides, vaultSides;
    uint16_t approach, landing;
};
struct Opening {
    LinedefId linedef;
    SectorId next;
    int32_t startZ, z, left, right, bottom, top;
};
struct Sector {
    uint32_t stableId;
    uint16_t polygonOffset, polygonCount;
    uint16_t stackOffset;
    uint8_t stackCount;
    uint8_t lightLevel;
    uint16_t opening;
};
struct Spawn { int32_t x, y, z; int16_t pitch; uint16_t fov; SectorId sector; };
enum class ThingKind : uint8_t { Prop, Enemy };
struct SpritePatch {
    uint16_t tileIndex;
    uint8_t size, pivotX, pivotY;
    uint8_t left, top, right, bottom;
    uint32_t rows[32];
};
struct SpriteFrame {
    SpritePatchId patches[8];
    uint8_t patchCount, mirrorMask;
};
struct SpriteState {
    SpriteFrameId frame;
    SpriteStateId next;
    uint8_t tics;
    uint8_t reserved;
};
struct ThingType {
    uint32_t stableId;
    int16_t sizeXQ8;
    int16_t sizeYQ8;
    SpriteStateId spawnState;
    ThingKind kind;
    uint8_t reserved;
};
struct MapThing {
    uint32_t stableId;
    int32_t xQ8;
    int32_t yQ8;
    int32_t zQ8;
    int16_t velocityXQ8;
    int16_t velocityYQ8;
    int16_t velocityZQ8;
    ThingTypeId type;
    uint16_t angle;
    SectorId sector;
    uint16_t patrolHalfQ8;
};
struct Probe {
    int32_t x, y, z;
    SectorId expectSector;
    LinedefId connection;
    uint8_t connectionSide;
    uint8_t reserved;
};

struct MapData {
    Span<Vertex> vertices;
    Span<Material> materials;
    Span<Layer> layers;
    Span<AuthoredLinedef> authoredLinedefs;
    Span<Linedef> linedefs;
    Span<Sidedef> sidedefs;
    Span<RenderSurface> renderSurfaces;
    Span<Seg> segs;
    Span<BspNode> nodes;
    Span<Sector> sectors;
    Span<VertexId> sectorPolygonVertices;
    Span<LinedefId> sectorBoundaryLinedefs;
    Span<ChainEdge> visibilityChains;
    Span<Opening> openings;
    Span<LayerId> layerStacks;
    Span<Spawn> spawns;
    Span<SpritePatch> spritePatches;
    Span<SpriteFrame> spriteFrames;
    Span<SpriteState> spriteStates;
    Span<ThingType> thingTypes;
    Span<MapThing> mapThings;
    Span<Probe> probes;
    NodeId root;
    uint32_t assetHash;
};

// Keep the full authoring graph for constexpr validation and tooling.
// Only the compiled boundaries, chains and gameplay tables need to link.
#ifdef SHOP_LONGPLAY
extern "C" const SpritePatch longplayPatches[];
static_assert(sizeof(SpritePatch)==140 && offsetof(SpritePatch, rows)==12);
#endif
constexpr MapData runtimeMap(MapData data) {
#ifdef SHOP_LONGPLAY
    data.renderSurfaces = {};
    data.spritePatches.data = longplayPatches;
#endif
    data.materials = {};
    data.sidedefs = {};
    data.authoredLinedefs = {};
    data.segs = {};
    data.nodes = {};
    data.probes = {};
    data.root = InvalidId;
    return data;
}

} // namespace bsp
