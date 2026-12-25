#pragma once
#include "Level.hpp"

#ifdef SHOP_FOLDED
// The presentation coordinate system always looks along increasing Z.
// Rotate XZ about the origin and renumber the linear chain in viewing order.
// Keep all line, vertex, texture and sector polygon indices in the original BSP.
namespace reverseView {
constexpr unsigned room(unsigned id) { return profile::rooms-1-id; }
constexpr unsigned gate(unsigned id) { return profile::gates-1-id; }

struct Tables {
    bsp::Vertex vertices[level::runtime.vertices.count]{};
    bsp::ChainEdge chains[level::runtime.visibilityChains.count]{};
    bsp::Sector sectors[profile::rooms]{};
    bsp::Opening openings[profile::gates]{};
    bsp::LayerId stacks[profile::rooms*2]{};
    bsp::LinedefId ends[profile::rooms]{};

    constexpr Tables() {
        const auto& map = level::runtime;
        for (unsigned i=0; i<map.vertices.count; ++i)
            vertices[i] = {map.vertices[i].y,-map.vertices[i].z};
        for (unsigned i=0; i<profile::gates; ++i) {
            auto& g = openings[i];
            g = map.openings[gate(i)];
            g.next = i+1;
            g.z = -g.z;
            g.startZ = -profile::ends[room(i)];
        }
        for (unsigned i=0; i<profile::rooms; ++i) {
            auto& s = sectors[i];
            s = map.sectors[room(i)];
            s.opening = i<profile::gates ? i : bsp::InvalidId;
            s.stackOffset = 2*i;
            s.stackCount = i<profile::gates ? 2 : 1;
            for (unsigned k=0; k<s.stackCount; ++k)
                stacks[2*i+k] = map.layerStacks[map.sectors[room(i+k)].stackOffset];
            auto* dst = chains+s.polygonOffset;
            for (unsigned j=0; j<s.polygonCount; ++j) {
                auto e = map.visibilityChains[s.polygonOffset+j];
                const auto& l = map.linedefs[e.linedef];
                int a = vertices[l.v0].z, b = vertices[l.v1].z;
                e.farZ = a>b ? a : b;
                e.dz = -e.dz;
                if (e.destination != bsp::InvalidId) e.destination = room(e.destination);
                if (a==b && a==-(room(i) ? profile::ends[room(i)-1] : profile::firstZ)) {
                    ends[i] = e.linedef;
                    // Use the same physical cutout on both sides of a door.
                    e.surface = i<profile::gates ? l.sidedefOffset : profile::surface;
                }
                unsigned k = j;
                while (k && dst[k-1].farZ < e.farZ) {
                    dst[k] = dst[k-1];
                    --k;
                }
                dst[k] = e;
            }
        }
    }
};
inline constexpr Tables tables{};
inline constexpr auto map = [] {
    auto m = level::runtime;
    m.vertices.data = tables.vertices;
    m.visibilityChains.data = tables.chains;
    m.sectors.data = tables.sectors;
    m.openings.data = tables.openings;
    m.layerStacks.data = tables.stacks;
    return m;
}();
}
#endif
