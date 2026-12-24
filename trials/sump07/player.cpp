#include "encounter.hpp"
#include "station.hpp"

namespace {
using namespace station;
constexpr int radius=128, height=1088, step=64, minGap=768;
constexpr int rearLimit=rooms[0].start+minGap+64;

bool fits(int x,int y,int z) {
    if (z<rearLimit || z+radius>rooms[1].end) return false;
    for (const auto& r: rooms) {
        if (z+radius<r.start || z-radius>r.end) continue;
        if (x-radius<r.left || x+radius>r.right || y+height>r.ceiling || y<r.floor)
            return false;
        if (z+radius>r.nearRail && z-radius<r.farRail && y<r.top) return false;
    }
    // Keep the narrow exit clear for the fixed-axis follow camera.
    return z<gate.z-radius || z>gate.z+minGap ||
           (x-radius>=gate.left && x+radius<=gate.right && y>=gate.bottom && y+height<=gate.top);
}

// A committed vault rises before crossing the leading edge and remains
// above the tread until the trailing foot has cleared the far edge.
int vaultHeight(int t,int lift) {
    const int k=t<=10 ? t : 20-t;
    return k<5 ? lift*k*(10-k)/25 : lift+(k-5)*(15-k)*4;
}
int vaultZ(int from,int to,int t) {
    return from+(to-from)*clamp(t-5,0,10)/10;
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
    auto& p=w.actor(playerSlot);
    int x=p.x.raw(), z=p.z.raw(), y=ground;
    const int oldX=x,oldZ=z;
    const auto& r=rooms[sector(z)];
    // A fixed forward view needs room to keep the nearest live target
    // in front of the muzzle. Apply the same limit to vault landings.
    int forwardLimit=rooms[1].end-radius;
    for (int i=0;i<3;++i) {
        if (enemies[i].health) {
            forwardLimit=w.actor(i).z.raw()-832;
            break;
        }
    }
    if (!travel) {
        const int dx=!!(keys&Right)-!!(keys&Left), dz=!!(keys&Push)-!!(keys&Back);
        const bool run=(keys&Sprint) && !(keys&Aim);
        int speed=keys&Aim ? 32 : run ? 112 : 64;
        if (dx && dz) speed=(speed*181+128)>>8;
        // Axis-separated sweep. Substeps are shorter than the footprint,
        // so a sprint cannot skip a thin rail or cross a closed jamb.
        for (int left=speed;left>0 && (dx || dz);left-=32) {
            const int d=left<32 ? left : 32;
            if (dx && fits(x+dx*d,y,z)) x+=dx*d;
            const int next=z+dz*d, floor=support(next);
            if (!dz || __builtin_abs(floor-y)>step || !fits(x,floor,next)) continue;
            if (next<=forwardLimit) { z=next; y=floor; }
        }
        ground=y;
        side=x==oldX ? 0 : x>oldX ? 1 : -1;
        motion=x==oldX && z==oldZ ? Stand : run ? Run : Walk;
        if (motion!=Stand) stride=(stride+(z<oldZ ? -speed : speed)+1024)%1024;
        const auto& room=rooms[sector(z)];
        const bool front=z<room.nearRail;
        const int distance=front ? room.nearRail-z : z-room.farRail;
        cover=front && distance<=256;
        canVault=distance<=256 && !reload && !(keys&Aim);
        if (canVault) {
            launch=z;
            landing=front ? room.farRail+192 : room.nearRail-192;
            const int lift=room.top-ground;
            for (int t=1;t<=vaultTicks;++t) {
                const int dest=vaultZ(launch,landing,t);
                if (!fits(x,ground+vaultHeight(t,lift),dest)) { canVault=0; break; }
            }
            if (landing>forwardLimit || support(landing)!=ground) canVault=0;
        }
        if (canVault && (keys&Action) && !(previous&Action)) travel=1;
    }
    if (travel) {
        motion=Vault;
        z=vaultZ(launch,landing,travel);
        y=ground+vaultHeight(travel,r.top-ground);
        cover=canVault=0;
        if (++travel>vaultTicks) travel=0;
    }
    p.x=WorldX::fromRaw(x);
    p.y=MapCoord::fromRaw(y);
    p.z=MapCoord::fromRaw(z);
    p.sector=sector(z);
    aiming=(keys&Aim) && motion!=Vault;
    zoom=clamp(zoom+(aiming ? 1 : -1),0,zoomTicks);
    crouch=motion==Vault ? 0 : clamp(crouch+(cover && !aiming ? 1 : -1),0,rise);
    previous=keys;
}

void Status::animate(World& w) {
    auto& p=w.actor(playerSlot);
    // Sleeping guards are only previewed from inside the approach to
    // the opening. Reserve the outer lanes for the active encounter.
    const bool preview=p.x.raw()>=gate.left+radius && p.x.raw()<=gate.right-radius;
    for (int i=1;i<3;++i)
        w.actor(i).active=enemies[i].health && (phase!=Intake || preview);
    const int distance=p.z.raw()-w.camera.z.raw();
    close=motion!=Vault && zoom>=(close ? 6 : 7) && distance<=(close ? 1100 : 1010);
    int pose=Idle;
    if (close) pose=reload ? Swap : recoil>=3 ? Kick : Sight;
    else if (motion==Vault) pose=travel>=7 && travel<=16 ? Tuck : Plant;
    else if (crouch>=5) pose=Cover;
    else if (crouch>=2) pose=Rise;
    else if (aiming || reload || recoil) pose=Raise;
    else if (motion!=Stand) {
        if (side && (stride&256)) pose=side<0 ? StrafeL : StrafeR;
        else if (motion==Run) pose=(stride&512) ? RunL : RunR;
        else pose=StepL+(stride>>8);
    }
    p.type=close ? 2 : 1;
    play::SetMobjState(level::runtime,p,pose);
    w.spritePlan={playerSlot,lock<0 ? InvalidMobjId : MobjId(lock),hudEntries,hudCycles,
                  int16_t(close ? 512 : 0)};
}
