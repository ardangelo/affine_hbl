#include "game/shop/Encounter.hpp"
#include "game/shop/Corner.hpp"
#include <cassert>
#include <cstdio>

namespace {
using namespace shop;
constexpr unsigned select=event::mask(event::Key::Select);
constexpr unsigned aim=event::mask(event::Key::R);

void handoff(World& world,Session& session) {
    auto& s=session.status;
    s.reset(world,true);
    session.mode=Running;
    auto& player=world.actor(playerSlot);
    auto& partner=s.teammate;
    const auto start=player;
    const auto kane=partner.actor;
    s.health=2;
    s.recovery=25;
    s.ammo=1;
    partner.rounds=2;
    partner.actor.facing=Angle{16384};
    s.tactics[0].aimKane=true;
    s.enemies[0].untilShot=9;
    session.input(world,aim|select,select);
    assert(session.mode==Running && s.playingKane && world.spritePlan.playingKane);
    assert(world.spritePlan.fullBody && world.spritePlan.weapon==Rifle);
    assert(player.x==kane.x && player.z==kane.z && partner.actor.x==start.x && partner.actor.z==start.z);
    assert(world.heading.axis()==1 && s.health==3 && partner.health==2);
    assert(s.weapon==Rifle && s.ammo==2 && partner.rounds==weapons[Rifle].capacity);
    assert(!s.tactics[0].aimKane && s.runner.bound && s.runner.slot==playerSlot);
    session.input(world,aim|select,0);
    assert(s.playingKane);
    session.input(world,aim|select,select);
    assert(!s.playingKane && !world.spritePlan.playingKane && session.mode==Running);
    assert(world.spritePlan.fullBody && world.spritePlan.weapon==Pistol);
    assert(s.health==2 && s.weapon==Pistol && s.ammo==1 && partner.rounds==2);
    assert(s.tactics[0].aimKane);
    session.input(world,select|event::mask(event::Key::B),select);
    assert(session.mode==Paused);
    session.input(world,select,select);
    assert(session.mode==Running);
}

void magazines(World& world,Session& session) {
    auto& s=session.status;
    s.reset(world,true);
    s.ammo=1;
    s.rounds[Rifle]=2;
    s.reload=8;
    s.aim={100,150,200};
    assert(s.swapRoles(world));
    auto& partner=s.teammate;
    assert(partner.rounds==2 && partner.reload==0 && partner.sight.x==100);
    // The AI spends a rifle round while the pistol is stowed.
    --partner.rounds;
    s.ammo=1;
    assert(s.swapRoles(world));
    assert(s.weapon==Pistol && s.ammo==1 && s.reload==8);
    assert(s.rounds[Rifle]==1 && partner.rounds==1);
    s.equip(world,1);
    assert(s.weapon==Rifle && s.ammo==1);
    s.ammo=0;
    s.reload=15;
    assert(s.swapRoles(world));
    assert(partner.rounds==0 && partner.reload==15);
}

void restrictions(World& world,Session& session) {
    auto& s=session.status;
    s.reset(world,true);
    s.teammate.nav.vault=1;
    assert(!s.swapRoles(world));
    s.teammate.nav.vault=0;
    s.runner.travel=1;
    assert(!s.swapRoles(world));
    s.runner.travel=0;
    s.teammate.health=0;
    s.teammate.down=40;
    assert(!s.swapRoles(world));
    assert(!s.playingKane);
    s.reset(world,true);
    assert(s.swapRoles(world));
    session.input(world,event::mask(event::Key::Start),event::mask(event::Key::Start));
    assert(!s.playingKane && !world.spritePlan.playingKane);
}

void aimingCamera(World& world,Session& session) {
    auto& s=session.status;
    for (int role=0;role<2;++role) {
        s.reset(world,true);
        if (role) assert(s.swapRoles(world));
        assert(s.playingKane==bool(role));
        auto& player=world.actor(playerSlot);
        // Open stretches beyond both turns, clear of the jamb and shelves.
        // Disable handheld sway so we can check every step of the lens blend.
        for (int leg=1;leg<=2;++leg) {
            world.heading.leg=player.sector=leg;
            player.x=WorldX{};
            player.z=MapCoord::fromRaw(leg==1 ? 7424 : 12288);
            for (int step=0;step<=zoomTicks;++step) {
                s.runner.zoom=step;
                assert(s.follow(world,0,true));
                const int normal=viewConfig.normal.fov;
                const int fov=normal+(viewConfig.aim.fov-normal)*step/zoomTicks;
                assert(world.camera.projection.verticalFov.raw()==fov);
            }
            assert(player.z.raw()-world.camera.z.raw()==viewConfig.aim.distance);
        }
    }
}

void movementTest(World& world,Session& session) {
    auto& s=session.status;
    s.reset(world,true);
    s.ceaseFire=255;
    auto& p=world.actor(playerSlot);
    auto& k=s.teammate;
    assert(s.swapRoles(world));
    const int x=p.x.raw();
    s.advance(world,Right);
    assert(p.x.raw()>x && k.actor.x.raw()==0);
    s.advance(world,Action);
    assert(s.cover.attached==Rail);
    s.advance(world,0);
    s.advance(world,Action|Push);
    assert(s.runner.travel);
    for (int i=0;i<22;++i) s.advance(world,0);
    assert(p.z.raw()>firstRail && !s.runner.travel);
    assert(s.swapRoles(world));
    assert(!s.playingKane && k.actor.z.raw()>firstRail);
}
}

int main() {
    World world;
    shop::Session session;
    shop::prepareCorner();
    handoff(world,session);
    magazines(world,session);
    restrictions(world,session);
    aimingCamera(world,session);
    movementTest(world,session);
    std::puts("Role handoff, health, ammunition, committed targeting, controls and vault passed");
}
