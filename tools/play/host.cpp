// Native and browser software presentation for the same gameplay code.
#include "game/shop/Encounter.hpp"
#include "game/shop/Corner.hpp"
#include "game/render/SoftwareRenderer.hpp"
#include <new>

namespace {
alignas(World) uint8_t storage[sizeof(World)];
World* world;
RenderFrame frame;
LightingFrame lights;
MapDepthFrame depth;
ObjFrame objects;
PaletteFrame palette;
uint32_t pixels[240*160];
shop::Status status;
}

extern "C" void restart(int freeRun = 0) {
    if (!world) {
        world = new (storage) World;
        shop::prepareCorner();
    }
    status.reset(*world, freeRun != 0);
}
extern "C" void preview() { world->Tick(); }
extern "C" void advance(unsigned keys) { status.advance(*world, keys); }
extern "C" uintptr_t paint() {
    world->Render(frame, lights, depth, &objects);
    status.project(*world);
    buildLightingOutput(lights, palette);
    renderSoftwareFrame(frame, palette, objects, pixels);
    status.drops = world->spriteDiagnostics.droppedObjects;
    status.rejects = world->diagnostics.rejectedHits;
    status.conflicts = world->diagnostics.compositionConflicts;
    return reinterpret_cast<uintptr_t>(pixels);
}
extern "C" uintptr_t readStatus() { return reinterpret_cast<uintptr_t>(&status); }
extern "C" unsigned readRoom() { return world->actor(shop::playerSlot).sector; }
extern "C" int readTurn() { return status.turnHint; }
extern "C" int readBearing() { return status.bearing; }
