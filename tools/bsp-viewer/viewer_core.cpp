#include <cstdint>
#include <new>

#include "game/render/SoftwareRenderer.hpp"
#include "game/World.hpp"
#include "game/level/Level.hpp"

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
uint32_t pixels[240 * 160];
RendererDiagnostics latestDiagnostics;
SpriteDiagnostics latestSpriteDiagnostics;

}

extern "C" EXPORT Address renderPreview(
    int32_t xQ8, int32_t yQ8, int32_t zQ8, int16_t pitch, uint16_t fov, int shadows) {
    World* world = new (worldStorage) World;
    world->SetView(WorldX::fromRaw(xQ8), MapCoord::fromRaw(yQ8), MapCoord::fromRaw(zQ8),
                   SignedAngle{pitch}, Angle{fov});
    world->Render(frame, lighting, depth, &objects, nullptr, shadows);
    buildLightingOutput(lighting, palette);
    latestDiagnostics = world->diagnostics;
    latestSpriteDiagnostics = world->spriteDiagnostics;
    renderSoftwareFrame(frame, palette, objects, pixels);
    return reinterpret_cast<Address>(pixels);
}
extern "C" EXPORT uint32_t previewProfileHash() { return profile::hash; }
extern "C" EXPORT Address previewFrameAddress() { return reinterpret_cast<Address>(&frame); }
extern "C" EXPORT Address previewDiagnosticsAddress() { return reinterpret_cast<Address>(&latestDiagnostics); }
extern "C" EXPORT Address previewSpriteDiagnosticsAddress() {
    return reinterpret_cast<Address>(&latestSpriteDiagnostics);
}
