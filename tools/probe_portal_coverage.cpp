// Host diagnostic. Count reachable fallback texels before OBJ occlusion.
// Build with the benchmark pose API and the normal shared World sources.
#include "game/World.hpp"
#include "game/render/Lighting.hpp"
#include "game/level/Level.hpp"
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
    Samples projected, admitted, fragments, shadows;
    unsigned masked = 0, lines = 0, tiles = 0, entries = 0, transforms = 0, droppedFrames = 0;

    void observe(const ObjFrame& obj, const SpriteDiagnostics& diag) {
        static constexpr int widths[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
        static constexpr int heights[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};
        std::set<std::array<int16_t, 4>> matrices, walls;
        unsigned cost[160]{};
        for (int i = 0; i < obj.entryCount; ++i) {
            const auto& entry = obj.oam[i];
            const bool affine = entry.attr0 & 0x100;
            const auto* m = obj.oam + ((entry.attr1 >> 9) & 31) * 4;
            const std::array<int16_t, 4> key{m[0].affine, m[1].affine, m[2].affine, m[3].affine};
            if (affine) matrices.insert(key);
            if (i >= obj.actorCount) walls.insert(key);
            const int shape = entry.attr0 >> 14, size = entry.attr1 >> 14;
            assert(shape < 3);
            const int scale = entry.attr0 & 0x200 ? 2 : 1;
            for (int row = 0; row < 160; ++row)
                if (((row - entry.attr0) & 255) < heights[shape][size] * scale)
                    cost[row] +=
                        affine ? 10 + 2 * widths[shape][size] * scale : widths[shape][size];
        }
        actors.values.push_back(obj.actorCount);
        wallEntries.values.push_back(obj.entryCount - obj.actorCount);
        wallMatrices.values.push_back(walls.size());
        allMatrices.values.push_back(matrices.size());
        peakLine.values.push_back(*std::max_element(cost, cost + 160));
        assert(peakLine.values.back() <= ObjScanlineCycles);
        assert(matrices.size() == obj.matrixCount);
        assert(peakLine.values.back() == diag.peakCycles);
        projected.values.push_back(diag.visibleObjects);
        admitted.values.push_back(diag.admittedObjects);
        fragments.values.push_back(diag.fragmentBytes);
        shadows.values.push_back(diag.shadows);
        masked += diag.maskedObjects;
        droppedFrames += diag.droppedObjects != 0;
        lines += diag.lineDrops;
        tiles += diag.tileDrops;
        entries += diag.entryDrops;
        transforms += diag.matrixDrops;
    }

    void report() {
        actors.report("Actor entries");
        wallEntries.report("Wall entries");
        wallMatrices.report("Distinct wall transforms");
        allMatrices.report("Distinct transforms");
        peakLine.report("Peak OBJ cycles per line");
        projected.report("Projected");
        admitted.report("Admitted");
        fragments.report("Fragment bytes");
        shadows.report("Shadows");
        std::printf("Masked %u, frames with drops %u. Dropped by line %u, tiles %u, entries %u, "
                    "matrices %u\n",
                    masked, droppedFrames, lines, tiles, entries, transforms);
    }
};
// Same depths and art in both layouts. Separate two rows of actors
// vertically or concentrate them on the horizon. Include the full pool.
void crowd() {
    World world;
    const auto& map = level::runtime;
    RenderFrame frame{};
    LightingFrame light{};
    MapDepthFrame depth{};
    ObjFrame obj{};
    std::puts("layout count projected admitted entries matrices peak bytes line tile entry matrix "
              "shadows");
    for (bool spread : {false, true}) {
        for (unsigned count : {0, 1, 4, 8, 16, 32}) {
            world.SetView(WorldX{}, MapCoord{}, MapCoord::fromRaw(384), SignedAngle{},
                                   angle90);
            auto& pool = world.benchmarkObjects();
            for (auto& m : pool)
                m = {};
            for (unsigned i = 0; i < count; ++i) {
                auto& m = pool[i];
                m.active = 1;
                m.type = i % map.thingTypes.count;
                const auto& type = map.thingTypes[m.type];
                m.state = type.spawnState;
                m.facing = Angle{0x8000};
                m.z = MapCoord::fromRaw(2944);
                m.x = WorldX::fromRaw(int((i * 5) % 8) * 416 - 1456);
                int mid = spread ? (i % 4 < 2 ? 1344 : -1344) : 0;
                m.y = MapCoord::fromRaw(mid - type.sizeYQ8 / 2);
            }
            world.Render(frame, light, depth, &obj);
            const auto& d = world.spriteDiagnostics;
            ObjectUsage{}.observe(obj, d);
            std::printf("%s %u %u %u %u %u %u %u %u %u %u %u %u\n", spread ? "spread" : "aligned",
                        count, d.visibleObjects, d.admittedObjects, d.entries, d.matrices,
                        d.peakCycles, d.fragmentBytes, d.lineDrops, d.tileDrops, d.entryDrops,
                        d.matrixDrops, d.shadows);
        }
    }
}
} // namespace

