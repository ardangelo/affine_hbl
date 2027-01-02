#pragma once
#include <cstdint>
namespace generated::profile {
inline constexpr int backdropRGB555 = 2114;
inline constexpr int nearBoost = 3;
inline constexpr int farSixteenths = 13;
inline constexpr int horizontalBoost = 2;
inline constexpr int fadeDistance = 32;
inline constexpr int shadowWeight = 10;
inline constexpr uint32_t hash = 1156611728u;
inline constexpr int actorBase = 11;
inline constexpr int texelShift = 6;
inline constexpr int gateBase = 1;
inline constexpr int trimV = 256;
inline constexpr int textureBytes = 8192;
inline constexpr int bandLow = -256;
inline constexpr int bandHigh = 1792;
inline constexpr int rooms = 3;
inline constexpr int gates = 2;
inline constexpr int compact = 0;
inline constexpr int forks = 0;
inline constexpr int graphNested = 0;
inline constexpr int dynamicBanks = 1;
inline constexpr uint8_t gateSlots[] = {
    0, 0, 255,
};
constexpr unsigned gateSlot(unsigned room) {
    return compact ? room : gateSlots[room];
}
static_assert(dynamicBanks <= 4 && rooms <= 16, "published frame fields");
inline constexpr int packedFlats = 1;
inline constexpr int firstZ = 0;
inline constexpr int lastZ = 31232;
inline constexpr int vistaStart = 256;
inline constexpr uint8_t paletteLevels[] = {
    0, 0, 23, 25, 31, 20, 22, 0, 29, 16, 18, 27, 0, 0, 0, 0,
};
inline constexpr uint16_t endLines[] = {
    7, 14, 23,
};
inline constexpr int32_t ends[] = {
    5248, 10752, 31232,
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
    {40, 56, 0, 40},
    {136, 152, 0, 40},
};
inline constexpr Layout full{0, 0, 0, 0};
inline constexpr Layout terminal{0, 0, 0, 0};
inline constexpr Layout reduced{0, 0, 0, 0};
inline constexpr int surface = 25;
inline constexpr int nearTop = 14;
inline constexpr int nearBottom = 15;
inline constexpr int farTop = 14;
inline constexpr int farBottom = 15;
inline constexpr int exitSurface = 25;
inline constexpr int exitOpening = 1;
inline constexpr int terminalTop = 14;
inline constexpr int terminalBottom = 15;
inline constexpr int hasTerminal = 0;
inline constexpr int nested = 0;
inline constexpr int joined = 0;
inline constexpr int maxLateral = 1792;
inline constexpr int pitchLimit = 4736;
inline constexpr int jambOffset = 0;
inline constexpr int jambWidth = 0;
inline constexpr int jambMargin = 0;
inline constexpr int middleWidth = 96;
inline constexpr int middleOffset = 0;
inline constexpr int middleWall = 144;
inline constexpr int middleFlat = 160;
inline constexpr int lastWidth = 96;
inline constexpr int lastOffset = 0;
inline constexpr int lastWall = 144;
inline constexpr int lastFlat = 160;
inline constexpr int lastTop = 1792;
inline constexpr int lastExtent = 3968;
inline constexpr int sideHeight = 1;
inline constexpr int sideTop = 0;
inline constexpr uint8_t elevations[][2] = {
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
};
inline constexpr uint16_t gateByLine[] = {
    65535, 65535, 65535, 65535, 65535, 65535, 65535, 0, 65535, 65535, 65535, 65535, 65535, 65535, 1, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535,
};
inline constexpr uint8_t exitCounts[] = {
    1, 1, 0,
};
struct Route { uint8_t root, destination, depth, path[3]; };
inline constexpr int routeCount = 2;
inline constexpr Route routes[routeCount ? routeCount : 1] = {
    {0, 1, 1, {0}},
    {1, 2, 1, {1}},
};
inline constexpr int pageTiles = 0;
struct Page { Layout area; unsigned base; };
inline constexpr Page pages[gates ? gates : 1] = {
    {},
    {},
};
struct Chamber { int bottom, top, width, cache, high, invHeight, wall, flat, ratio, rearBottom, rearTop, rearRatio; };
inline constexpr Chamber chambers[rooms] = {
    {},
    {},
    {},
};
} // namespace generated::profile
