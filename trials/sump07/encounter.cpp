#include "encounter.hpp"
#include "station.hpp"
#include <initializer_list>

namespace {
using namespace station;
constexpr unsigned id(const char* name) {
    unsigned hash=2166136261u;
    while (*name) hash=(hash^*name++)*16777619u;
    return hash;
}
static_assert(level::runtime.mapThings.count==4 && level::mapThings[0].stableId==id("Lookout") &&
              level::mapThings[1].stableId==id("Mechanic") && level::mapThings[2].stableId==id("Chief") &&
              level::mapThings[playerSlot].stableId==id("Runner"));

constexpr int targetHeight=768;
constexpr int muzzleOffset=56;

// Trace in world coordinates. Test both edges of each tread and the
// transparent gate rectangle by cross multiplication, without division.
bool clearPath(const Mobj& p,int dx,int height,const Mobj& guard) {
    const int z=p.z.raw(), end=guard.z.raw(), span=end-z;
    if (span<=0) return false;
    const int y=p.y.raw()+height, dy=guard.y.raw()+targetHeight-y;
    auto at=[&](int plane) { return y*span+dy*(plane-z); };
    for (const auto& room: rooms) {
        if (z>=room.farRail || end<=room.nearRail) continue;
        const int top=room.top*span;
        if (at(clamp(room.nearRail,z,end))<=top || at(clamp(room.farRail,z,end))<=top)
            return false;
    }
    if (z<=gate.z && end>gate.z) {
        const int x=p.x.raw()+dx;
        const int u=x*span+(guard.x.raw()-x)*(gate.z-z);
        if (u<gate.left*span || u>=gate.right*span ||
            at(gate.z)<gate.bottom*span || at(gate.z)>gate.top*span) return false;
    }
    return true;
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
    ground=world.actor(playerSlot).y.raw();
    move(world,0);
    crouch=cover ? rise : 0;
    camera.update(world,zoom,ground,true);
    animate(world);
}

void Status::advance(World& world,unsigned keys) {
    if (phase>=Won) return;
    ++ticks;
    for (int* timer: {&cooldown,&recoil,&hurt,&hit,&block})
        if (*timer) --*timer;
    if (reload && !--reload) ammo=magazine;
    if (!travel && (keys&Reload) && ammo<magazine && !reload && !recoil) reload=reloadTime;

    world.Tick();
    move(world,keys);
    const auto& p=world.actor(playerSlot);
    if (!enemies[0].health) {
        phase=p.z.raw()>=station::gate.z ? Turbines :
              travel || p.z.raw()>station::rooms[0].nearRail ? Crossing : Clear;
    }
    const int last=lock;
    lock=-1;
    obstructed=0;
    int score=32767;
    const int muzzle=800-crouch*84;
    for (int i=0;aiming && i<3;++i) {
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
    if (aiming && (keys&Action) && !obstructed && crouch<4 && !reload && !cooldown && ammo) {
        --ammo;
        ++shots;
        cooldown=10;
        recoil=4;
        if (lock>=0) {
            hit=6;
            if (!--enemies[lock].health) {
                play::RemoveMobj(world.actor(lock));
                if (!lock) phase=p.z.raw()>station::rooms[0].nearRail ? Crossing : Clear;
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
            if (!clearPath(p,0,832-crouch*92,actor)) block=9;
            else {
                hurt=10;
                if (!--health) { phase=Lost; break; }
            }
            play::SetMobjState(level::runtime,actor,1);
        } else if (g.untilShot==cycle-40) play::SetMobjState(level::runtime,actor,0);
    }
    camera.update(world,zoom,ground,false);
    animate(world);
}
