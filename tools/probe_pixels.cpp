#include "game/World.hpp"
#include "game/SoftwareRenderer.hpp"
#include <cstdio>
#include <random>
void beginRasterBenchmark() {}
void endRasterBenchmark() {}
int main() {
    World w;
    RenderFrame f{};
    LightingFrame l{};
    MapDepthFrame d{};
    ObjFrame o{};
    PaletteFrame pal{};
    EffectFrame fx{};
    static uint32_t px[160 * 240];
    w.shadowsEnabled = true;
    std::mt19937 random(74623);
    for (int i = -480; i < 5000; ++i) {
        int x = int(random() % 3073) - 1536;
        int y = int(random() % 2561) - 1280;
        int z = i % 2 ? 4096 + random() % 4608 : random() % 4096;
        int pitch = int(random() % 10923) - 5461;
        const Angle angles[] = {angle30, angle60, angle90};
        if (i < 0) {
            x = y = pitch = 0;
            z = 1024 + 32 * (i + 480);
        }
        w.SetBenchmarkPose(WorldX::fromRaw(x), MapCoord::fromRaw(y), MapCoord::fromRaw(z),
                           SignedAngle{int16_t(pitch)}, i < 0 ? angle60 : angles[i / 2 % 3]);
        w.Render(f, l, d, &o);
        buildLightingOutput(l, pal, fx);
        renderSoftwareFrame(f, pal, fx, o, px);
        unsigned h = 1;
        for (auto p : px)
            h = (h ^ p) * 16777619;
        auto& s = w.spriteDiagnostics;
        printf("%d %d %d %d %d %d %d %d %d %u\n", i, x, y, z, pitch, s.admittedObjects,
               s.droppedObjects, s.maskedObjects, s.visiblePrimitives, h);
    }
}
