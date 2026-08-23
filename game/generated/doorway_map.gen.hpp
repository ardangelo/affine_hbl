#pragma once
#include "game/BSP.hpp"

namespace generated::doorway {
inline constexpr bsp::Vertex vertices[] = {
    {-2048, 0},
    {2048, 0},
    {2048, 4096},
    {-2048, 4096},
    {2048, 8192},
    {-2048, 8192},
};
inline constexpr bsp::Material materials[] = {
    {2804296981u, 0, 0, 64, 64},
    {3102149661u, 64, 0, 128, 64},
    {2696724712u, 128, 0, 192, 8},
};
inline constexpr bsp::Layer layers[] = {
    {1087292384u, -2048, 4096, 1024},
    {1137625241u, -2048, 4096, 1024},
};
inline constexpr bsp::AuthoredLinedef authored[] = {
    {3059332452u, 0},
    {1346279838u, 1},
    {1618132356u, 2},
    {1199725620u, 3},
    {2653364037u, 4},
    {2279495483u, 5},
    {171299343u, 6},
};
inline constexpr bsp::Linedef linedefs[] = {
    {1, 0, 0, 65535, 0, 2, 0, 3059332452u},
    {2, 1, 0, 65535, 2, 2, 0, 1346279838u},
    {3, 2, 0, 1, 4, 2, 0, 1618132356u},
    {0, 3, 0, 65535, 6, 2, 0, 1199725620u},
    {4, 2, 1, 65535, 8, 2, 0, 2653364037u},
    {5, 4, 1, 65535, 10, 2, 0, 2279495483u},
    {3, 5, 1, 65535, 12, 2, 0, 171299343u},
};
inline constexpr bsp::Sidedef sidedefs[] = {
    {0, 0, 0, 0, 0, 0, 16384, 1300080752u},
    {0, 1, 0, 0, 0, 0, 16384, 1350413609u},
    {1, 0, 1, 0, 0, 0, 16384, 567835046u},
    {1, 1, 1, 0, 0, 0, 16384, 551057427u},
    {2, 0, 2, 0, 0, 0, 2048, 2110930320u},
    {2, 0, 2, 1, 0, 0, 2048, 1340177700u},
    {3, 0, 1, 0, 0, 0, 16384, 1498196288u},
    {3, 1, 1, 0, 0, 0, 16384, 1548529145u},
    {4, 0, 1, 0, 0, 0, 16384, 1224988289u},
    {4, 1, 1, 0, 0, 0, 16384, 1174655432u},
    {5, 0, 0, 0, 0, 0, 16384, 2362362563u},
    {5, 1, 0, 0, 0, 0, 16384, 2379140182u},
    {6, 0, 1, 0, 0, 0, 16384, 1713751775u},
    {6, 1, 1, 0, 0, 0, 16384, 1730529394u},
};
inline constexpr bsp::Seg segs[] = {
    {1, 0, 0, 0, 0, 16384},
    {2, 1, 1, 0, 0, 16384},
    {3, 2, 2, 0, 0, 2048},
    {0, 3, 3, 0, 0, 16384},
    {4, 2, 4, 0, 0, 16384},
    {5, 4, 5, 0, 0, 16384},
    {3, 5, 6, 0, 0, 16384},
};
inline constexpr bsp::BspNode nodes[] = {
    {2048, 0, -4096, 0, 0, 1, {1}, {1}},
    {2048, 4096, 0, -4096, 1, 1, {2}, {2}},
    {-2048, 4096, 4096, 0, 2, 1, {3}, {3}},
    {-2048, 0, 0, 4096, 3, 1, {4}, {4}},
    {2048, 8192, 0, -4096, 4, 1, {5}, {5}},
    {-2048, 8192, 4096, 0, 5, 1, {6}, {6}},
    {-2048, 4096, 0, 4096, 6, 1, {32770}, {32770}},
};
inline constexpr bsp::Subsector subsectors[] = {
    {0, 0, 2, 0},
    {1, 2, 2, 0},
    {65535, 4, 0, 0},
};
inline constexpr bsp::Sector sectors[] = {
    {3289118412u, 0, 4, 0, 2, 0},
    {3339451269u, 4, 4, 2, 2, 0},
};
inline constexpr bsp::VertexId polygonVertices[] = {
    0,
    1,
    2,
    3,
    3,
    2,
    4,
    5,
};
inline constexpr bsp::LayerId stacks[] = {
    0,
    1,
    1,
    0,
};
inline constexpr bsp::Spawn spawns[] = {
    {0, 0, 1024, 0, 10923, 0},
};
inline constexpr bsp::Probe probes[] = {
    {0, 0, 3072, 0, 2, 0, 0},
    {0, 0, 5120, 1, 2, 1, 0},
};
inline constexpr bsp::MapData map = {{vertices, 6}, {materials, 3}, {layers, 2}, {authored, 7}, {linedefs, 7}, {sidedefs, 14}, {segs, 7}, {nodes, 7}, {subsectors, 3}, {sectors, 2}, {polygonVertices, 8}, {stacks, 4}, {spawns, 1}, {probes, 2}, {0}, 0x7bf5a37fu};
static_assert(bsp::validateMap(map), "invalid generated map");
}
