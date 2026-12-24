// Native and browser software presentation for the same gameplay code.
#include "Runner.hpp"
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
Status status;
}

extern "C" void restart() {
    if (!world) world = new (storage) World;
    status.reset(*world);
}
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

// Keep paint() free of foreground art for the Stage Designer comparisons.
static void composePlayer() {
    struct Layer { runner::Part part; int x, y; } layers[16];
    unsigned n = 0;
    runner::pose(status, [&](runner::Part p, int x, int y) { layers[n++] = {p,x,y}; });
    while (n) {
        const auto& layer = layers[--n];
        const auto p = layer.part;
        for (int y=0; y<p.h && y+layer.y<160; ++y)
            for (int x=0; x<p.w; ++x) {
                const unsigned tile = p.tile + y/8*(p.w/8) + x/8;
                const auto row = runner::tiles[tile*16+(y%8)*2+(x%8)/4];
                const auto index = (row >> (4*(x%4))) & 15;
                if (!index || x+layer.x<0) continue;
                const unsigned color = runner::palette[index];
                auto channel = [&](int bit) { return ((color>>bit)&31)*255/31; };
                pixels[(y+layer.y)*240+layer.x+(p.mirror ? p.w-1-x : x)] =
                    0xff000000u | channel(0) | channel(5)<<8 | channel(10)<<16;
            }
    }
}

extern "C" uintptr_t paintPlayer() {
    const auto address = paint();
    composePlayer();
    return address;
}
