#pragma once
#include <cstdint>
namespace generated::profile {
inline constexpr int backdropRGB555 = 2114;
inline constexpr int nearBoost = 3;
inline constexpr int farSixteenths = 13;
inline constexpr int horizontalBoost = 2;
inline constexpr int fadeDistance = 32;
inline constexpr int shadowWeight = 10;
inline constexpr uint32_t hash = 2032082841u;
inline constexpr int actorBase = 11;
inline constexpr int texelShift = 6;
inline constexpr int gateBase = 1;
inline constexpr int trimV = 256;
inline constexpr int textureBytes = 8192;
inline constexpr int bandLow = 0;
inline constexpr int bandHigh = 0;
inline constexpr int rooms = 5;
inline constexpr int gates = 5;
inline constexpr int compact = 0;
inline constexpr int forks = 1;
inline constexpr int graphNested = 1;
inline constexpr int dynamicBanks = 1;
inline constexpr uint8_t gateSlots[] = {
    0, 0, 0, 0, 255,
};
constexpr unsigned gateSlot(unsigned room) {
    return compact ? room : gateSlots[room];
}
static_assert(dynamicBanks <= 4 && rooms <= 16, "published frame fields");
inline constexpr int packedFlats = 0;
inline constexpr int firstZ = 0;
inline constexpr int lastZ = 14336;
inline constexpr int vistaStart = 192;
inline constexpr uint8_t paletteLevels[] = {
    0, 0, 24, 26, 31, 22, 22, 0, 24, 30, 0, 0, 0, 0, 0, 0,
};
inline constexpr uint16_t endLines[] = {
    7, 14, 18, 21, 24,
};
inline constexpr int32_t ends[] = {
    4608, 9216, 10752, 10752, 14336,
};
struct Copy { unsigned offset, u, v, width, transpose, reverse, block; };
inline constexpr int copyCount = 0;
inline constexpr Copy copies[copyCount ? copyCount : 1] = {
};
struct Layout {
    int left, right, top, bottom;
    constexpr int width() const { return right - left; }
    constexpr int height() const { return bottom - top; }
    constexpr int tiles() const { return width() * height() / 64; }
};
inline constexpr Layout apertures[gates ? gates : 1] = {
    {24, 72, 0, 40},
    {328, 344, 0, 40},
    {136, 152, 0, 40},
    {400, 416, 0, 40},
    {448, 464, 0, 40},
};
inline constexpr Layout full{0, 0, 0, 0};
inline constexpr Layout terminal{0, 0, 0, 0};
inline constexpr Layout reduced{0, 0, 0, 0};
inline constexpr int surface = 29;
inline constexpr int nearTop = 18;
inline constexpr int nearBottom = 19;
inline constexpr int farTop = 18;
inline constexpr int farBottom = 19;
inline constexpr int exitSurface = 29;
inline constexpr int exitOpening = 3;
inline constexpr int terminalTop = 18;
inline constexpr int terminalBottom = 19;
inline constexpr int hasTerminal = 0;
inline constexpr int nested = 0;
inline constexpr int joined = 0;
inline constexpr int maxLateral = 2304;
inline constexpr int pitchLimit = 3072;
inline constexpr int jambOffset = 0;
inline constexpr int jambWidth = 0;
inline constexpr int jambMargin = 0;
inline constexpr int middleWidth = 32;
inline constexpr int middleOffset = 0;
inline constexpr int middleWall = 96;
inline constexpr int middleFlat = 128;
inline constexpr int lastWidth = 32;
inline constexpr int lastOffset = 0;
inline constexpr int lastWall = 96;
inline constexpr int lastFlat = 128;
inline constexpr int lastTop = 4352;
inline constexpr int lastExtent = 5120;
inline constexpr int sideHeight = 1;
inline constexpr int sideTop = 0;
inline constexpr uint8_t elevations[][2] = {
    {1, 3},
    {0, 2},
    {0, 2},
    {1, 3},
    {0, 2},
};
inline constexpr int streamSlots = 0;
struct FaceSource { uint16_t slot, inverseWidth, cells[3]; };
inline constexpr FaceSource sources[rooms] = {
    {},
    {},
    {},
    {},
    {},
};
inline constexpr uint16_t gateByLine[] = {
    65535, 65535, 65535, 65535, 65535, 65535, 65535, 0, 65535, 65535, 65535, 65535, 65535, 65535, 2, 1, 65535, 65535, 3, 65535, 65535, 4, 65535, 65535, 65535,
};
inline constexpr uint8_t exitCounts[] = {
    1, 2, 1, 1, 0,
};
struct Route { uint8_t root, destination, depth, path[3]; };
inline constexpr int routeCount = 11;
inline constexpr Route routes[routeCount ? routeCount : 1] = {
    {0, 1, 1, {0}},
    {0, 3, 2, {0, 1}},
    {0, 4, 3, {0, 1, 4}},
    {0, 2, 2, {0, 2}},
    {0, 4, 3, {0, 2, 3}},
    {1, 3, 1, {1}},
    {1, 4, 2, {1, 4}},
    {1, 2, 1, {2}},
    {1, 4, 2, {2, 3}},
    {2, 4, 1, {3}},
    {3, 4, 1, {4}},
};
inline constexpr int pageTiles = 0;
struct Page { Layout area; unsigned base; };
inline constexpr Page pages[gates ? gates : 1] = {
    {},
    {{328, 344, 192, 232}, 0},
    {{136, 152, 192, 232}, 10},
    {{400, 416, 192, 232}, 0},
    {{448, 464, 192, 232}, 10},
};
struct Chamber { int bottom, top, width, cache, high, invHeight, wall, flat, ratio, rearBottom, rearTop, rearRatio; };
inline constexpr Chamber chambers[rooms] = {
    {},
    {},
    {},
    {},
    {},
};
} // namespace generated::profile
