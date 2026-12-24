#include "encounter.hpp"
#include "station.hpp"

namespace {
using namespace station;
constexpr int radius=movement.body.radius, minGap=768;
bool passage(int x,int z) {
    return z>=rooms[0].start+minGap+64 && (z<gate.z-radius || z>gate.z+minGap ||
           (x-radius>=gate.left && x+radius<=gate.right));
}

void damp(int target,int& current,int& velocity,int zoom,int limit,bool snap) {
    int delta=target-current;
    if (snap || (__builtin_abs(delta)<=2 && __builtin_abs(velocity)<=2)) {
        current=target;
        velocity=0;
        return;
    }
    velocity=(velocity*3+delta*(6+zoom))/16;
    if (!velocity) velocity=delta>0 ? 1 : -1;
    current=clamp(current+velocity,target-limit,target+limit);
}

enum Pose { Idle=2, StepL, PassL, StepR, PassR, RunL, RunR, StrafeL, StrafeR,
            Cover, Rise, Plant, Tuck, Raise, Sight, Kick, Swap };
static_assert(level::mapThings[playerSlot].type==1 && level::thingTypes[1].spawnState==Cover &&
              level::thingTypes[2].spawnState==Sight && level::runtime.spriteStates.count==Swap+1);
}

void Follow::update(World& w,int zoom,int ground,bool snap) {
    const auto& p=w.actor(playerSlot);
    const int px=p.x.raw(), pz=p.z.raw();
    damp(px,x,vx,zoom,112-zoom*10,snap);
    damp(pz,z,vz,zoom,144-zoom*14,snap);
    damp(ground+(p.y.raw()-ground)/4,y,vy,0,128,snap);
    const int gap=1536-88*zoom;
    int eyeZ=clamp(z-gap,rooms[0].start+64,pz-minGap);
    int eyeX=x+608-26*zoom;
    // Constrain the boom at the jamb. Keep the eye in the new room
    // once there is room for the minimum trailing distance.
    if (pz>gate.z && eyeZ<=gate.z && pz-gate.z>minGap &&
        (px<gate.left || px>gate.right)) eyeZ=gate.z+1;
    const auto& r=rooms[sector(eyeZ)];
    eyeX=clamp(eyeX,r.left+64,r.right-64);
    if (eyeZ<=gate.z && pz>=gate.z)
        eyeX=clamp(eyeX,gate.left+32,gate.right-32);
    const int shortfall=clamp(gap-(pz-eyeZ),0,768);
    int eyeY=clamp(y+1152+5*zoom+shortfall/6,support(eyeZ)+64,r.ceiling-64);
    if (__builtin_abs(eyeZ-gate.z)<64) eyeY=clamp(eyeY,gate.bottom+32,gate.top-32);
    const SignedAngle pitch{int16_t(-2731+159*zoom-shortfall*2)};
    const Angle fov{uint16_t(angle60.raw()-182*zoom+shortfall*6)};
    if (snap || w.camera.x.raw()!=eyeX || w.camera.y.raw()!=eyeY || w.camera.z.raw()!=eyeZ ||
        w.camera.projection.pitch!=pitch || w.camera.projection.verticalFov!=fov)
        w.SetView(WorldX::fromRaw(eyeX),MapCoord::fromRaw(eyeY),MapCoord::fromRaw(eyeZ),pitch,fov);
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
