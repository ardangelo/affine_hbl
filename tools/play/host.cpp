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
#ifdef SHOP_TEAM
alignas(shop::Session) uint8_t teamStorage[sizeof(shop::Session)];
shop::Session* team;
World* first;
bool changeFocus;
#endif

shop::Status& activeStatus() {
#ifdef SHOP_TEAM
    if (team && team->status.teamEnabled) return team->viewed();
#endif
    return status;
}
}

extern "C" void restart() {
    if (!world) {
        world = new (storage) World;
        shop::prepareCorner();
#ifdef SHOP_TEAM
        first=world;
        team=new (teamStorage) shop::Session;
#endif
    }
#ifdef SHOP_TEAM
    world=first;
    changeFocus=false;
    team->status.teamEnabled=false;
#endif
    status.reset(*world);
}
extern "C" void preview() { world->Tick(); }
#ifdef SHOP_TEAM
#ifdef __wasm__
#define PLAY_EXPORT(name) __attribute__((export_name(#name)))
#else
#define PLAY_EXPORT(name)
#endif

extern "C" PLAY_EXPORT(restartTeam) void restartTeam(unsigned mode) {
    restart();
    if (!mode) return;
    using event::Key;
    using event::mask;
    const auto start=mask(Key::Start);
    team->input(*first,start|mask(mode==2 ? Key::Left : Key::Right),start);
}

extern "C" PLAY_EXPORT(advancePair) void advancePair(unsigned lynch,unsigned kane,bool viewKane) {
    if (!team || !team->status.teamEnabled || !team->status.independent) restartTeam(2);
    team->showKane=viewKane;
    team->step(*first,lynch,kane);
    world=&team->view(*first);
}

extern "C" PLAY_EXPORT(switchFocus) void switchFocus() { changeFocus=true; }

extern "C" PLAY_EXPORT(readTeam) unsigned readTeam() {
    const auto& s=activeStatus();
    if (!s.teamEnabled) return 0;
    return 1 | (s.playingKane<<1) | (s.teammate.health<<2) |
           (bool(s.teammate.danger)<<4) | (bool(s.teammate.hurt)<<5);
}
#undef PLAY_EXPORT
#endif

extern "C" void advance(unsigned keys) {
#ifdef SHOP_TEAM
    if (team->status.teamEnabled) {
        if (changeFocus) {
            changeFocus=false;
            team->handheld=keys&shop::HandCam;
            team->input(*first,event::mask(event::Key::R),event::mask(event::Key::Select));
        } else if (team->status.independent) {
            advancePair(team->showKane ? 0 : keys,team->showKane ? keys : 0,team->showKane);
        } else team->status.advance(*first,keys);
        world=&team->view(*first);
        return;
    }
#endif
    status.advance(*world,keys);
}
extern "C" uintptr_t paint() {
    world->Render(frame, lights, depth, &objects);
    activeStatus().project(*world);
    hud::effects(objects,activeStatus());
    buildLightingOutput(lights, palette);
    renderSoftwareFrame(frame, palette, objects, pixels);
    activeStatus().drops = world->spriteDiagnostics.droppedObjects;
    activeStatus().rejects = world->diagnostics.rejectedHits;
    activeStatus().conflicts = world->diagnostics.compositionConflicts;
    return reinterpret_cast<uintptr_t>(pixels);
}
extern "C" uintptr_t readStatus() { return reinterpret_cast<uintptr_t>(&activeStatus()); }
extern "C" unsigned readRoom() { return world->actor(shop::playerSlot).sector; }
extern "C" int readTurn() { return activeStatus().turnHint; }
extern "C" int readBearing() { return activeStatus().bearing; }

// Keep browser presentation independent of Status padding and replay offsets.
#ifdef __wasm__
#ifdef SHOP_ELBOW
extern "C" __attribute__((export_name("readRoute"))) unsigned readRoute() {
    return activeStatus().district | (activeStatus().routeHint<<4) | (activeStatus().delivered<<6) | (activeStatus().arrived<<7) | (activeStatus().locationTicks<<8);
}
extern "C" __attribute__((export_name("readRoster"))) unsigned readRoster() {
    return activeStatus().defeated() | (shop::Status::rosterSize<<8);
}
#endif
extern "C" __attribute__((export_name("readCoverPose"))) unsigned readCoverPose() { return world->spritePlan.coverPose; }
extern "C" __attribute__((export_name("readCover"))) unsigned readCover() {
    const auto& c=activeStatus().cover;
    return c.attached | (c.near<<2) | (c.crossing<<4) | (c.down<<5) | (bool(c.rising)<<6) |
           ((c.attached && c.panel)<<7);
}
extern "C" __attribute__((export_name("readScene"))) unsigned readScene() {
    const auto& p=world->spritePlan;
    return p.scene | (p.reflected<<10) | (activeStatus().runner.close<<11);
}
extern "C" __attribute__((export_name("readDrawing"))) unsigned readDrawing() {
    const auto& p=world->spritePlan;
    return p.bodyKey | (p.gait<<4) | (p.runnerView<<8) | (p.incline<<12) |
           (p.sprinting<<14) | (p.fullBody<<15) | (p.sightKey<<16);
}
extern "C" __attribute__((export_name("readWeapon"))) int readWeapon() { return activeStatus().weapon; }
extern "C" __attribute__((export_name("readReloadCue"))) unsigned readReloadCue() {
    return shop::reloadCue(activeStatus().weapon,activeStatus().reload);
}
extern "C" __attribute__((export_name("readReloadDuration"))) int readReloadDuration() {
    return shop::reloadTime(activeStatus().weapon);
}
extern "C" __attribute__((export_name("readReloadFrame"))) unsigned readReloadFrame() {
    return shop::reloadFrame(activeStatus().weapon,activeStatus().reload);
}
extern "C" __attribute__((export_name("switchWeapon"))) void switchWeapon(int step) {
    if (step) activeStatus().equip(*world,step);
    else activeStatus().cycleGun(*world);
}
extern "C" __attribute__((export_name("readContacts"))) uintptr_t readContacts() {
    static int32_t values[11];
#ifdef SHOP_ELBOW
    values[0]=activeStatus().aimX;
    values[1]=activeStatus().aimY;
    for (int i=0;i<3;++i) {
        const auto& end=activeStatus().incoming[i];
        values[2+3*i]=end.x;
        values[3+3*i]=end.y;
        values[4+3*i]=end.blocked;
    }
#else
    values[0]=activeStatus().lock<0 ? 120 : activeStatus().enemies[activeStatus().lock].x;
    values[1]=activeStatus().lock<0 ? 80 : activeStatus().enemies[activeStatus().lock].y;
    for (int i=0;i<3;++i) {
        values[2+3*i]=120;
        values[3+3*i]=activeStatus().block ? 69 : 157;
        values[4+3*i]=activeStatus().block;
    }
#endif
    return reinterpret_cast<uintptr_t>(values);
}
#endif
