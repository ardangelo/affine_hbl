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
inline constexpr uint16_t MaxMapThings = 32;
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
enum class ThingKind : uint8_t { Billboard, Box };
struct SpritePatch {
    uint16_t tileIndex;
    uint8_t width;
    uint8_t height;
};
struct SpriteFrame {
    SpritePatchId patches[8];
    uint8_t patchCount;
    ThingKind kind;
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
    int16_t sizeZQ8;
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
    uint16_t reserved;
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

constexpr bool validRange(uint16_t offset, uint16_t count, uint16_t total) {
    return uint32_t(offset) + count <= total;
}
constexpr int64_t partitionCross(const BspNode& node, const Vertex& point) {
    return int64_t(node.dy) * (point.z - node.z) -
           int64_t(node.dz) * (point.y - node.y);
}
constexpr uint8_t countNodeVisits(const MapData& map, NodeId node, NodeId target,
                                  uint8_t depth) {
    if (node == InvalidId) return 0;
    if (node >= map.nodes.count || depth > 32) return 2;
    const auto& current = map.nodes[node];
    uint8_t count = node == target ? 1 : 0;
    count = uint8_t(count + countNodeVisits(map, current.front, target, uint8_t(depth + 1)));
    if (count > 1) return 2;
    count = uint8_t(count + countNodeVisits(map, current.back, target, uint8_t(depth + 1)));
    return count > 1 ? 2 : count;
}
constexpr bool subtreeOnSide(const MapData& map, NodeId child,
                             const BspNode& partition, bool front, uint8_t depth) {
    if (child == InvalidId) return true;
    if (child >= map.nodes.count || depth > 32) return false;
    const auto& node = map.nodes[child];
    if (!validRange(node.segOffset, node.segCount, map.segs.count)) return false;
    for (uint16_t i = 0; i < node.segCount; ++i) {
        const auto& seg = map.segs[uint16_t(node.segOffset + i)];
        if (seg.v0 >= map.vertices.count || seg.v1 >= map.vertices.count) return false;
        const int64_t side0 = partitionCross(partition, map.vertices[seg.v0]);
        const int64_t side1 = partitionCross(partition, map.vertices[seg.v1]);
        if (front ? (side0 > 0 || side1 > 0) : (side0 < 0 || side1 < 0))
            return false;
    }
    return subtreeOnSide(map, node.front, partition, front, uint8_t(depth + 1)) &&
           subtreeOnSide(map, node.back, partition, front, uint8_t(depth + 1));
}
constexpr bool validSpritePatchSize(uint8_t width, uint8_t height) {
    return (width == 8 && (height == 8 || height == 16 || height == 32)) ||
           (width == 16 && (height == 8 || height == 16 || height == 32)) ||
           (width == 32 && (height == 8 || height == 16 || height == 32 || height == 64)) ||
           (width == 64 && (height == 32 || height == 64));
}

constexpr bool sectorContains(const MapData& map, SectorId sectorId,
                              int32_t y, int32_t z) {
    if (sectorId >= map.sectors.count) return false;
    const Sector& sector = map.sectors[sectorId];
    bool inside = false;
    for (uint16_t edge = 0; edge < sector.polygonCount; ++edge) {
        const Vertex& a = map.vertices[map.sectorPolygonVertices[
            uint16_t(sector.polygonOffset + edge)]];
        const Vertex& b = map.vertices[map.sectorPolygonVertices[
            uint16_t(sector.polygonOffset + (edge + 1) % sector.polygonCount)]];
        const int64_t cross = int64_t(z - a.z) * (b.y - a.y) -
                              int64_t(y - a.y) * (b.z - a.z);
        if (cross == 0 && y >= (a.y < b.y ? a.y : b.y) &&
            y <= (a.y > b.y ? a.y : b.y) &&
            z >= (a.z < b.z ? a.z : b.z) &&
            z <= (a.z > b.z ? a.z : b.z))
            return true;
        if ((a.z > z) != (b.z > z)) {
            const int64_t lhs = int64_t(y - a.y) * (b.z - a.z);
            const int64_t rhs = int64_t(b.y - a.y) * (z - a.z);
            if ((b.z > a.z) ? lhs < rhs : lhs > rhs) inside = !inside;
        }
    }
    return inside;
}

constexpr bool validateMap(const MapData& map) {
    if (map.visibilityChains.count != map.sectorBoundaryLinedefs.count ||
        map.segs.count > MaxRenderSegments ||
        (map.nodes.count == 0) != (map.root == InvalidId))
        return false;
    if (map.root != InvalidId && map.root >= map.nodes.count) return false;
    for (uint16_t i = 0; i < map.linedefs.count; ++i) {
        const auto& line = map.linedefs[i];
        if (line.v0 >= map.vertices.count || line.v1 >= map.vertices.count) return false;
        if (!validRange(line.sidedefOffset, line.sidedefCount, map.sidedefs.count)) return false;
    }
    for (uint16_t i = 0; i < map.sidedefs.count; ++i) {
        const auto& side = map.sidedefs[i];
        if (side.linedef >= map.linedefs.count || side.layer >= map.layers.count ||
            side.material >= map.materials.count || side.side > 1) return false;
    }
    if (map.renderSurfaces.count != map.sidedefs.count) return false;
    for (uint16_t i = 0; i < map.renderSurfaces.count; ++i) {
        const auto& surface = map.renderSurfaces[i];
        if (surface.layer >= map.layers.count || surface.side > 1 ||
            surface.lightingGroup >= LightingGroupCount ||
            surface.layer != map.sidedefs[i].layer ||
            surface.side != map.sidedefs[i].side ||
            surface.xLeftQ8 >= surface.xRightQ8 ||
            surface.texelsPerUnitQ8 <= 0 ||
            surface.materialV0 >= surface.materialV1 ||
            (surface.vistaV != InvalidId && (surface.vistaV % 8 != 0 ||
             surface.vistaV + 3 * (surface.materialV1 - surface.materialV0) > 1024)))
            return false;
    }
    for (uint16_t i = 0; i < map.segs.count; ++i) {
        const auto& seg = map.segs[i];
        if (seg.v0 >= map.vertices.count || seg.v1 >= map.vertices.count ||
            seg.linedef >= map.linedefs.count || seg.authoredOrder >= map.segs.count)
            return false;
        uint16_t owners = 0, authoredOwners = 0;
        for (uint16_t nodeId = 0; nodeId < map.nodes.count; ++nodeId) {
            const auto& node = map.nodes[nodeId];
            if (i >= node.segOffset && i < uint32_t(node.segOffset) + node.segCount)
                ++owners;
        }
        for (uint16_t other = 0; other < map.segs.count; ++other)
            if (map.segs[other].authoredOrder == seg.authoredOrder) ++authoredOwners;
        if (owners != 1 || authoredOwners != 1) return false;
    }
    for (uint16_t i = 0; i < map.nodes.count; ++i) {
        const auto& node = map.nodes[i];
        if (node.segCount == 0 || !validRange(node.segOffset, node.segCount, map.segs.count) ||
            (node.front != InvalidId && node.front >= map.nodes.count) ||
            (node.back != InvalidId && node.back >= map.nodes.count) ||
            (node.dy == 0 && node.dz == 0))
            return false;
        for (uint16_t offset = 0; offset < node.segCount; ++offset) {
            const auto& seg = map.segs[uint16_t(node.segOffset + offset)];
            if (partitionCross(node, map.vertices[seg.v0]) != 0 ||
                partitionCross(node, map.vertices[seg.v1]) != 0)
                return false;
        }
        if (countNodeVisits(map, map.root, i, 1) != 1 ||
            !subtreeOnSide(map, node.front, node, true, 1) ||
            !subtreeOnSide(map, node.back, node, false, 1))
            return false;
    }
    for (uint16_t i = 0; i < map.sectors.count; ++i) {
        const auto& sector = map.sectors[i];
        if (sector.opening != InvalidId) {
            if (sector.opening >= map.openings.count) return false;
            const auto& aperture = map.openings[sector.opening];
            if (aperture.linedef >= map.linedefs.count || aperture.next >= map.sectors.count ||
                aperture.startZ >= aperture.z || aperture.next == i) return false;
            const auto& line = map.linedefs[aperture.linedef];
            if (!((line.frontSector == i && line.backSector == aperture.next) ||
                  (line.backSector == i && line.frontSector == aperture.next)) ||
                map.vertices[line.v0].z != aperture.z || map.vertices[line.v1].z != aperture.z)
                return false;
        }
        if (sector.lightLevel > 31 || sector.polygonCount < 3 ||
            sector.polygonCount > MaxSectorBoundaryEdges ||
            !validRange(sector.polygonOffset, sector.polygonCount, map.sectorPolygonVertices.count) ||
            !validRange(sector.polygonOffset, sector.polygonCount, map.sectorBoundaryLinedefs.count) ||
            !validRange(sector.stackOffset, sector.stackCount, map.layerStacks.count) ||
            sector.stackCount < 1 || sector.stackCount > 2)
            return false;
        for (uint16_t edge = 0; edge < sector.polygonCount; ++edge) {
            const uint16_t offset = uint16_t(sector.polygonOffset + edge);
            const VertexId start = map.sectorPolygonVertices[offset];
            const VertexId end = map.sectorPolygonVertices[uint16_t(
                sector.polygonOffset + (edge + 1) % sector.polygonCount)];
            const LinedefId lineId = map.sectorBoundaryLinedefs[offset];
            if (start >= map.vertices.count || end >= map.vertices.count ||
                lineId >= map.linedefs.count)
                return false;
            const auto& line = map.linedefs[lineId];
            if (!((line.v0 == start && line.v1 == end) ||
                  (line.v0 == end && line.v1 == start)) ||
                (line.frontSector != i && line.backSector != i))
                return false;
            for (uint16_t previous = 0; previous < edge; ++previous)
                if (map.sectorBoundaryLinedefs[
                        uint16_t(sector.polygonOffset + previous)] == lineId)
                    return false;
        }
        for (uint16_t index = 0; index < sector.polygonCount; ++index) {
            const auto offset = uint16_t(sector.polygonOffset + index);
            const auto& edge = map.visibilityChains[offset];
            if (index && edge.farZ > map.visibilityChains[offset - 1].farZ) return false;
            bool found = false;
            for (uint16_t j = 0; j < sector.polygonCount; ++j) {
                const auto pos = uint16_t(sector.polygonOffset + j);
                if (map.sectorBoundaryLinedefs[pos] == edge.linedef) found = true;
                if (j < index && map.visibilityChains[pos].linedef == edge.linedef) return false;
            }
            if (!found) return false;
            const auto& line = map.linedefs[edge.linedef];
            const auto& a = map.vertices[line.v0];
            const auto& b = map.vertices[line.v1];
            const bool side = line.frontSector != i;
            if (edge.farZ != (a.z > b.z ? a.z : b.z) ||
                edge.dy != b.y - a.y || edge.dz != b.z - a.z ||
                edge.destination != (side ? line.frontSector : line.backSector)) return false;
            const auto layer = map.layerStacks[sector.stackOffset];
            SidedefId expected = InvalidId;
            for (uint16_t j = line.sidedefOffset; j < line.sidedefOffset + line.sidedefCount; ++j)
                if (map.sidedefs[j].side == side && map.sidedefs[j].layer == layer)
                    expected = j;
            if (expected != edge.surface) return false;
            if (edge.destination != InvalidId && edge.destination != i) {
                if (sector.stackCount != 2 || edge.destination >= map.sectors.count) return false;
                const auto& next = map.sectors[edge.destination];
                if (next.stackOffset >= map.layerStacks.count ||
                    map.layerStacks[next.stackOffset] != map.layerStacks[sector.stackOffset + 1])
                    return false;
            }
        }
        for (uint8_t layer = 0; layer < sector.stackCount; ++layer) {
            const LayerId id = map.layerStacks[uint16_t(sector.stackOffset + layer)];
            if (id >= map.layers.count) return false;
            for (uint8_t previous = 0; previous < layer; ++previous)
                if (map.layerStacks[uint16_t(sector.stackOffset + previous)] == id) return false;
        }
    }
    for (uint16_t i = 0; i < map.spritePatches.count; ++i) {
        const auto& patch = map.spritePatches[i];
        const uint16_t tileCount = uint16_t(patch.width / 8u) *
                                   uint16_t(patch.height / 8u);
        if (!validSpritePatchSize(patch.width, patch.height) ||
            uint32_t(patch.tileIndex) + tileCount > 1024u)
            return false;
    }
    for (uint16_t i = 0; i < map.spriteFrames.count; ++i) {
        const auto& frame = map.spriteFrames[i];
        const bool billboard = frame.kind == ThingKind::Billboard;
        const bool box = frame.kind == ThingKind::Box;
        if ((!billboard && !box) ||
            (billboard && frame.patchCount != 1 && frame.patchCount != 8) ||
            (box && frame.patchCount != 6))
            return false;
        for (uint8_t patch = 0; patch < frame.patchCount; ++patch)
            if (frame.patches[patch] >= map.spritePatches.count) return false;
    }
    for (uint16_t i = 0; i < map.spriteStates.count; ++i) {
        const auto& state = map.spriteStates[i];
        if (state.frame >= map.spriteFrames.count ||
            state.next >= map.spriteStates.count)
            return false;
    }
    for (uint16_t i = 0; i < map.thingTypes.count; ++i) {
        const auto& type = map.thingTypes[i];
        const bool billboard = type.kind == ThingKind::Billboard;
        const bool box = type.kind == ThingKind::Box;
        if ((!billboard && !box) || type.sizeXQ8 <= 0 || type.sizeYQ8 <= 0 ||
            (billboard && type.sizeZQ8 != 0) || (box && type.sizeZQ8 <= 0) ||
            type.spawnState >= map.spriteStates.count)
            return false;
        SpriteStateId state = type.spawnState;
        for (uint16_t step = 0; step < map.spriteStates.count; ++step) {
            if (state >= map.spriteStates.count) return false;
            const auto& item = map.spriteStates[state];
            if (item.frame >= map.spriteFrames.count ||
                map.spriteFrames[item.frame].kind != type.kind)
                return false;
            state = item.next;
        }
    }
    if (map.mapThings.count > MaxMapThings) return false;
    for (uint16_t i = 0; i < map.mapThings.count; ++i) {
        const auto& thing = map.mapThings[i];
        if (thing.type >= map.thingTypes.count ||
            thing.sector >= map.sectors.count ||
            !sectorContains(map, thing.sector, thing.yQ8, thing.zQ8))
            return false;
        uint16_t owners = 0;
        for (SectorId sector = 0; sector < map.sectors.count; ++sector)
            if (sectorContains(map, sector, thing.yQ8, thing.zQ8)) ++owners;
        if (owners != 1) return false;
    }
    return true;
}

static_assert(std::is_trivially_copyable<MapData>::value, "generated map ABI is POD");
} // namespace bsp
