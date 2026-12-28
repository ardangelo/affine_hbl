#ifdef SHOP_GAME
#include "Encounter.hpp"
#include "Itinerary.hpp"
#if defined(SHOP_AUDIO) || defined(SHOP_LONGPLAY)
#include "Patrol.hpp"
#endif
#include "Layout.hpp"
#include "system/Optimize.hpp"
#include "game/render/Elbow.hpp"
#include "Corner.hpp"
#include "math/division.hpp"
#include "game/play/PlayerAnimation.hpp"
#include <initializer_list>

namespace shop {
#ifdef SHOP_ELBOW
namespace bend = turns::elbow;
#endif
namespace {
using play::nameId;
static_assert(level::runtime.mapThings.count==4 && level::mapThings[0].stableId==nameId("Lookout") &&
              level::mapThings[1].stableId==nameId("Mechanic") && level::mapThings[2].stableId==nameId("Chief") &&
              level::mapThings[playerSlot].stableId==nameId("Runner"));

constexpr int muzzleOffset=56;

#ifdef SHOP_ELBOW
// Test the chest first, then the head and both shoulders. Use the
// target's local lateral axis even when firing on the return trip.
GBA_OPTIMIZE("Os") bool exposed(bend::Contact from,const Mobj& target,int leg,int height,
                                int lift,bend::Contact* point,int lean=0,bool end=false) {
    constexpr int shoulder=movement.body.radius;
    const int offsets[]={0,0,-shoulder,shoulder};
    // Windup checks the same body samples against the scenery. Actual
    // shots also need the room trace and a contact for hit feedback.
    for (int sample=0;sample<4;++sample) {
        const int side=lean+offsets[sample];
        const auto to=bend::contact(leg,target.x.raw()+(end ? 0 : side),
                        target.y.raw()+height+(sample==1 ? lift : 0),target.z.raw()-(end ? side : 0));
        bend::Contact obstruction;
        if (point ? !bend::blocked(from,to,obstruction) : !bend::screened(from,to)) {
            if (point) *point=to;
            return true;
        }
        if (point && !sample) *point=obstruction;
    }
    return false;
}
#else
bool clearPath(const Mobj& p,int dx,int height,const Mobj& guard) {
    return spatial::clearSegment(
        {p.x.raw()+dx,p.y.raw()+height,p.z.raw(),p.sector},
        {guard.x.raw(),guard.y.raw()+targetHeight,guard.z.raw(),guard.sector});
}
#endif
}

bool Status::engaged(int i) const {
#ifdef SHOP_ELBOW
    return enemies[i].health && (!i || alerted);
#else
    return enemies[i].health>0 && (i ? phase==Gallery || phase==Crossing : phase==Arcade);
#endif
}

GBA_OPTIMIZE("Os") void Status::project(World& world) {
    // Project against the final drawing eye after rendering. HUD pixels
    // are output only and cannot feed back into selection or damage.
#ifdef SHOP_ELBOW
    if (recovery>recoveryDelay-arcLife)
        threatDirection(world,source,lateral,forward);
    aimX=world.spritePlan.sightX;
    aimY=world.spritePlan.sightY;
    // A solid kiosk can hide the whole guard even when the projected
    // chest is on screen. Suppress markers during the doorway fade too.
    const auto shown=shade ? 0u : admittedActors(world.spriteDiagnostics);
#endif
    for (int i=0;i<3;++i) {
        auto& g=enemies[i];
        g.x=g.y=-256;
        if (!engaged(i) && lock!=i) continue;
#ifdef SHOP_ELBOW
        if (!(shown&(1u<<i)) || tactics[i].duck==rise || world.actor(i).sector!=world.heading.leg) continue;
#endif
#ifdef SHOP_ELBOW
        if (g.untilShot>cycle-6) {
            auto& end=incoming[i];
            end.x=end.y=-256;
            projectContact(end.point,end.x,end.y);
        }
#endif
        int x, y;
        if (guardPoint(world,i,x,y)) { g.x=x; g.y=y; }
    }
}

// A paused change consumes no tic. Only the current magazine lives in
// ammo (the replay ABI). An interrupted reload never grants ammunition.
void Status::equip(World& w,int direction) {
    if (!direction) return;
    rounds[weapon]=ammo;
    weapon=Weapon((weapon+(direction>0 ? 1 : WeaponCount-1))%WeaponCount);
    ammo=rounds[weapon];
    reload=recoil=hit=obstructed=0;
    lock=-1;
    bHeld=chord=false;
    if (weapon==Unarmed) runner.aiming=runner.zoom=0;
#ifdef SHOP_ELBOW
    laser=aimLeft=false;
    aimBlend=4;
    raise=yaw=pitch=swayX=swayY=0;
#endif
    animate(w);
}

void Status::reset(World& world) {
    TicCommand command{};
    command.reset=true;
    world.Tick(command);
    *this=Status{};
    health=3;
    ammo=magazine;
    for (int i=0;i<3;++i) {
        enemies[i].health=i==2 ? 3 : 2;
        enemies[i].untilShot=i==2 ? 100 : i==1 ? 68 : 52;
    }
#ifdef SHOP_ELBOW
    bend::bank=bend::Stock;
    for (int i=0;i<8;++i) {
        const int slot=i<2 ? i : (i-2)%3;
        auto& post=i<2 ? reserve[i] : relief[i>=5][slot];
        post.actor=world.actor(slot);
        const auto& row=i>=5 ? level::cameraPath::street : level::cameraPath::market;
        const auto& b=i<2 ? bend::partitions[i ? 6 : 1] : row[1+slot*2];
        const int z=b.z1+movement.body.radius;
        post.actor.sector=2;
        post.actor.x=WorldX::fromRaw((b.x0+b.x1)/2);
        post.actor.z=MapCoord::fromRaw(z);
        post.actor.y=MapCoord::fromRaw(bend::groundAt(z));
        post.guard={-256,-256,2,52};
    }
#endif
    lock=-1;
    if (!runner.bind(world,playerSlot,movement)) { phase=Lost; return; }
#ifdef SHOP_FOLDED
    controls(world,0);
#ifdef SHOP_ELBOW
    runner.crouch=0;
    cover.probe(world,*this);
#endif
    follow(world,0,true);
#else
    camera.update(world,runner,movement,viewConfig,true);
#endif
    animate(world);
}

#ifdef SHOP_FOLDED
namespace {
#ifdef STAGE_CAMERA
namespace track = draft;
#else
namespace track = level::cameraPath;
#endif

}
#endif

unsigned Status::controls(World& w,unsigned keys) {
#ifdef SHOP_FOLDED
    auto& h = w.heading;
    flipped = false;
    bool flip = false;
#ifdef SHOP_ELBOW
    int requested=0;
    if ((keys&Reload) && !(keys&Back) && (keys&(Left|Right))) {
        if (!chord) requested=bool(keys&Right)-bool(keys&Left);
        chord=true;
        keys&=~(Left|Right);
    }
#endif
    if (keys&Reload) {
        if (!chord && (keys&Back)) {
            chord = true;
            flip = true;
        }
        bHeld = true;
        keys &= ~(Reload|Back);
    } else if (bHeld) {
        if (!chord) keys |= Reload;
        bHeld = chord = false;
    }
#ifdef SHOP_ELBOW
    if (flip) requested=2;
    if (requested && !(cover.down || cover.rising || cover.crossing)) {
        h.pending=h.pending==requested ? 0 : requested;
        h.pendingFlip=h.pending==2;
    }
    if (h.orbit) {
        keys &= HandCam;
        if (++h.orbit==2*h.halfTime()) h.orbit=0;
    } else if (h.pending && !runner.travel && !reload && !recoil) {
        h.pan=h.pending;
        if (h.pan==2) {
            const auto& p=w.actor(playerSlot);
            const int lane=h.sideways ? bend::trigger(h.leg==2,false)-p.z.raw() : p.x.raw();
            if ((lane<0 || (!lane && h.leg!=1))!=h.backward) h.pan=-2;
        }
        h.pending=0;
        h.pendingFlip=false;
        h.orbit=1;
        keys &= HandCam;
    }
    if (h.orbit==h.halfTime()) {
        h.rotate(h.pan);
        handicam.approach=handicam.carry=handicam.coast=0;
        flipped=true;
    }
#else
    if (flip) h.pendingFlip = !h.pendingFlip;
    if (!h.elapsed && h.pendingFlip) {
        h.pendingFlip = false;
        h.backward = !h.backward;
        handicam.approach=handicam.carry=handicam.coast=0;
        flipped = true;
    }
    // Forward intent commits the crossing. The timer can finish at rest,
    // but neither standing on the line nor an about-face retriggers it.
    const unsigned next = h.leg-int(h.backward);
    if (!h.elapsed && !flipped && !runner.travel && (keys&Push) && !(keys&Back) &&
        next<level::cameraPath::count) {
        const int z = w.actor(playerSlot).z.raw();
        const auto& pad = track::paths[next];
        const bool reached=z>=pad.start && z<=pad.end;
        if (reached) {
            h.duration = level::cameraPath::pads[next].ticks;
            h.elapsed = 1;
        }
    }
    if (h.elapsed) {
        keys &= ~(Action|Left|Right|Sprint);
    }
#endif
    w.camera.reverse = h.backward;
    w.camera.passage = h.leg ? h.leg-1 : profile::gates;
#ifdef SHOP_ELBOW
    // On the return the north-facing boom extends into the camera
    // pocket behind the nominal end of the unfolded Arcade profile.
    if (!h.leg && h.backward) w.camera.passage=0;
#endif
#else
    (void)w;
#endif
    return keys;
}

#ifdef SHOP_ELBOW
// Both charts contain the flat apron before a door. Change coordinates
// there, well clear of the rail, with hysteresis for diagonal movement.
// The world position and compass heading are invariant under this swap.
static bool changeChart(World& w) {
    auto& h=w.heading;
    auto& p=w.actor(playerSlot);
    const int x=p.x.raw(), z=p.z.raw();
    const int index=h.leg==2 || (h.leg==1 && z>=gate.z);
    const bool returning=h.leg>index;
    if (returning && (z>=level::openings[index].z || bend::bank)) return false;
    const auto local=bend::rebase(index,x,z,returning);
    const int gap=level::openings[index].z-(returning ? z : local.z);
    const int lane=__builtin_abs(returning ? x : local.x);
    if (returning ? (gap<=768 && lane<=896) : (gap>512 || lane>768)) return false;
    const int step=returning ? -1 : 1;
    h.leg+=step;
    h.rotate(index ? step : -step);
    p.x=WorldX::fromRaw(local.x);
    p.z=MapCoord::fromRaw(local.z);
    p.sector=index;
    w.camera.reverse=h.backward;
    w.camera.passage=h.leg ? h.leg-1 : h.backward ? 0 : profile::gates;
    return true;
}

namespace {
// Low ready clears the counter on the fourth tic. A short overshoot
// settles with the last frames of the shoulder transition.
constexpr int16_t lift[]={-752,-616,-472,-322,-172,-110,-65,-31,-8,8,12,7,0};
constexpr int ready=4;
}

GBA_OPTIMIZE("Os") void Status::sight(World& w,unsigned keys) {
    const bool steady=laser && lock>=0;
    const bool entering=!raise;
    lock=-1;
    obstructed=0;
    laser=false;
    swayX=swayY=0;
    if (!runner.aiming || reload) {
        aimLeft=false;
        aimBlend=4;
        raise=0;
        yaw=runner.zoom ? yaw*3/4 : 0;
        pitch=runner.zoom ? pitch*3/4 : 0;
        return;
    }
    if (raise<12) ++raise;
    const auto& p=w.actor(playerSlot);
    const auto& h=w.heading;
    const int sign=h.backward ? -1 : 1;
    // Keep the physical line stable while the hands change shoulders.
    // A new raise begins on the last side used to slide or crawl.
    const bool startLeft=cover.left && (cover.attached==Rail || cover.down);
    const int side=startLeft ? -sign : sign;
    const int across=cover.inward() ? cover.lean() : side*muzzleOffset;
    const int x=p.x.raw()+(h.sideways ? sign*32 : across);
    const int z=p.z.raw()+(h.sideways ? -across : sign*32);
    const int height=cover.down ? 336 : muzzleHeight-runner.crouch*duckStep;
    const int y=p.y.raw()+height+(lift[raise]>>3);
    if (entering) {
        aimLeft=startLeft;
        aimBlend=aimLeft ? -4 : 4;
        yaw=pitch=0;
        // A neutral raise may square up to a nearby line of fire. Never
        // change bearing under a held sight or reach beyond nine degrees.
        if (!(keys&(Left|Right|Push|Back))) {
            int best=161;
            for (int i=0;i<3;++i) {
                const auto& a=w.actor(i);
                if (!enemies[i].health || h.leg!=a.sector) continue;
                const int dz=h.ahead(a.x.raw()-x,a.z.raw()-z);
                const int dx=h.right(a.x.raw()-x,a.z.raw()-z);
                if (dz<=0 || __builtin_abs(dx)*1024>=dz*best) continue;
                const int slope=sdiv(dx*1024,dz);
                best=__builtin_abs(slope);
                yaw=__builtin_abs(dx)<=64 ? 0 : slope;
                if (h.leg==2) {
                    const int grade=sdiv((a.y.raw()-p.y.raw())*1024,dz);
                    pitch=grade<-160 ? -160 : grade>160 ? 160 : grade;
                }
            }
        }
    }
    auto axis=[&](int value,int direction,int step,int limit) {
        value+=direction*(steady ? step/3 : step);
        return value<-limit ? -limit : value>limit ? limit : value;
    };
    yaw=axis(yaw,bool(keys&Right)-bool(keys&Left),48,1280);
    pitch=axis(pitch,bool(keys&Push)-bool(keys&Back),26,512);
    // Hysteresis keeps a small adjustment near center from shuffling
    // the gun back and forth. A planted lean always uses its open side.
    if (!cover.inward()) {
        if (yaw<=(startLeft ? 64 : -240)) aimLeft=true;
        if (yaw>=(startLeft ? 240 : -64)) aimLeft=false;
        if (aimLeft && aimBlend>-4) --aimBlend;
        if (!aimLeft && aimBlend<4) ++aimBlend;
    }
    swayX=Handheld::arc(unsigned(ticks)*5)>>2;
    swayY=Handheld::arc(unsigned(ticks)*7+301)>>2;
    laser=runner.crouch<3;
    if (!laser) {
        obstructed=bool(keys&Action);
        return;
    }
    const auto from=bend::contact(h.leg,x,y,z);
    const int dx=yaw+swayX;
    const int dy=pitch+lift[raise]+swayY+recoil*16;
    const auto to=bend::contact(h.leg,x+h.ahead(16384,dx*16),y+dy*16,z+h.right(16384,dx*16));
#ifdef SHOP_TEAM
    // The teammate competes in the same first-contact trace as cover
    // and guards. Put him first so he also blocks a coplanar guard.
    bend::Contact targets[4]{teammate.body()};
    for (int i=0;i<3;++i) {
        const auto& a=w.actor(i);
        if (a.active && enemies[i].health)
            targets[i+1]=bend::contact(a.sector,a.x.raw(),a.y.raw()-w.spritePlan.guardDrop[i],a.z.raw());
    }
    const int contact=bend::trace(from,to,aim,targets,4);
    if (contact==0) obstructed=1;
    if (contact>0) lock=contact-1;
#else
    bend::Contact targets[3]{};
    for (int i=0;i<3;++i) {
        const auto& a=w.actor(i);
        if (a.active && enemies[i].health)
            targets[i]=bend::contact(a.sector,a.x.raw(),a.y.raw()-w.spritePlan.guardDrop[i],a.z.raw());
    }
    const int contact=bend::trace(from,to,aim,targets);
    if (contact>=0) lock=contact;
#endif
    // The roof collision enclosure continues above the drawn parapets.
    // Preserve the shot and pose there, but leave no floating mark.
    const int rx=aim.x-from.x, ry=aim.y-from.y, rz=aim.z-from.z;
    beamRange=usqrt(rx*rx+ry*ry+rz*rz);
    if (contact==-2) beamRange=0;
    if (contact==-1 && h.leg<2 && aim.z<=bend::north) {
        const int top=aim.z==bend::north && aim.x>=bend::shutterCenter-bend::half ? bend::shutterY :
            aim.x==bend::wall && __builtin_abs(aim.z-bend::center)<bend::gate.right+480 ?
            bend::lintelY : bend::parapetY;
        if (aim.y>top) beamRange=0;
    }
    // Prone shots cannot pass through the counter at the runner's feet.
    if (cover.down && contact==-1 && __builtin_abs(aim.x-from.x)<3*256 && __builtin_abs(aim.z-from.z)<3*256)
        obstructed=1;
}
#endif

#ifdef SHOP_ELBOW
// Local reactions follow the simulation, never the current camera or
// the visible guards. A turn or a return through the door keeps the pose.
static bool nearSeller(const Mobj& a,int units) {
    const int dx=a.x.raw()-bend::fishSeller.x, dz=a.z.raw()-bend::fishSeller.z;
    return dx*dx+dz*dz<=units*units*65536;
}
#endif

#ifdef SHOP_TEAM
#include "Switch.inl"

void Status::reset(World& w,bool withAI) {
    reset(w);
    if (!withAI || phase==Lost) return;
    teamEnabled=true;
    teammate.tick(*this,w);
    animate(w);
}

// Single-controller runs share all three phases with independent play.
// Session interleaves these phases for two controllers and one guard roster.
GBA_OPTIMIZE("Os") void Status::advance(World& world,unsigned keys) {
    if (phase==Lost) return;
    travel(world,keys);
    maneuver(world);
    if (teamEnabled && !handoff) teammate.tick(*this,world);
    handoff=false;
    shoot(world);
    counterattack(world);
    finish(world);
}

GBA_OPTIMIZE("Os") void Status::travel(World& world,unsigned keys) {
#else

GBA_OPTIMIZE("Os") void Status::advance(World& world,unsigned keys) {
    if (phase==Lost) return;
#endif
    ++ticks;
    // A downed runner still sees the last shot's arc expire. Hold the
    // final color ramp and HP gain until the runner is back on foot.
    if (recovery && (recovery>recoveryStep || !(cover.down || cover.rising))) {
        if (!--recovery && ++health<3) recovery=recoveryStep;
    }
#ifdef SHOP_FOLDED
    auto& h = world.heading;
#ifndef SHOP_ELBOW
    if (h.elapsed && ++h.elapsed >= h.duration) {
        h.leg += h.backward ? -1 : 1;
        keys &= ~Sprint;
        h.elapsed = 0;
    }
#endif
#endif
#ifdef SHOP_ELBOW
    // Decode turn chords before diverting directional input to aim.
#ifdef SHOP_TEAM
    stick=keys;
#else
    const unsigned stick=keys;
#endif
#endif
    keys = controls(world,keys);
#ifdef SHOP_ELBOW
    if ((keys&Aim) && weapon) keys&=~(Left|Right|Push|Back);
    cover.input(world,*this,keys);
    // Keep physical edges across bends and orbits that mask the action.
    cover.held=stick&Action;
#endif
    if (weapon==Unarmed) {
        if (keys&Aim) keys&=~Action;
        keys&=~(Aim|Reload);
    }

    for (int* timer: {&cooldown,&recoil,&hurt,&hit,&block})
        if (*timer) --*timer;
    if (reload && !--reload) ammo=magazine;
    if (!runner.travel && (keys&Reload) && ammo<magazine && !reload && !recoil) reload=reloadTime;

#ifdef SHOP_ELBOW
    const int oldZ=world.actor(playerSlot).z.raw();
#endif
    move(world,keys);
#ifdef SHOP_ELBOW
    if (!h.orbit && !runner.travel && !cover.attached && changeChart(world)) {
        flipped=true;
        cover.probe(world,*this);
    }
    if (shade) --shade;
    if (h.leg==2 && !h.orbit) {
        const auto& p=world.actor(playerSlot);
        const bool entering=bend::bank!=bend::Street && p.z.raw()>=stockContact;
        const bool leaving=bend::bank && p.z.raw()<=bend::marketEntry;
        const int dz=h.right(bool(keys&Push)-bool(keys&Back),bool(keys&Right)-bool(keys&Left));
        if (((entering && dz>0) || (leaving && dz<0)) &&
            __builtin_abs(p.x.raw())<=bend::doorClearance) changeBank(world,entering);
        // The trailing eye passes beneath the lintel. Never leave the
        // player dark if they stop on the threshold or turn around.
        const bool forward=p.z.raw()>=oldZ;
        const int gap=forward ? stockContact-p.z.raw() : p.z.raw()-bend::marketEntry;
        const bool approaching=forward ? bend::bank!=bend::Street && p.z.raw()>oldZ : bend::bank!=bend::Stock;
        if (approaching && gap<672 && __builtin_abs(p.x.raw())<=bend::doorClearance)
            shade=6-(gap*6)/672;
    }
    if (emerge) shade=emerge--;
#endif
    const auto& p=world.actor(playerSlot);
    if (phase!=Won)
        phase=p.z.raw()>=gate.z ? Gallery :
              runner.travel || p.z.raw()>firstRail ? Crossing :
              enemies[0].health ? Arcade : Clear;
#ifdef SHOP_FOLDED
    turnHint = 0;
    if (!h.elapsed && !h.orbit && !h.sideways) {
        const int behind = h.leg-int(!h.backward);
        if ((keys&Back) && unsigned(behind)<level::cameraPath::count) {
            const auto& pad = track::paths[behind];
            if (h.backward ? p.z.raw()>=pad.end-32 : p.z.raw()<=pad.start+32)
                turnHint = AboutFace;
        }
        if ((h.leg==int(level::cameraPath::count) && !h.backward &&
             p.z.raw()>=stockContact-32) ||
            (!h.leg && h.backward && p.z.raw()<=profile::firstZ+viewConfig.minimum+96))
            turnHint = AboutFace;
    }
    bearing = h.axis();
    for (int i=0;i<h.leg;++i) bearing += track::paths[i].mirror ? -1 : 1;
    bearing &= 3;
    // A completed pan unlocks aiming immediately. Only enemy reaction
    // waits for exposure or a shot. The moving turn suspends both.
#ifdef SHOP_ELBOW
    if (h.leg==1 && !h.elapsed && p.z.raw()>=level::cameraPath::pads[0].exposure)
        alerted=true;
    if (phase!=Won && !enemies[0].health && (!h.leg || h.elapsed || !alerted)) phase=Clear;
#else
    if (phase!=Won && !enemies[0].health && (!h.leg || h.elapsed ||
        p.z.raw()<level::cameraPath::pads[0].exposure)) phase=Clear;
#endif
#endif
#ifdef SHOP_ELBOW
    if (h.leg==2 && !bend::bank) deploy(world);
#ifdef SHOP_TEAM
    command=keys;
    bank=bend::bank;
}

GBA_OPTIMIZE("Os") void Status::shoot(World& world) {
    const auto& p=world.actor(playerSlot);
    const auto& h=world.heading;
    const unsigned keys=command;
#else
    maneuver(world);
#endif
    sight(world,stick);
    const bool blind=cover.blind && !cover.crossing;
    if (blind) {
        // Blind fire has no sight. Use the extended arm, retain the
        // alternating wide shot, and test cover before spending a round.
        const int sign=h.backward ? -1 : 1;
        const int side=cover.left && cover.attached==Rail ? -sign : sign;
        const int reach=cover.inward() ? cover.lean() : side*muzzleOffset;
        const int x=p.x.raw()+(h.sideways ? 0 : reach);
        const int z=p.z.raw()-(h.sideways ? reach : 0);
        const auto from=bend::contact(h.leg,x,p.y.raw()+704,z);
        int score=32767;
        for (int i=0;i<3;++i) {
#ifdef SHOP_TEAM
            const bool eligible=independent ? world.actor(i).sector==h.leg : targetVisible(world,i);
            if (!enemies[i].health || !eligible) continue;
#else
            if (!enemies[i].health || !targetVisible(world,i)) continue;
#endif
            const auto& a=world.actor(i);
            const int range=h.ahead(a.x.raw()-x,a.z.raw()-z);
            const int offset=__builtin_abs(h.right(a.x.raw()-x,a.z.raw()-z));
            if (range<=0 || offset>=score || offset>(cover.inward() ? 256+range/3 : 224+range/20)) continue;
            if (!exposed(from,a,a.sector,targetHeight-world.spritePlan.guardDrop[i],160-16*tactics[i].duck,&aim)) continue;
            lock=i;
            score=offset;
        }
        if (lock<0) {
            const auto to=bend::contact(h.leg,x+h.ahead(1024,0),p.y.raw()+704,z+h.right(1024,0));
            obstructed=bend::blocked(from,to,aim);
        }
#ifdef SHOP_TEAM
        const auto ally=teammate.body();
        bend::Contact impact;
        if (bend::trace(from,aim,impact,&ally,1)==0) {
            aim=impact;
            obstructed=1;
            lock=-1;
        }
#endif
    }
    const bool firing=blind || (laser && raise>=ready);
#else
#ifdef SHOP_FOLDED
    const int sign=h.backward ? -1 : 1;
#else
    constexpr int sign=1;
#endif
    const int last=lock;
    lock=-1;
    obstructed=0;
    int score=32767;
    const bool blind=false;
    for (int i=0;runner.aiming && i<3;++i) {
        if (!engaged(i)) continue;
        const auto& a=world.actor(i);
        const int range=sign*(a.z.raw()-p.z.raw());
        const int offset=__builtin_abs(a.x.raw()-p.x.raw()-sign*muzzleOffset);
        const int error=offset-(i==last ? 64 : 0);
        if (range<=0 || error>224+range/20 || error>=score) continue;
        if (!clearPath(p,sign*muzzleOffset,muzzleHeight-runner.crouch*duckStep,a)) { obstructed=1; continue; }
        if (!targetVisible(world,i)) continue;
        lock=i;
        score=error;
    }
    if (lock>=0) obstructed=0;
    const bool firing=runner.aiming && runner.crouch<4;
#endif
    // Holding R+A on entry waits for the muzzle to rise above the rail.
    if (firing && (keys&Action) && !obstructed && !reload && !cooldown && ammo) {
#ifdef SHOP_ELBOW
        if (h.leg==1 && !alerted) {
            alerted=true;
            phase=Crossing;
        }
#endif
        // A blind shot alternates a wide and a centred round. Neither
        // bypasses a blocked trace or borrows a later aimed lock.
        if (blind && !(cover.blindShots++ & 1)) lock=-1;
        --ammo;
        ++shots;
        cover.blindRecoil=blind;
        cooldown=weapons[weapon].interval;
        recoil=4;
        if (lock>=0) {
            hit=6;
            if (!--enemies[lock].health) {
                play::RemoveMobj(world.actor(lock));
#ifdef SHOP_TEAM
                if (teamEnabled ? (!independent && defeated()==rosterSize) :
                    !(enemies[0].health || enemies[1].health || enemies[2].health)) phase=Won;
#else
                if (!(enemies[0].health || enemies[1].health || enemies[2].health)) phase=Won;
#endif
                else if (!lock) phase=p.z.raw()>firstRail ? Crossing : Clear;
                lock=-1;
            }
        }
    }
#ifdef SHOP_ELBOW
    if (blind) lock=-1;
#ifndef SHOP_TEAM
    counterattack(world);
#endif
    if (bend::bank==bend::Hall && !vendorHiding) {
        if (recoil==4 || alerted) vendorHiding=nearSeller(p,recoil==4 ? 8 : 5);
    }
#else
    for (int i=0;i<3;++i) {
        if (!engaged(i)) continue;
        auto& g=enemies[i];
        auto& actor=world.actor(i);
        if (!--g.untilShot) {
            g.untilShot=cycle;
            if (!clearPath(p,0,832-runner.crouch*92,actor)) block=9;
            else {
                hurt=10;
                recovery=recoveryDelay;
                handicam.hitSide=actor.x<p.x ? -1 : 1;
                if (health>healthFloor) --health;
            }
            play::SetMobjState(level::runtime,actor,guardPose(actor,true));
        } else if (g.untilShot==cycle-40) play::SetMobjState(level::runtime,actor,guardPose(actor,false));
    }
#endif
#ifdef SHOP_TEAM
}

GBA_OPTIMIZE("Os") void Status::finish(World& world,bool visible) {
    // Collision, aim, damage and route checks use body coordinates. Only
    // the displayed view needs a camera sweep. Re-anchor on a focus change.
    if (visible) follow(world,command,flipped || cameraSkipped);
    cameraSkipped=!visible;
#else
    follow(world,keys,flipped);
#endif
    animate(world);
#ifdef SHOP_ELBOW
    updateRoute(*this,world);
#endif
}

#ifdef SHOP_ELBOW
GBA_OPTIMIZE("Os") void Status::counterattack(World& w) {
    const auto& h=w.heading;
    const auto& p=w.actor(playerSlot);
    if (ceaseFire) --ceaseFire;
#ifdef SHOP_TEAM
    const auto& partner=teammate.actor;
    const bool withAI=teamEnabled && !independent;
    danger=teammate.danger=0;
#endif
    for (int i=0;i<3;++i) {
#ifdef SHOP_TEAM
        if (!(owners&(1<<i))) continue;
#endif
        if (!engaged(i)) continue;
        auto& g=enemies[i];
        auto& a=w.actor(i);
        auto& t=tactics[i];
        if (h.leg==2 && (bend::bank || (i<2 && reserve[i].deployed))) {
            const int dz=a.z.raw()-p.z.raw();
            if (dz>13*256 || dz< -10*256) {
                if (g.untilShot<=26) g.untilShot=27;
                continue;
            }
        }
        if (t.rush) --t.rush;
        if (g.untilShot==cycle-39) play::SetMobjState(level::runtime,a,guardPose(a,false));
        // Keep posture and lean consistent between windup and impact.
        const auto from=bend::contact(a.sector,a.x.raw(),a.y.raw()+targetHeight,a.z.raw());
        auto visible=[&](bend::Contact* point) {
            const int height=cover.down ? 224 : 832-runner.crouch*92;
            const int lift=cover.down ? 64 : 128-runner.crouch*12;
            const int lean=runner.aiming ? cover.lean() : 0;
            return exposed(from,p,h.leg,height,lift,point,lean,h.sideways && cover.inward());
        };
#ifdef SHOP_TEAM
        // Independent players are scored by Session. For AI play compare
        // exposure in the current chart before committing to either body.
        auto partnerVisible=[&](bend::Contact* point) {
            if (!withAI || !teammate.health || partner.sector!=a.sector || teammate.nav.vault)
                return false;
            const int chest=teammate.action==9 ? Kane::lowChest : targetHeight;
            // Check one sample to begin a windup across the aisle.
            // Resolve head and shoulder exposure at commitment and impact.
            if (!point) return !bend::screened(from,bend::contact(a.sector,
                partner.x.raw(),partner.y.raw()+chest,partner.z.raw()));
            return exposed(from,partner,a.sector,chest,120,point);
        };
        auto chooseKane=[&]() {
            if (!withAI || !teammate.health || partner.sector!=a.sector || teammate.nav.vault)
                return false;
            auto range=[&](const Mobj& target) {
                return __builtin_abs(a.z.raw()-target.z.raw())+
                       __builtin_abs(a.x.raw()-target.x.raw());
            };
            // A raised rifle draws fire, but a guard will not watch a
            // concealed opponent while the other is in the open.
            const int threat=teammate.recoil ? 768 : teammate.action==5 ? 384 : 0;
            const int penalty=teammate.action==9 ? 512 : 0;
            const bool nearer=range(partner)+penalty-threat<range(p);
            bend::Contact contact;
            if (!nearer && visible(&contact)) return false;
            return partnerVisible(&contact);
        };
#else
        auto partnerVisible=[](bend::Contact*) { return false; };
#endif
        if (g.untilShot<=27) {
            const bool deploying=(h.leg==2 && i && a.z.raw()<bend::panels()[0].z0-movement.body.radius &&
                                  __builtin_abs(a.x.raw())<4*256) ||
                (t.rush && __builtin_abs(a.z.raw()-p.z.raw())<4*256);
            if (h.leg!=a.sector || h.elapsed || h.orbit || t.vault || t.duck ||
                deploying || ceaseFire>26 || __builtin_abs(a.z.raw()-p.z.raw())>24*256 ||
                (h.leg==2 && g.untilShot>12 && !visible(nullptr) && !partnerVisible(nullptr))) {
                g.untilShot=27;
                continue;
            }
            if (h.ahead(a.x.raw()-p.x.raw(),a.z.raw()-p.z.raw())<0)
                turnHint=AboutFace;
        }
        if (--g.untilShot==12) {
            if (bend::bank==bend::Hall && nearSeller(a,8)) vendorHiding=true;
#ifdef SHOP_TEAM
            t.aimKane=independent ? playingKane : chooseKane();
            const auto& focus=withAI && t.aimKane ? partner : p;
            if (withAI) {
                if (t.aimKane) ++teammate.aimedAt;
                else ++teammate.aimedLynch;
            }
#else
            const auto& focus=p;
#endif
            t.aimX=focus.x.raw();
            t.aimZ=focus.z.raw();
        }
        if (g.untilShot) {
#ifdef SHOP_TEAM
            if (g.untilShot<=12 && (independent || t.aimKane)) {
                auto& warning=independent ? danger : teammate.danger;
                if (!warning || g.untilShot<warning) warning=g.untilShot;
            }
#endif
            continue;
        }

        // The last twelve tics commit the shooter to a point. A sidestep
        // can beat the shot, ducking can catch it on the actual counter.
        auto& end=incoming[i];
#ifdef SHOP_TEAM
        const bool atPartner=withAI && t.aimKane;
        const auto& focus=atPartner ? partner : p;
        const bool leftArea=(independent && t.aimKane!=playingKane) ||
            (atPartner && (!teammate.health || partner.sector!=a.sector || teammate.nav.vault));
#else
        constexpr bool atPartner=false, leftArea=false;
        const auto& focus=p;
#endif
        const bool evaded=leftArea || __builtin_abs(t.aimX-focus.x.raw())>320 ||
            __builtin_abs(t.aimZ-focus.z.raw())>512;
        if (evaded) {
            const int level=h.leg==2 ? bend::groundAt(t.aimX,t.aimZ) : bend::floorY;
            end.point=bend::contact(h.leg,t.aimX,level+832,t.aimZ);
            bend::Contact impact;
            if (bend::blocked(from,end.point,impact)) end.point=impact;
            end.blocked=true;
        } else end.blocked=!(atPartner ? partnerVisible(&end.point) : visible(&end.point));
        g.untilShot=cycle;
        ++t.bursts;
        ceaseFire=42;
        play::SetMobjState(level::runtime,a,guardPose(a,true));
        if (end.blocked) {
            if (!atPartner) block=9;
            if ((i==2 && enemies[1].health) || (t.bursts>=2 && (!i || !enemies[2].health)))
                t.rush=104;
#ifdef SHOP_TEAM
        } else if (atPartner) {
            teammate.takeHit();
#endif
        } else {
            hurt=10;
            recovery=recoveryDelay;
            source={from.x,from.z};
            handicam.hitSide=a.x<p.x ? -1 : 1;
            if (health>healthFloor) --health;
            else if (!cover.down) cover.knockOut(w,*this);
        }
    }
}
#endif

bool Status::follow(World& world,unsigned keys,bool snap) {
    const auto& p=world.actor(playerSlot);
    auto view=viewConfig;
#ifdef SHOP_FOLDED
    // Both ends of each pad use the same five-unit boom.
    view.normal.distance = 5*256;
#ifdef SHOP_ELBOW
    // The second rail is just over three units beyond the first arch.
    // Bring the eye inside the Gallery before the runner slides to a flank.
    if (world.heading.leg==1 && !world.heading.backward && !world.heading.sideways && p.z.raw()>gate.z+192) {
        const int past=p.z.raw()-gate.z;
        const int near=past<832 ? (past-192)*7/10 : past<1344 ? 448 : 1792-past;
        if (near>0) {
            view.normal.distance-=near+near/7;
            view.normal.shoulder-=near/3;
            view.aim.distance-=near/7;
        }
    }
    if (cover.inward()) view.normal.shoulder=cover.inward()*(world.heading.backward ? -576 : 576);
    if (cover.down || cover.rising) {
        view.normal.eye=768;
        view.normal.pitch=-1520;
        view.normal.shoulder=raise ? 88*aimBlend : 352;
    }
    // Put the free shoulder in frame at rest. Pass the eye behind the
    // head during the handoff and leave space on the side of the shot.
    const int shoulder=!raise && cover.attached==Rail && cover.left ? -4 : aimBlend;
    view.aim.shoulder=80*shoulder+yaw/6;
    // Ease toward a wider lens at the edges of the stick. Move the
    // trailing eye across the shoulder without rotating the aisle.
    if (yaw || pitch) {
        const int turn=__builtin_abs(yaw), tilt=5*__builtin_abs(pitch)/2;
        const int edge=turn>tilt ? turn : tilt;
        const int t=edge<128 ? 0 : edge>1152 ? 512 : (edge-128)/2;
        const int wide=(t*t*(1536-2*t))>>18;
        view.aim.pitch+=pitch*2;
        view.aim.fov+=13*wide/2;
        if (cover.down || cover.inward()) {
            view.normal.shoulder+=yaw/10;
            view.normal.pitch+=pitch;
            view.normal.fov+=4*wide;
        }
    }
    if (world.heading.leg==2 && !world.heading.backward && !world.heading.sideways)
        view.focusOffsetZ=-stockOverrun(p.z.raw());
    // Leave a valid in-room eye for line tests even when facing away
    // with just the body's radius between the runner and the shelves.
    if (world.heading.backward && p.z.raw()>=bend::shutter.z) view.margin=32;
#endif
#else
    // Bring the eye through the archway before the runner settles at the
    // next rail. A six-unit boom would stop 1/4 unit behind its jamb.
    const int past=p.z.raw()-gate.z;
    if (past>0) view.normal.distance-=past<1024 ? past/4 : 256;
#endif
#ifdef SHOP_ELBOW
    const int shoulderBase=view.normal.shoulder;
#endif
    if (keys&HandCam) {
        static_assert(zoomTicks==8 && reloadTime==36);
        int roomBehind=p.z.raw()-profile::firstZ;
#ifdef SHOP_FOLDED
        if (world.heading.backward) roomBehind=profile::lastZ-p.z.raw();
#endif
        const int rearSpace=roomBehind-view.normal.distance-view.normal.lagZ-view.margin-16;
        int tracking=256;
#ifdef SHOP_ELBOW
        if (view.focusOffsetZ) tracking=p.z.raw()>=easeEnd ? 0 : (easeEnd-p.z.raw())>>2;
#endif
        handicam.apply(view,runner,ticks,recoil,hurt,reload,rearSpace,tracking);
    } else {
        handicam={};
    }
    int previous=world.camera.x.raw();
#ifdef SHOP_ELBOW
    // Limit the jamb motion against the previous unconstrained request.
    // The panel correction is applied separately below.
    if (snap) world.recoverX=world.recoverZ={};
    previous-=world.recoverX.offset;
#endif
    if (!camera.update(world,runner,movement,view,snap)) return false;
    // Slide inward before each jamb and release the shoulder after crossing.
    auto& eye=world.camera;
#ifdef SHOP_FOLDED
#ifdef SHOP_ELBOW
    if (!world.heading.sideways)
#endif
    {
        const auto& room=spatial::bounds(world.diagnostics.currentSector);
        const int dir = world.heading.backward ? -1 : 1;
        int low = room.left+256, high = room.right-256;
        if (world.heading.leg && unsigned(eye.passage)<profile::gates) {
            const auto& opening=level::openings[eye.passage];
            const int dz=dir*(eye.z.raw()-opening.z);
            if (dz<=0 && p.x.raw()>=opening.left && p.x.raw()<=opening.right) {
                const int inset=320+(dz < -256 ? dz+256 : 0);
                if (low<opening.left+inset) low=opening.left+inset;
                if (high>opening.right-inset) high=opening.right-inset;
            }
        }
        int x=eye.x.raw();
        const int limit=128;
        if (!snap) x=x<previous-limit ? previous-limit : x>previous+limit ? previous+limit : x;
        eye.x=WorldX::fromRaw(x<low ? low : x>high ? high : x);
    }
#ifdef SHOP_ELBOW
    if (world.heading.leg==2) {
        const auto& h=world.heading;
        const int x=eye.x.raw(), z=eye.z.raw();
        // Leave room to swing beside a parallel wall. Apply the real
        // gait even while the neutral shoulder is held off the wall.
        const int sway=view.normal.shoulder-shoulderBase;
        const int clearance=!h.sideways ? 0 : h.backward ? bend::sideClearance-sway : bend::panelInset;
        const int target=p.y.raw()+view.targetHeight;
        // Yield the remaining drift to the aiming shoulder as the lens
        // closes. A fully raised weapon has no stored positional error.
        const int weight=zoomTicks-runner.zoom*runner.zoom/zoomTicks;
        bend::Point request{x+world.recoverX.advance()*weight/zoomTicks,
                            z+world.recoverZ.advance()*weight/zoomTicks};
        // Never carry a shortened boom through the subject on a reversal
        // or when zooming. Only fresh geometry can force a tighter crop.
        const int sign=h.backward ? -1 : 1;
        int& rear=h.sideways ? request.x : request.z;
        const int origin=h.sideways ? p.x.raw() : p.z.raw();
        const int distance=sign*(origin-(h.sideways ? x : z));
        const int minimum=distance<view.minimum ? distance : view.minimum;
        if (sign*(origin-rear)<minimum) rear=origin-sign*minimum;
        // Sweep ahead as the operator backs toward a side wall. Use
        // the eye's travel, including the return from a close aim.
        const int approach=!snap && clearance>bend::panelInset && x>previous ? (x-previous)*10 : 0;
        const auto clipped=bend::constrainBoom({p.x.raw(),p.z.raw()},request,clearance,
            eye.y.raw()<target ? eye.y.raw() : target,approach);
        world.recoverX.contact(clipped.x-x);
        world.recoverZ.contact(clipped.z-z);
        eye.x=WorldX::fromRaw(clipped.x);
        eye.z=MapCoord::fromRaw(clipped.z);
        // The eye tracks the runner, but cannot sink into the high side
        // of a descent when the runner falls or crawls downhill.
        const int low=bend::groundAt(clipped.x,clipped.z)+512;
        if (eye.y.raw()<low) eye.y=MapCoord::fromRaw(low);
    }
#endif
#else
    const auto& room=spatial::bounds(world.diagnostics.currentSector);
    unsigned next = world.diagnostics.currentSector;
    if constexpr (profile::forks) {
        next = level::sectors[world.diagnostics.currentSector].opening;
        if (next<profile::gates && profile::exitCounts[world.diagnostics.currentSector]==2 &&
            !(level::cameraPath::routes[world.cameraRoute].rooms & (1u<<level::openings[next].next)))
            ++next;
    }
    const auto& opening=level::openings[next < profile::gates ? next : profile::gates-1];
    const int dz=eye.z.raw()-opening.z;
    const int inset=320+(dz < -256 ? dz+256 : 0);
    int lo=room.left+256, hi=room.right-256;
    if (dz<=0) {
        if (lo<opening.left+inset) lo=opening.left+inset;
        if (hi>opening.right-inset) hi=opening.right-inset;
    }
    if (world.diagnostics.currentSector && !snap) {
        // Limit the catch-up step when the portal no longer clips X.
        if (lo<previous-128) lo=previous-128;
        if (hi>previous+128) hi=previous+128;
    }
    const int x=eye.x.raw();
    eye.x=WorldX::fromRaw(x<lo ? lo : x>hi ? hi : x);
#endif
    return true;
}


namespace {
constexpr int radius=movement.body.radius, minGap=viewConfig.minimum;
template<int leg=0>
bool passage(int x,int z) {
    if (z<profile::firstZ+minGap+64) return false;
#ifdef SHOP_ELBOW
    if (!bend::inLane(leg,x,z,radius)) return false;
#endif
#ifdef SHOP_FOLDED
    if (z>stockContact) return false;
#endif
    // The folded scene clips the player behind jambs, so spatial::step
    // only needs clearance for the swept body. Keep the extra camera
    // clearance on profiles without that visibility information.
#ifndef SHOP_ELBOW
    // At a split spatial::step tests only the aperture the body occupies.
    for (const auto& opening : level::openings) {
        if constexpr (profile::forks)
            if (profile::exitCounts[level::linedefs[opening.linedef].frontSector]>1) continue;
#ifdef SHOP_FOLDED
        // Keep a minimum trailing boom on either side for an instant flip.
        constexpr int approach = minGap;
#else
        constexpr int approach = radius;
#endif
        if (z>=opening.z-approach && z<=opening.z+minGap &&
            (x-radius<opening.left || x+radius>opening.right)) return false;
    }
#endif
    return true;
}

using play::stateNamed;
constexpr play::Character art{
    play::findNamed(level::runtime.thingTypes,"runner"), stateNamed("idle"),
    {stateNamed("stepL"),stateNamed("passL"),stateNamed("stepR"),stateNamed("passR")},
    {stateNamed("runL"),stateNamed("runR")}, {stateNamed("left"),stateNamed("right")},
    stateNamed("cover"),stateNamed("rise"),stateNamed("plant"),stateNamed("tuck"),stateNamed("raise"),
    play::findNamed(level::runtime.thingTypes,"shoulder"),
    stateNamed("sight"),stateNamed("recoil"),stateNamed("magazine"),512
};
static_assert(art.valid() && art.shoulder!=bsp::InvalidId && level::mapThings[playerSlot].type==art.full);
}

namespace {
// A walk records all fork choices, including those behind the player.
// Replace only the current choice, so backing through a merge retraces it.
void selectBranch(World& w, unsigned room) {
    namespace path = level::cameraPath;
    if constexpr (profile::forks) {
        const unsigned previous = path::routes[w.cameraRoute].rooms;
        if (previous & (1u<<room)) return;
        unsigned best = 0;
        for (const auto& route : path::routes) {
            if (!(route.rooms & (1u<<room))) continue;
            unsigned shared = previous & route.rooms, score = 1;
            while (shared) { shared &= shared-1; ++score; }
            if (score > best) {
                best = score;
                w.cameraRoute = &route-path::routes;
            }
        }
    }
}
}

void Status::move(World& w,unsigned keys) {
    play::PlayerCommand cmd{bool(keys&Right)-bool(keys&Left),bool(keys&Push)-bool(keys&Back),
                            bool(keys&Sprint),bool(keys&Aim),bool(keys&Action),bool(reload)};
#ifdef SHOP_TEAM
    cmd.sharedActors=independent;
#endif
    cmd.allowed=passage<>;
#ifdef SHOP_ELBOW
    if (w.heading.leg) cmd.allowed=w.heading.leg==1 ? passage<1> : passage<2>;
#endif
#ifdef SHOP_FOLDED
    const auto& h = w.heading;
    cmd.backward = h.backward;
    if (h.backward) {
        cmd.forward = -cmd.forward;
        cmd.strafe = -cmd.strafe;
    }
#ifdef SHOP_ELBOW
    if (h.sideways) {
        const int x=cmd.forward;
        cmd.forward=-cmd.strafe;
        cmd.strafe=x;
    }
    if (!h.leg) cmd.forwardLimit=bend::arcadeLimit-radius;
    if (h.leg==1) cmd.rearLimit=bend::pivot+bend::counterX+radius;
    if (h.leg==2) {
        cmd.forwardLimit=stockContact;
        if (bend::bank) cmd.rearLimit=bend::marketEntry;
    }
#else
    const int z = w.actor(playerSlot).z.raw();
    const unsigned next = h.leg-int(h.backward);
    if (h.leg) cmd.rearLimit = track::paths[h.leg-1].start;
    if (h.leg<int(level::cameraPath::count)) cmd.forwardLimit = track::paths[h.leg].end;
    if (next < level::cameraPath::count) {
        const auto& turn = track::paths[next];
        if (h.elapsed) {
            cmd.rearLimit=turn.start;
            cmd.forwardLimit=turn.end;
        } else if (h.backward && z>turn.end) cmd.rearLimit=turn.end;
        else if (!h.backward && z<turn.start) cmd.forwardLimit=turn.start;
    }
#endif
#endif
    if constexpr (profile::forks) {
#ifndef STAGE_CAMERA
        const auto& player = w.actor(playerSlot);
        if (profile::exitCounts[player.sector]==2) {
            const auto* pair = level::openings+level::sectors[player.sector].opening;
            // Choose before the first fork curve or the start of the lift.
            int start = pair[0].z-spatial::approach-radius;
            for (const auto& segment : level::cameraPath::paths)
                if (level::cameraPath::images[segment.image].room==player.sector &&
                    level::cameraPath::images[segment.exitImage].room!=player.sector &&
                    segment.start<start) start=segment.start;
            if (player.z.raw()<=start) {
                const bool upper = player.x.raw()>0;
                selectBranch(w,pair[upper==(pair[1].bottom>pair[0].bottom)].next);
            }
        }
#endif
        cmd.previewRooms = level::cameraPath::routes[w.cameraRoute].rooms;
    }
    const auto& feet=w.actor(playerSlot);
    const int startX=feet.x.raw(), startZ=feet.z.raw();
#ifdef SHOP_ELBOW
    const int stride=w.heading.spin ? w.heading.gait : runner.stride;
    cmd.action=cover.vault;
    cmd.autoDuck=cover.attached==Rail;
    if (cover.down || cover.rising || cover.inward()) {
        auto cfg=movement;
        cover.movement(w,cfg,cmd);
        w.Tick(runner,cfg,cmd);
    } else {
        w.Tick(runner,movement,cmd);
    }
    const int screenX=h.right(feet.x.raw()-startX,feet.z.raw()-startZ);
    const int screenZ=h.ahead(feet.x.raw()-startX,feet.z.raw()-startZ);
    if (h.sideways) runner.side=(screenX>0)-(screenX<0);
    if (h.leg==2) {
        // The normal swept step keeps resolving X, Z and ground while
        // momentum carries the body off the service ramp. Gravity adds
        // 8 Q8 per tic. Braking or reversing meets the incline sooner.
        constexpr auto lip=level::cameraPath::grades[0];
        if (plantTicks) --plantTicks;
        if (fallTicks || (runner.motion==Run && startZ<=lip.z0 && feet.z.raw()>lip.z0)) {
            const int y=lip.y0-4*fallTicks*(fallTicks+1);
            if (!fallTicks || y>runner.ground) {
                ++fallTicks;
                w.actor(playerSlot).y=MapCoord::fromRaw(y);
                w.spritePlan.airborneLiftQ8=y-runner.ground;
            } else {
                fallTicks=0;
                plantTicks=2;
                w.spritePlan.airborneLiftQ8=0;
                handicam.land();
            }
        }
    }
    cover.settle(w,*this,screenZ);
#else
    w.Tick(runner,movement,cmd);
#endif
#ifdef SHOP_ELBOW
    // Use the swept displacement. Sliding along a wall can turn a diagonal
    // into an axial step. Corners and the full weapon blend own their poses.
    auto& facing=w.heading;
#ifndef SHOP_LONGPLAY
    w.spritePlan.incline=SpritePlan::Level;
#endif
    if (h.orbit) {
        // The local forward axis changes sign under the planted feet.
        // Ease any previous strafe or backstep into the outgoing stance.
        int delta=facing.body;
        if (delta>8 || (delta==8 && (feet.x.raw()>0)!=h.backward)) delta-=16;
        if (h.halfTime()==4) {
            // A quarter-turn leaves the shoulders one frame behind the
            // eye, then settles in the direction of the next forward step.
            facing.body=h.orbit<4 ? (delta>2 ? delta-2 : delta<-2 ? 18+delta : 0)
                                  : ((h.pan*(int(h.orbit)-7))&15);
        } else facing.body=h.orbit>=orbitHalf ? 8 : delta>2 ? delta-2 : delta<-2 ? 18+delta : 0;
        facing.spin=0;
    } else if (flipped || h.elapsed || runner.zoom || runner.aiming || reload || recoil ||
        runner.crouch || runner.motion==Vault) {
        facing.body=0;
        facing.spin=0;
    } else if (runner.motion!=play::Stand) {
        // Stand keeps the last resolved heading, turn sense and foot phase.
        // Releasing partway through a rotation stops it at that angle too.
        const int dx=screenX, dz=screenZ;
#ifndef SHOP_LONGPLAY
        if (h.leg==2 && !fallTicks && !plantTicks) {
            // Resolve the actual displacement along the authored slope.
            // Use its whole run, including the flats between risers.
            const int x=feet.x.raw(), z=feet.z.raw();
            namespace k=bend::kitchen;
            if (x!=startX && bend::bank==bend::Stock && k::inside(x,z) &&
                x>k::host.x0 && x<k::host.x0+k::run)
                w.spritePlan.incline=x>startX ? SpritePlan::Uphill : SpritePlan::Downhill;
            else if (z!=startZ)
                for (const auto& g:level::cameraPath::grades)
                    if (z>g.z0 && z<g.z1) {
                        w.spritePlan.incline=z>startZ ? SpritePlan::Downhill : SpritePlan::Uphill;
                        break;
                    }
        }
#endif
        const int x=__builtin_abs(dx), z=__builtin_abs(dz);
        // Keep the feet stepping forward through reversals. Diagonal
        // components are shorter than the distance actually travelled.
        const int distance=x>z ? x+3*z/8 : z+3*x/8;
        facing.gait=(stride+distance)&1023;
        const int quadrant=x>2*z ? 4 : z>2*x ? 0 : 2;
        const int angle=dz<0 ? 8-quadrant : quadrant;
        const int target=dx<0 ? -angle : angle;
        int delta=(target-facing.body+16)&15;
        // A reversal has two equal arcs. Continue the previous rotation.
        if (delta>8 || (delta==8 && facing.spin<0)) delta-=16;
        if (delta) facing.spin=delta<0 ? -1 : 1;
        const int limit=runner.motion==Run ? 2 : 1;
        const int step=delta>limit ? limit : delta<-limit ? -limit : delta;
        facing.body=(facing.body+step)&15;
    }
#endif
    if (keys&HandCam) {
        // Never interpret a chart change, a turn or the scripted
        // vault trajectory as a change in running speed.
        bool turn=false;
#ifdef SHOP_FOLDED
        turn=flipped || w.heading.elapsed;
#endif
        if (turn || runner.motion==Vault) {
            handicam.resetLag(turn);
        } else {
#ifdef SHOP_ELBOW
            handicam.chase(screenX,screenZ);
#else
            const int sign=cmd.backward ? -1 : 1;
            handicam.chase(sign*(feet.x.raw()-startX),sign*(feet.z.raw()-startZ));
#endif
        }
    }
    if constexpr (profile::forks) selectBranch(w,w.actor(playerSlot).sector);
}

void Status::animate(World& w) {
    auto& p=w.actor(playerSlot);
#ifndef SHOP_ELBOW
    // Sleeping guards are only previewed from inside the approach to
    // the opening. Reserve the outer lanes for the active encounter.
    const bool preview=p.x.raw()>=gate.left+radius && p.x.raw()<=gate.right-radius;
    // A passed guard would sit between the runner and the follow camera.
    // Restore it on the return trip without changing its combat state.
    for (int i=0;i<3;++i) {
        auto& guard=w.actor(i);
        const int clearance = i==0 ? 2*256 : 0;
#ifdef SHOP_FOLDED
        const int distance = (guard.z.raw()-p.z.raw())*(w.heading.backward ? -1 : 1);
        const bool ahead = !w.heading.elapsed && w.heading.leg==(i ? 1 : 0) &&
                           distance>(i ? (w.heading.backward ? 5 : 3)*256 : clearance);
#else
        const bool ahead = guard.z.raw()-p.z.raw()>clearance;
#endif
        guard.active=enemies[i].health && ahead && (!i || phase!=Arcade || preview);
    }
#endif
#ifdef SHOP_TEAM
    w.actor(KaneSlot)=teammate.actor;
    w.spritePlan.kaneAction=teammate.action;
    w.spritePlan.playingKane=playingKane;
    w.spritePlan.partnerX=teammate.sight.x;
    w.spritePlan.partnerY=teammate.sight.y;
    w.spritePlan.partnerZ=teammate.sight.z;
#endif
    w.spritePlan.zoom=runner.zoom;
    w.spritePlan.focus=lock<0 ? InvalidMobjId : MobjId(lock);
    w.spritePlan.overlayEntries=hudEntries;
    w.spritePlan.overlayCycles=hudCycles;
#ifdef SHOP_FOLDED
    p.facing = Angle{uint16_t(w.heading.backward ? 32768 : 0)};
#endif
    w.spritePlan.weapon=weapon;
    w.spritePlan.actionBeat=reload ? (reload>24 ? 2 : reload>12 ? 3 : 4) : int(recoil>=3);
    play::animate(w,runner,movement,art,reload,recoil);
#ifdef SHOP_ELBOW
    w.spritePlan.vendorHiding=vendorHiding;
    w.spritePlan.coverPose=cover.pose(*this);
    if ((fallTicks || plantTicks) && !runner.aiming && !runner.close && !reload && !w.spritePlan.coverPose) {
        w.spritePlan.gait=!fallTicks ? 3 : fallTicks<8 ? 1 : 2;
        play::SetMobjState(level::runtime,p,fallTicks && fallTicks<8 ? art.tuck : art.plant);
    }
    w.spritePlan.yaw=yaw;
    w.spritePlan.pitch=pitch;
    w.spritePlan.swayX=swayX;
    w.spritePlan.swayY=swayY;
    w.spritePlan.raise=raise;
    w.spritePlan.aimBlend=aimBlend;
    w.spritePlan.sightActive=laser;
    if (laser) {
        w.spritePlan.hitX=aim.x;
        w.spritePlan.hitY=aim.y;
        w.spritePlan.hitZ=aim.z;
    }
    if (runner.close) w.spritePlan.subjectLiftQ8=384;
#endif
}

#ifdef SHOP_TEAM
extern "C" volatile uint16_t coopInput;
#endif
void Session::input(World& world, unsigned held, unsigned pressed) {
    using event::Key;
    using event::mask;
    if (pressed & mask(Key::Start)) {
        hideHud = false;
#ifdef SHOP_TEAM
        showKane=false;
        bend::bank=bend::Stock;
#endif
#ifndef SHOP_LONGPLAY
        if (held & mask(Key::Select)) {
            mode = Inspect;
            TicCommand reset{};
            reset.reset = true;
            world.Tick(reset);
        } else
#endif
        {
#ifdef SHOP_TEAM
            if (held & mask(Key::Left)) {
                reset(world,held & mask(Key::B));
                mode=Running;
                return;
            }
            status.reset(world,held & mask(Key::Right));
#else
            status.reset(world);
#endif
#if defined(SHOP_AUDIO) || defined(SHOP_LONGPLAY)
            if (held & mask(Key::B)) startPatrol(world);
#endif
            mode = Running;
        }
        return;
    }
    if (mode == Inspect || status.phase == Lost) return;
#ifdef SHOP_TEAM
    if (mode==Running && status.teamEnabled && (pressed & mask(Key::Select)) && (held & mask(Key::R))) {
        if (status.independent) {
            showKane=!showKane;
            bend::bank=viewed().bank;
            held &= ~mask(Key::R);
        } else if (status.swapRoles(world)) {
            status.advance(world,handheld ? HandCam : 0);
            return;
        }
        pressed &= ~mask(Key::Select);
    }
#endif
    if (pressed & mask(Key::Select) && mode != Ready) {
        mode = mode == Running ? Paused : Running;
        return;
    }
    if (mode != Running) {
        if (pressed & mask(Key::B)) handheld = !handheld;
        if (mode == Ready) world.Tick();
        else {
            if (pressed & mask(Key::A)) hideHud = !hideHud;
            viewed().equip(view(world),bool(pressed & mask(Key::Right))-bool(pressed & mask(Key::Left)));
        }
        return;
    }
    unsigned keys = handheld ? HandCam : 0;
    if (held & mask(Key::Left)) keys |= Left;
    if (held & mask(Key::Right)) keys |= Right;
    if (held & mask(Key::Down)) keys |= Back;
    if (held & mask(Key::Up)) keys |= Push;
    if (held & mask(Key::L)) keys |= Sprint;
    if (held & mask(Key::R)) keys |= Aim;
    if ((held|pressed) & mask(Key::A)) keys |= Action;
    if (held & mask(Key::B)) keys |= Reload;
#ifdef SHOP_TEAM
    if (status.independent) {
        // Bit 15 connects a second command stream. Otherwise the pad follows
        // focus and the other player receives neutral input.
        const unsigned remote=coopInput;
        if (remote&0x8000) {
            showKane=remote&0x4000;
            step(world,keys,remote&511);
        } else step(world,showKane ? 0 : keys,showKane ? keys : 0);
        return;
    }
#endif
    status.advance(world, keys);
}
} // namespace shop
#endif
