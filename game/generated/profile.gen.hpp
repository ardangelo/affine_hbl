#pragma once
#include <cstdint>
namespace generated::profile {
inline constexpr int backdropRGB555 = 2114;
inline constexpr int nearBoost = 9;
inline constexpr int farSixteenths = 10;
inline constexpr int horizontalBoost = 3;
inline constexpr int fadeDistance = 16;
inline constexpr int shadowWeight = 10;
inline constexpr uint32_t hash = 3254969884u;
inline constexpr int actorBase = 8;
inline constexpr int texelShift = 6;
inline constexpr int gateBase = 5;
inline constexpr int trimV = 320;
inline constexpr int textureBytes = 53248;
inline constexpr int bandLow = -1024;
inline constexpr int bandHigh = 1792;
inline constexpr int rooms = 4;
inline constexpr int gates = 3;
inline constexpr int compact = 1;
inline constexpr int forks = 0;
inline constexpr int graphNested = 0;
inline constexpr int dynamicBanks = 3;
inline constexpr uint8_t gateSlots[] = {
    0, 1, 2, 255,
};
constexpr unsigned gateSlot(unsigned room) {
    return compact ? room : gateSlots[room];
}
static_assert(dynamicBanks <= 4 && rooms <= 16, "published frame fields");
inline constexpr int packedFlats = 1;
inline constexpr int firstZ = 0;
inline constexpr int lastZ = 17408;
inline constexpr int vistaStart = 192;
inline constexpr uint8_t paletteLevels[] = {
    0, 31, 6, 18, 9, 31, 19, 31, 23, 31, 22, 31, 26, 21, 12, 19,
};
inline constexpr uint16_t endLines[] = {
    14, 29, 32, 35,
};
inline constexpr int32_t ends[] = {
    4096, 8704, 12800, 17408,
};
struct Copy { unsigned offset, u, v, width, transpose, reverse, block; };
inline constexpr int copyCount = 8;
inline constexpr Copy copies[copyCount ? copyCount : 1] = {
    {24576, 256, 0, 32, 1, 1, 0},
    {26624, 352, 0, 32, 1, 1, 0},
    {28672, 128, 0, 64, 0, 0, 0},
    {36864, 384, 0, 128, 0, 0, 0},
    {32768, 0, 128, 64, 0, 0, 2},
    {32768, 64, 128, 64, 0, 1, 2},
    {45056, 128, 128, 128, 0, 0, 2},
    {45056, 256, 128, 128, 0, 1, 2},
};
struct Layout {
    int left, right, top, bottom;
    constexpr int width() const { return right - left; }
    constexpr int height() const { return bottom - top; }
    constexpr int tiles() const { return width() * height() / 64; }
};
inline constexpr Layout apertures[gates ? gates : 1] = {
    {16, 48, 0, 48},
    {288, 352, 0, 48},
    {144, 176, 0, 48},
};
inline constexpr Layout full{288, 352, 192, 240};
inline constexpr Layout terminal{144, 176, 256, 304};
inline constexpr Layout reduced{144, 176, 192, 216};
inline constexpr int surface = 30;
inline constexpr int nearTop = 21;
inline constexpr int nearBottom = 22;
inline constexpr int farTop = 29;
inline constexpr int farBottom = 30;
inline constexpr int exitSurface = 34;
inline constexpr int exitOpening = 2;
inline constexpr int terminalTop = 31;
inline constexpr int terminalBottom = 32;
inline constexpr int hasTerminal = 1;
inline constexpr int nested = 1;
inline constexpr int joined = 1;
inline constexpr int maxLateral = 1536;
inline constexpr int pitchLimit = 3072;
inline constexpr int jambOffset = 24576;
inline constexpr int jambWidth = 64;
inline constexpr int jambMargin = 32;
inline constexpr int middleWidth = 64;
inline constexpr int middleOffset = 28672;
inline constexpr int middleWall = 48;
inline constexpr int middleFlat = 208;
inline constexpr int lastWidth = 128;
inline constexpr int lastOffset = 36864;
inline constexpr int lastWall = 64;
inline constexpr int lastFlat = 224;
inline constexpr int lastTop = 2304;
inline constexpr int lastExtent = 3840;
inline constexpr int sideHeight = 62;
inline constexpr int sideTop = 2304;
inline constexpr uint8_t elevations[][2] = {
    {1, 3},
    {8, 10},
    {4, 6},
    {0, 2},
};
inline constexpr int streamSlots = 0;
struct FaceSource { uint16_t slot, inverseWidth, cells[3]; };
inline constexpr FaceSource sources[rooms] = {
    {},
    {},
    {},
    {},
};
inline constexpr uint16_t gateByLine[] = {
    65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 0, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 1, 65535, 65535,
    2, 65535, 65535, 65535,
};
inline constexpr uint8_t exitCounts[] = {
    1, 1, 1, 0,
};
struct Route { uint8_t root, destination, depth, path[3]; };
inline constexpr int routeCount = 6;
inline constexpr Route routes[routeCount ? routeCount : 1] = {
    {0, 1, 1, {0}},
    {0, 2, 2, {0, 1}},
    {0, 3, 3, {0, 1, 2}},
    {1, 2, 1, {1}},
    {1, 3, 2, {1, 2}},
    {2, 3, 1, {2}},
};
inline constexpr int pageTiles = 0;
struct Page { Layout area; unsigned base; };
inline constexpr Page pages[gates ? gates : 1] = {
    {},
    {},
    {},
};
struct Chamber { int bottom, top, width, cache, high, invHeight, wall, flat, ratio, rearBottom, rearTop, rearRatio; };
inline constexpr Chamber chambers[rooms] = {
    {},
    {},
    {},
    {},
};
} // namespace generated::profile
