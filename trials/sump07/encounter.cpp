#include "encounter.hpp"
#include "station.hpp"
#include "game/play/PlayerAnimation.hpp"
#include <initializer_list>

namespace {
using namespace station;
using play::nameId;
static_assert(level::runtime.mapThings.count==4 && level::mapThings[0].stableId==nameId("Lookout") &&
              level::mapThings[1].stableId==nameId("Mechanic") && level::mapThings[2].stableId==nameId("Chief") &&
              level::mapThings[playerSlot].stableId==nameId("Runner"));

constexpr auto watch=play::stateNamed("watch"), swap=play::stateNamed("reload");
static_assert(watch!=bsp::InvalidId && swap!=bsp::InvalidId);
constexpr int targetHeight=768;
constexpr int muzzleOffset=56;

bool clearPath(const Mobj& p,int dx,int height,const Mobj& guard) {
    return guard.z>p.z && spatial::clearSegment(
        {p.x.raw()+dx,p.y.raw()+height,p.z.raw(),p.sector},
        {guard.x.raw(),guard.y.raw()+targetHeight,guard.z.raw(),guard.sector});
}
}

bool Status::engaged(int i) const {
    return enemies[i].health>0 && (i ? phase==Turbines || phase==Crossing : phase==Intake);
}

void Status::project(World& world) {
    // Run after rendering while the actor overlay is resident. HUD pixels
    // are output only and cannot feed back into selection or damage.
    for (int i=0;i<3;++i) {
        auto& g=enemies[i];
        g.x=g.y=-256;
        if (!engaged(i)) continue;
        const auto& actor=world.actor(i);
        ProjectedPoint point{};
        if (projectWorldPoint(world.camera,actor.x,actor.y+MapCoord::fromRaw(targetHeight),
                              actor.z,point)) {
            g.x=point.xQ8>>8;
            g.y=point.yQ8>>8;
        }
    }
}

void Status::reset(World& world) {
    TicCommand command{};
    command.reset=true;
    world.Tick(command);
    *this={};
    health=3;
    ammo=magazine;
    for (int i=0;i<3;++i) {
        enemies[i].health=i==2 ? 3 : 2;
        enemies[i].untilShot=i==2 ? 100 : i==1 ? 68 : 52;
    }
    lock=-1;
    if (!runner.bind(world,playerSlot,movement)) { phase=Lost; return; }
    camera.update(world,runner,movement,viewConfig,true);
    animate(world);
}

void Status::advance(World& world,unsigned keys) {
    if (phase>=Won) return;
    ++ticks;
    for (int* timer: {&cooldown,&recoil,&hurt,&hit,&block})
        if (*timer) --*timer;
    if (reload && !--reload) ammo=magazine;
    if (!runner.travel && (keys&Reload) && ammo<magazine && !reload && !recoil) reload=reloadTime;

    move(world,keys);
    const auto& p=world.actor(playerSlot);
    if (!enemies[0].health) {
        phase=p.z.raw()>=station::gate.z ? Turbines :
              runner.travel || p.z.raw()>station::firstRail ? Crossing : Clear;
    }
    const int last=lock;
    lock=-1;
    obstructed=0;
    int score=32767;
    const int muzzle=800-runner.crouch*84;
    for (int i=0;runner.aiming && i<3;++i) {
        if (!engaged(i)) continue;
        const auto& a=world.actor(i);
        const int range=a.z.raw()-p.z.raw();
        const int offset=__builtin_abs(a.x.raw()-p.x.raw()-muzzleOffset);
        const int error=offset-(i==last ? 64 : 0);
        if (range<=0 || error>224+range/20 || error>=score) continue;
        if (!clearPath(p,muzzleOffset,muzzle,a)) { obstructed=1; continue; }
        lock=i;
        score=error;
    }
    if (lock>=0) obstructed=0;
    // Holding R+A on entry waits for the muzzle to rise above the rail.
    if (runner.aiming && (keys&Action) && !obstructed && runner.crouch<4 && !reload && !cooldown && ammo) {
        --ammo;
        ++shots;
        cooldown=10;
        recoil=4;
        if (lock>=0) {
            hit=6;
            if (!--enemies[lock].health) {
                play::RemoveMobj(world.actor(lock));
                if (!lock) phase=p.z.raw()>station::firstRail ? Crossing : Clear;
                else if (!enemies[1].health && !enemies[2].health) phase=Won;
                lock=-1;
            }
        }
    }
    for (int i=0;i<3;++i) {
        if (!engaged(i)) continue;
        auto& g=enemies[i];
        auto& actor=world.actor(i);
        if (!--g.untilShot) {
            g.untilShot=cycle;
            if (!clearPath(p,0,832-runner.crouch*92,actor)) block=9;
            else {
                hurt=10;
                operatorMotion.hitSide=actor.x<p.x ? -1 : 1;
                if (!--health) { phase=Lost; break; }
            }
            play::SetMobjState(level::runtime,actor,swap);
        } else if (g.untilShot==cycle-40) play::SetMobjState(level::runtime,actor,watch);
    }
    follow(world,keys);
    animate(world);
}

bool Status::follow(World& world,unsigned keys,bool snap) {
    const auto& p=world.actor(playerSlot);
    auto view=viewConfig;
    // Bring the eye through the sluice before the runner settles at the
    // next rail. A six-unit boom would stop 1/4 unit behind its jamb.
    const int past=p.z.raw()-gate.z;
    if (past>0) view.normal.distance-=past<1024 ? past/4 : 256;
    if (keys&HandCam) {
        static_assert(zoomTicks==8 && reloadTime==36);
        const int rearSpace=p.z.raw()-profile::firstZ-view.normal.distance-view.normal.lagZ-view.margin-16;
        operatorMotion.apply(view,runner,ticks,recoil,hurt,reload,rearSpace);
    } else {
        operatorMotion={};
    }
    const int previous=world.camera.x.raw();
    if (!camera.update(world,runner,movement,view,snap)) return false;
    // Both rooms have a flat X profile. Slide inward before reaching the
    // jamb, then release the shoulder as the eye crosses the opening.
    auto& eye=world.camera;
    const auto& room=spatial::bounds(world.diagnostics.currentSector);
    const int dz=eye.z.raw()-gate.z;
    const int inset=320+(dz < -256 ? dz+256 : 0);
    int lo=room.left+256, hi=room.right-256;
    if (dz<=0) {
        if (lo<gate.left+inset) lo=gate.left+inset;
        if (hi>gate.right-inset) hi=gate.right-inset;
    } else if (!snap) {
        // Limit the catch-up step when the portal no longer clips X.
        if (lo<previous-128) lo=previous-128;
        if (hi>previous+128) hi=previous+128;
    }
    const int x=eye.x.raw();
    eye.x=WorldX::fromRaw(x<lo ? lo : x>hi ? hi : x);
    return true;
}
