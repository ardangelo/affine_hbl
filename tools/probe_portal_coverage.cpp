// Host diagnostic. Count reachable fallback texels before OBJ occlusion.
// Build with the benchmark pose API and the normal shared World sources.
#include "game/World.hpp"
#include "game/Lighting.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include <algorithm>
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
    auto id = tilemap[v / 8 * affineMapSize + u / 8];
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
} // namespace

int main() {
    std::mt19937 random(74623);
    World world;
    RenderFrame frame{};
    LightingFrame light{};
    MapDepthFrame depth{};
    ObjFrame obj{};
    Samples footprint, texels, pixels, slots, streamed;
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
        slots.values.push_back(obj.matrixCount);
        streamed.values.push_back(obj.wallWordCount * 4);
        std::bitset<128 * 128> visited;
        std::bitset<16 * 16> blocks;
        unsigned visible = 0;
        for (int row = 0; row < 160; ++row) {
            if (!(frame.flags[row] & 2) || light.rows[row].back.group != lighting::vistaGroup)
                continue;
            auto a = renderLayer(frame, row, 0);
            auto b = renderLayer(frame, row, 1);
            // Restore the underlying doorway UV from its three station bands.
            const int v = ((b.Y >> 8) & 63) + (b.Y < (320 << 8) ? 64 : 0);
            for (int col = b.left; col < b.right; ++col) {
                if ((frame.flags[row] & 1) && col >= a.left && col < a.right &&
                    texel((a.X + a.PA * col) >> 8, a.Y >> 8)) continue;
                const int u = (b.X + b.PA * col) >> 8;
                if (texel(u, v)) continue;
                ++visible;
                visited.set(v * 128 + (u & 127));
                blocks.set((v / 8) * 16 + ((u & 127) / 8));
            }
        }
        if (visible) {
            pixels.values.push_back(visible);
            texels.values.push_back(visited.count());
            footprint.values.push_back(blocks.count());
        }
    }
    slots.report("All active matrices");
    streamed.report("Streamed OBJ bytes");
    pixels.report("Visible fallback pixels");
    texels.report("Unique doorway texels");
    footprint.report("Doorway tile positions");
}
