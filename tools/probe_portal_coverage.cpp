// Host diagnostic. Count reachable fallback texels before OBJ occlusion.
// Build with the benchmark pose API and the normal shared World sources.
#include "game/World.hpp"
#include "game/Lighting.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include <algorithm>
#include <array>
#include <set>
#include <cassert>
#include <bitset>
#include <cstdio>
#include <random>
#include <vector>

void beginRasterBenchmark() {}
void endRasterBenchmark() {}

namespace {
uint8_t texel(unsigned u, unsigned v) {
    using namespace generated::assets;
    if (u >= 8 * affineMapSize || v >= 8 * affineMapSize) return 0;
    auto id = (v / 64) * 256 + tilemap[v / 8 * affineMapSize + u / 8];
    assert(id * 64u < sizeof(tiles));
    return tiles[id * 64 + (v & 7) * 8 + (u & 7)];
}

struct Samples {
    std::vector<unsigned> values;

    void report(const char* label) {
        if (values.empty()) return;
        std::sort(values.begin(), values.end());
        const size_t n = values.size();
        std::printf("%s (%zu) p50 %u p95 %u max %u\n", label, n, values[n / 2],
                    values[n * 95 / 100], values.back());
    }
};
// Count matrix values independently of the OAM entries referencing them.
// Charge the full affine bounding box, even for a partly offscreen OBJ.
struct ObjectUsage {
    Samples actors, wallEntries, wallMatrices, allMatrices, peakLine;
    unsigned clipped = 0, total = 0;

    void observe(const ObjFrame& obj, const SpriteDiagnostics& diag) {
        static constexpr int widths[3][4] = {{8,16,32,64}, {16,32,32,64}, {8,8,16,32}};
        static constexpr int heights[3][4] = {{8,16,32,64}, {8,8,16,32}, {16,32,32,64}};
        std::set<std::array<int16_t, 4>> matrices, walls;
        unsigned cost[160]{};
        for (int i = 0; i < obj.matrixCount; ++i) {
            const auto& entry = obj.oam[i];
            assert(entry.attr0 & 0x100);
            const auto* m = obj.oam + ((entry.attr1 >> 9) & 31) * 4;
            const std::array<int16_t, 4> key{m[0].affine, m[1].affine, m[2].affine, m[3].affine};
            matrices.insert(key);
            if (i >= obj.primitiveCount) walls.insert(key);
            const int shape = entry.attr0 >> 14, size = entry.attr1 >> 14;
            assert(shape < 3);
            const int scale = entry.attr0 & 0x200 ? 2 : 1;
            for (int row = 0; row < 160; ++row)
                if (((row - entry.attr0) & 255) < heights[shape][size] * scale)
                    cost[row] += 10 + 2 * widths[shape][size] * scale;
        }
        actors.values.push_back(obj.primitiveCount);
        wallEntries.values.push_back(obj.matrixCount - obj.primitiveCount);
        wallMatrices.values.push_back(walls.size());
        allMatrices.values.push_back(matrices.size());
        peakLine.values.push_back(*std::max_element(cost, cost + 160));
        assert(peakLine.values.back() <= ObjScanlineCycles);
        clipped += diag.clippedPrimitives;
        total += obj.primitiveCount;
    }

    void report() {
        actors.report("Actor entries");
        wallEntries.report("Wall entries");
        wallMatrices.report("Distinct wall transforms");
        allMatrices.report("Distinct transforms");
        peakLine.report("Peak OBJ cycles per line");
        std::printf("Actor primitives flagged clipped %u of %u\n", clipped, total);
    }
};
} // namespace

int main() {
    std::mt19937 random(74623);
    World world;
    RenderFrame frame{};
    LightingFrame light{};
    MapDepthFrame depth{};
    ObjFrame obj{};
    ObjectUsage usage;
    Samples footprint, texels, pixels, slots, streamed, portalBytes, totalBytes;
    const Angle angles[] = {angle30, angle60, angle90};
    for (int i = 0; i < 30000; ++i) {
        int x = int(random() % 3073) - 1536;
        int y = int(random() % 2561) - 1280;
        int z = i % 2 ? 4096 + random() % 4608 : random() % 4096;
        int pitch = int(random() % 10923) - 5461;
        world.SetBenchmarkPose(WorldX::fromRaw(x), MapCoord::fromRaw(y), MapCoord::fromRaw(z),
                               SignedAngle{int16_t(pitch)}, angles[i / 2 % 3]);
        world.BuildSprites(obj);
        world.Render(frame, light, depth, &obj);
        usage.observe(obj, world.spriteDiagnostics);
        slots.values.push_back(obj.matrixCount);
        streamed.values.push_back(obj.wallWordCount * 4);
        if (obj.portal.tileCount) {
            portalBytes.values.push_back(obj.portal.tileCount * 64);
            totalBytes.values.push_back(obj.portal.tileCount * 64 + obj.wallWordCount * 4);
        }
        std::bitset<48 * 64> visited;
        std::bitset<48> blocks;
        unsigned visible = 0;
        for (int row = 0; row < 160; ++row) {
            if (!(frame.flags[row] & 2) || light.rows[row].back.group != lighting::vistaGroup)
                continue;
            auto a = renderLayer(frame, row, 0);
            auto b = renderLayer(frame, row, 1);
            const int v = b.Y >> 8;
            using namespace generated::assets;
            const int base = obj.portal.tileCount == 48 ? 256 : 128;
            const int width = obj.portal.tileCount == 48 ? 128 : 64;
            const int top = obj.portal.tileCount == 24 ? 256 : 192;
            assert(obj.portal.tileCount);
            assert(v >= top && v < top + (obj.portal.tileCount == 12 ? 32 : 64));
            for (int col = b.left; col < b.right; ++col) {
                const int u = (b.X + b.PA * col) >> 8;
                assert(u >= base && u < base + width);
                const unsigned id = 768 + tilemap[v / 8 * affineMapSize + u / 8];
                if (id * 64 < sizeof(tiles)) continue;
                const unsigned tile = id - obj.portal.firstTile;
                assert(tile < obj.portal.tileCount);
                const unsigned pixel = (v & 7) * 8 + (u & 7);
                const uint8_t color = obj.portal.words[tile * 16 + pixel / 4] >> (8 * (pixel & 3));
                assert((color & 15) >= 1 && (color & 15) <= 15);
                if ((frame.flags[row] & 1) && col >= a.left && col < a.right &&
                    texel((a.X + a.PA * col) >> 8, a.Y >> 8)) continue;
                ++visible;
                visited.set(tile * 64 + pixel);
                blocks.set(tile);
            }
        }
        if (visible) {
            pixels.values.push_back(visible);
            texels.values.push_back(visited.count());
            footprint.values.push_back(blocks.count());
        }
    }
    slots.report("All active matrices");
    usage.report();
    streamed.report("Streamed OBJ bytes");
    portalBytes.report("Portal bytes");
    totalBytes.report("Portal + OBJ tile bytes");
    pixels.report("Visible fallback pixels");
    texels.report("Unique doorway texels");
    footprint.report("Doorway tile positions");
}