int main() {
    crowd();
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
        world.SetView(WorldX::fromRaw(x), MapCoord::fromRaw(y), MapCoord::fromRaw(z),
                               SignedAngle{int16_t(pitch)}, angles[i / 2 % 3]);
        world.Render(frame, light, depth, &obj);
        usage.observe(obj, world.spriteDiagnostics);
        slots.values.push_back(obj.matrixCount);
        streamed.values.push_back((obj.wallWordCount + obj.fragmentWords) * 4);
        if (obj.portal.tileCount()) {
            portalBytes.values.push_back(obj.portal.tileCount() * 64);
            totalBytes.values.push_back(obj.portal.tileCount() * 64 +
                                        (obj.wallWordCount + obj.fragmentWords) * 4);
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
            if constexpr (!profile::compact && profile::pageTiles == 0) {
                // At depth two the entire vista, including the opening, must
                // resolve to opaque resident tiles without a DMA page.
                assert(!obj.portal.tileCount() && light.rows[row].back.bank == 3);
                assert(v >= profile::vistaStart && v < profile::vistaStart + 64);
                for (int col = b.left; col < b.right; ++col) {
                    const int u = (b.X + b.PA * col) >> 8;
                    assert(unsigned(u) < 8 * affineMapSize && (texel(u, v) & 15));
                }
                continue;
            }
            assert(obj.portal.tileCount());
            const auto hole = obj.portal.aperture();
            const auto& surface = level::renderSurfaces[obj.portal.view == PortalFrame::Terminal
                                                        ? profile::exitSurface : profile::surface];
            const int scale = obj.portal.view == PortalFrame::Reduced ? 2 : 1;
            const int base = surface.materialU0 / scale;
            const int width = hole.right + hole.left - 2 * base;
            assert(v >= hole.top && v < hole.top + (surface.materialV1 - surface.materialV0) / scale);
            for (int col = b.left; col < b.right; ++col) {
                const int u = (b.X + b.PA * col) >> 8;
                assert(u >= base && u < base + width);
                const unsigned id = light.rows[row].back.bank * 256 + tilemap[v / 8 * affineMapSize + u / 8];
                if (id * 64 < sizeof(tiles)) continue;
                const unsigned tile = id - obj.portal.firstTile;
                assert(tile < obj.portal.tileCount());
                const unsigned pixel = (v & 7) * 8 + (u & 7);
                const uint8_t color = obj.portal.words[tile * 16 + pixel / 4] >> (8 * (pixel & 3));
                assert((color & 15) >= 1 && (color & 15) <= 15);
                if ((frame.flags[row] & 1) && col >= a.left && col < a.right &&
                    texel((a.X + a.PA * col) >> 8, a.Y >> 8))
                    continue;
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
