#include "encounter.hpp"
#include "station.hpp"

namespace {
using namespace station;
constexpr int radius=movement.body.radius, minGap=viewConfig.minimum;
bool passage(int x,int z) {
    return z>=profile::firstZ+minGap+64 && (z<gate.z-radius || z>gate.z+minGap ||
           (x-radius>=gate.left && x+radius<=gate.right));
}

enum Pose { Idle=2, StepL, PassL, StepR, PassR, RunL, RunR, StrafeL, StrafeR,
            Cover, Rise, Plant, Tuck, Raise, Sight, Kick, Swap };
static_assert(level::mapThings[playerSlot].type==1 && level::thingTypes[1].spawnState==Cover &&
              level::thingTypes[2].spawnState==Sight && level::runtime.spriteStates.count==Swap+1);
}

void Status::move(World& w,unsigned keys) {
    play::PlayerCommand cmd{bool(keys&Right)-bool(keys&Left),bool(keys&Push)-bool(keys&Back),
                            bool(keys&Sprint),bool(keys&Aim),bool(keys&Action),bool(reload)};
    cmd.allowed=passage;
    for (int i=0;i<3;++i) {
        if (enemies[i].health) {
            cmd.forwardLimit=w.actor(i).z.raw()-832;
            break;
        }
    }
    w.Tick(runner,movement,cmd);
}

void Status::animate(World& w) {
    auto& p=w.actor(playerSlot);
    // Sleeping guards are only previewed from inside the approach to
    // the opening. Reserve the outer lanes for the active encounter.
    const bool preview=p.x.raw()>=gate.left+radius && p.x.raw()<=gate.right-radius;
    for (int i=1;i<3;++i)
        w.actor(i).active=enemies[i].health && (phase!=Intake || preview);
    const int distance=p.z.raw()-w.camera.z.raw();
    close=runner.motion!=Vault && runner.zoom>=(close ? 6 : 7) && distance<=(close ? 1100 : 1010);
    int pose=Idle;
    if (close) pose=reload ? Swap : recoil>=3 ? Kick : Sight;
    else if (runner.motion==Vault) pose=runner.travel>=7 && runner.travel<=16 ? Tuck : Plant;
    else if (runner.crouch>=5) pose=Cover;
    else if (runner.crouch>=2) pose=Rise;
    else if (runner.aiming || reload || recoil) pose=Raise;
    else if (runner.motion!=play::Stand) {
        if (runner.side && (runner.stride&256)) pose=runner.side<0 ? StrafeL : StrafeR;
        else if (runner.motion==Run) pose=(runner.stride&512) ? RunL : RunR;
        else pose=StepL+(runner.stride>>8);
    }
    p.type=close ? 2 : 1;
    play::SetMobjState(level::runtime,p,pose);
    w.spritePlan={playerSlot,lock<0 ? InvalidMobjId : MobjId(lock),hudEntries,hudCycles,
                  int16_t(close ? 512 : 0)};
}
