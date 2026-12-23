#include <cstdint>
#include <new>

#include "game/SoftwareRenderer.hpp"
#include "game/World.hpp"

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
MapDepthFrame depth;
ObjFrame objects;
PaletteFrame palette;
EffectFrame effects;
uint32_t pixels[240 * 160];
RendererDiagnostics latestDiagnostics;
SpriteDiagnostics latestSpriteDiagnostics;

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
    world->BuildSprites(objects);
    world->Render(frame, lighting, depth, &objects);
    finalizeObjPriorities(frame, depth, objects);
    buildLightingOutput(lighting, palette, effects);
    latestDiagnostics = world->diagnostics;
    latestSpriteDiagnostics = world->spriteDiagnostics;
    renderSoftwareFrame(frame, palette, effects, objects, pixels);
    return reinterpret_cast<Address>(pixels);
}
extern "C" EXPORT Address previewFrameAddress() { return reinterpret_cast<Address>(&frame); }
extern "C" EXPORT Address previewDiagnosticsAddress() { return reinterpret_cast<Address>(&latestDiagnostics); }
extern "C" EXPORT Address previewSpriteDiagnosticsAddress() {
    return reinterpret_cast<Address>(&latestSpriteDiagnostics);
}
