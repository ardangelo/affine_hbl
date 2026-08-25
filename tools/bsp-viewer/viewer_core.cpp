#include <cstdint>
#include <new>

#include "game/World.hpp"
#include "game/generated/demo_assets.gen.hpp"

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#define EXPORT EMSCRIPTEN_KEEPALIVE
using Address = uint32_t;
#else
#define EXPORT
using Address = uintptr_t;
#endif

namespace {
alignas(World) uint8_t worldStorage[sizeof(World)];
RenderFrame frame;
LightingFrame lighting;
PaletteFrame palette;
EffectFrame effects;
uint32_t pixels[240 * 160];
RendererDiagnostics latestDiagnostics;

uint8_t sample(const AffineLayerLine& affine, int screenX) {
    const int32_t u = affine.X + int32_t(affine.PA) * screenX;
    const int32_t v = affine.Y;
    const int32_t texelX = u >> 8, texelY = v >> 8;
    if (texelX < 0 || texelX >= 1024 || texelY < 0 || texelY >= 1024) return 0;
    const uint8_t tile = generated::assets::tilemap[(texelY >> 3) * 128 + (texelX >> 3)];
    return generated::assets::tiles[tile * 64 + (texelY & 7) * 8 + (texelX & 7)];
}
uint32_t rgba(uint16_t color) {
    const uint32_t r = (color & 31u) * 255u / 31u;
    const uint32_t g = ((color >> 5) & 31u) * 255u / 31u;
    const uint32_t b = ((color >> 10) & 31u) * 255u / 31u;
    return 0xff000000u | b << 16 | g << 8 | r;
}
}

extern "C" EXPORT Address renderPreview(
    int32_t xQ8, int32_t yQ8, int32_t zQ8, int16_t pitch, uint16_t fov) {
    World* world = new (worldStorage) World;
    world->camera.x = WorldX::fromRaw(xQ8);
    world->camera.y = MapCoord::fromRaw(yQ8);
    world->camera.z = MapCoord::fromRaw(zQ8);
    world->camera.projection.setPitch(SignedAngle{pitch});
    world->camera.projection.setVerticalFov(Angle{fov});
    world->Tick();
    world->Render(frame, lighting);
    buildLightingOutput(lighting, palette, effects);
    latestDiagnostics = world->diagnostics;
    for (int y = 0; y < 160; ++y) {
        const auto back = renderLayer(frame, uint16_t(y), 1);
        const auto front = renderLayer(frame, uint16_t(y), 0);
        const uint8_t flags = frame.flags[y];
        const auto& paletteLine = palette.rows[y];
        for (int x = 0; x < 240; ++x) {
            uint8_t index = 0;
            uint8_t sampledLayer = 0xff;
            if ((flags & 1u) && x >= front.left && x < front.right) {
                index = sample(front, x);
                if (index != 0) sampledLayer = 0;
            }
            if (index == 0 && (flags & 2u) && x >= back.left && x < back.right) {
                index = sample(back, x);
                if (index != 0) sampledLayer = 1;
            }
            uint16_t color = paletteColor(paletteLine, index);
            if (sampledLayer < 2)
                color = applyLightingEffect(color, sampledLayer, effects.rows[y]);
            pixels[y * 240 + x] = rgba(color);
        }
    }
    return reinterpret_cast<Address>(pixels);
}
extern "C" EXPORT Address previewFrameAddress() { return reinterpret_cast<Address>(&frame); }
extern "C" EXPORT Address previewDiagnosticsAddress() { return reinterpret_cast<Address>(&latestDiagnostics); }
