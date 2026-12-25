#pragma once
#include "Map.hpp"

namespace bsp {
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
             surface.vistaV + (surface.materialV1 - surface.materialV0) > 1024)))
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
                // The second layer names the forward view. The destination
                // may itself look into a third layer beyond this doorway.
                if (!side && (next.stackOffset >= map.layerStacks.count ||
                    map.layerStacks[next.stackOffset] != map.layerStacks[sector.stackOffset + 1]))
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
        const unsigned size = patch.size;
        if ((size != 8 && size != 16 && size != 32) ||
            patch.tileIndex + size * size / 64 > 1024 ||
            patch.pivotX > size || patch.pivotY > size ||
            patch.left >= patch.right || patch.top >= patch.bottom ||
            patch.right > size || patch.bottom > size)
            return false;
        const auto mask = (0xffffffffu >> (32 - patch.right)) & (0xffffffffu << patch.left);
        uint32_t used = 0;
        for (unsigned y = 0; y < size; ++y) {
            if ((y < patch.top || y >= patch.bottom) && patch.rows[y]) return false;
            used |= patch.rows[y];
        }
        if ((used & ~mask) || !(used & (1u << patch.left)) ||
            !(used & (1u << (patch.right - 1))) ||
            !patch.rows[patch.top] || !patch.rows[patch.bottom - 1]) return false;
    }
    for (uint16_t i = 0; i < map.spriteFrames.count; ++i) {
        const auto& frame = map.spriteFrames[i];
        if ((frame.patchCount != 1 && frame.patchCount != 8) ||
            (frame.mirrorMask >> frame.patchCount)) return false;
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
        if ((type.kind != ThingKind::Prop && type.kind != ThingKind::Enemy) ||
            type.sizeXQ8 <= 0 || type.sizeYQ8 <= 0 || type.spawnState >= map.spriteStates.count)
            return false;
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
