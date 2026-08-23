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
using SubsectorId = uint16_t;
using SectorId = uint16_t;
using LayerId = uint16_t;
inline constexpr uint16_t InvalidId = 0xffffu;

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
struct Seg {
    VertexId v0, v1;
    LinedefId linedef;
    uint16_t reserved;
    int32_t textureV0, textureV1;
};
struct ChildRef {
    uint16_t raw{0x8000u};
    constexpr bool isSubsector() const { return (raw & 0x8000u) != 0; }
    constexpr uint16_t index() const { return raw & 0x7fffu; }
    static constexpr ChildRef node(NodeId id) { return ChildRef{id}; }
    static constexpr ChildRef subsector(SubsectorId id) { return ChildRef{uint16_t(0x8000u | id)}; }
};
struct BspNode {
    int32_t y, z, dy, dz;
    uint16_t segOffset, segCount;
    ChildRef front, back;
};
struct Subsector { SectorId sector; uint16_t stackOffset; uint8_t stackCount; uint8_t reserved; };
struct Sector {
    uint32_t stableId;
    uint16_t polygonOffset, polygonCount;
    uint16_t stackOffset;
    uint8_t stackCount;
    uint8_t reserved;
};
struct Spawn { int32_t x, y, z; int16_t pitch; uint16_t fov; SectorId sector; };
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
    Span<Seg> segs;
    Span<BspNode> nodes;
    Span<Subsector> subsectors;
    Span<Sector> sectors;
    Span<VertexId> sectorPolygonVertices;
    Span<LayerId> layerStacks;
    Span<Spawn> spawns;
    Span<Probe> probes;
    ChildRef root;
    uint32_t assetHash;
};

constexpr bool validRange(uint16_t offset, uint16_t count, uint16_t total) {
    return uint32_t(offset) + count <= total;
}
constexpr bool validateMap(const MapData& map) {
    if (map.nodes.count > 32767 || map.subsectors.count > 32767) return false;
    if (!map.root.isSubsector() && map.root.index() >= map.nodes.count) return false;
    if (map.root.isSubsector() && map.root.index() >= map.subsectors.count) return false;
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
    for (uint16_t i = 0; i < map.nodes.count; ++i) {
        const auto& node = map.nodes[i];
        if (!validRange(node.segOffset, node.segCount, map.segs.count)) return false;
        if ((node.front.isSubsector() ? node.front.index() >= map.subsectors.count
                                      : node.front.index() >= map.nodes.count) ||
            (node.back.isSubsector() ? node.back.index() >= map.subsectors.count
                                     : node.back.index() >= map.nodes.count)) return false;
    }
    for (uint16_t i = 0; i < map.sectors.count; ++i) {
        const auto& sector = map.sectors[i];
        if (!validRange(sector.polygonOffset, sector.polygonCount, map.sectorPolygonVertices.count) ||
            !validRange(sector.stackOffset, sector.stackCount, map.layerStacks.count)) return false;
    }
    return true;
}

static_assert(std::is_trivially_copyable<MapData>::value, "generated map ABI is POD");
} // namespace bsp
