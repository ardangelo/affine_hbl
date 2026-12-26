// Native and browser software presentation for the same gameplay code.
#include "game/shop/Encounter.hpp"
#include "game/shop/Corner.hpp"
#include "game/render/SoftwareRenderer.hpp"
#include "system/Hud.hpp"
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

extern "C" void restart() {
    if (!world) {
        world = new (storage) World;
        shop::prepareCorner();
    }
    status.reset(*world);
}
extern "C" void preview() { world->Tick(); }
extern "C" void advance(unsigned keys) { status.advance(*world, keys); }
extern "C" uintptr_t paint() {
    world->Render(frame, lights, depth, &objects);
    status.project(*world);
    hud::effects(objects,status);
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

// Keep browser presentation independent of Status padding and replay offsets.
#ifdef __wasm__
#ifdef SHOP_ELBOW
extern "C" __attribute__((export_name("readRoute"))) unsigned readRoute() {
    return status.district | (status.routeHint<<4) | (status.delivered<<6) | (status.arrived<<7) | (status.locationTicks<<8);
}
extern "C" __attribute__((export_name("readRoster"))) unsigned readRoster() {
    return status.defeated() | (shop::Status::rosterSize<<8);
}
#endif
extern "C" __attribute__((export_name("readCoverPose"))) unsigned readCoverPose() { return world->spritePlan.coverPose; }
extern "C" __attribute__((export_name("readCover"))) unsigned readCover() {
    const auto& c=status.cover;
    return c.attached | (c.near<<2) | (c.crossing<<4) | (c.down<<5) | (bool(c.rising)<<6) |
           ((c.attached && c.panel)<<7);
}
extern "C" __attribute__((export_name("readWeapon"))) int readWeapon() { return status.weapon; }
extern "C" __attribute__((export_name("switchWeapon"))) void switchWeapon(int step) {
    status.equip(*world,step);
}
extern "C" __attribute__((export_name("readContacts"))) uintptr_t readContacts() {
    static int32_t values[11];
#ifdef SHOP_ELBOW
    values[0]=status.aimX;
    values[1]=status.aimY;
    for (int i=0;i<3;++i) {
        const auto& end=status.incoming[i];
        values[2+3*i]=end.x;
        values[3+3*i]=end.y;
        values[4+3*i]=end.blocked;
    }
#else
    values[0]=status.lock<0 ? 120 : status.enemies[status.lock].x;
    values[1]=status.lock<0 ? 80 : status.enemies[status.lock].y;
    for (int i=0;i<3;++i) {
        values[2+3*i]=120;
        values[3+3*i]=status.block ? 69 : 157;
        values[4+3*i]=status.block;
    }
#endif
    return reinterpret_cast<uintptr_t>(values);
}
#endif
