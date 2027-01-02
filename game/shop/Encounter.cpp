#ifdef SHOP_GAME
#include "Encounter.hpp"
#include "Spread.hpp"
#ifdef SHOP_ELBOW
#include "Pressure.hpp"
#include "Accuracy.hpp"
#endif
#include "Itinerary.hpp"
#if defined(SHOP_AUDIO) || defined(SHOP_LONGPLAY)
#include "Patrol.hpp"
#endif
#include "Layout.hpp"
#include "system/Optimize.hpp"
#include "game/render/Elbow.hpp"
#include "Corner.hpp"
#include "math/division.hpp"
#include "math/trig.hpp"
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
    // Windup and commitment sample the same sightlines. Only
    // commitment stores the exact exposed sample for the later shot.
    for (int sample=0;sample<4;++sample) {
        const int side=lean+offsets[sample];
        const int x=target.x.raw()+(end ? 0 : side), z=target.z.raw()-(end ? side : 0);
        const int y=target.y.raw()+height+(sample==1 ? lift : 0);
        const auto to=bend::contact(leg,x,y,z);
        if (!bend::screened(from,to)) {
            if (point) *point={x,y,z}; // Preserve the exposed sample in the guard's chart.
            return true;
        }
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
    for (int i=0;i<3;++i) {
        auto& mark=marks[i];
        if (!mark.life) continue;
        auto at=mark.point;
        if (!mark.lethal) {
            const auto& a=world.actor(i);
            const auto base=bend::contact(a.sector,a.x.raw(),a.y.raw()-world.spritePlan.guardDrop[i],a.z.raw());
            at={base.x+at.x,base.y+at.y,base.z+at.z};
        }
        int x,y;
        mark.x=-256;
        if (!shade && projectContact(at,x,y) && unsigned(x)<240 && unsigned(y)<160) {
            mark.x=x;
            mark.y=y;
        }
    }
    outgoing.inv=0;
    if (surfaceLife && !shade && world.heading.leg==surfaceLeg)
        projectContact(outgoing.point,outgoing.x,outgoing.y,&outgoing.inv);
    // Project the actual impact independently of the planted illustration.
    if (!laser || !projectContact(aim,aimX,aimY)) aimX=aimY=-256;
    // A solid kiosk can hide the whole guard even when the projected
    // chest is on screen. Suppress markers during the doorway fade too.
    const auto shown=shade ? 0u : admittedActors(world.spriteDiagnostics);
#endif
    for (int i=0;i<3;++i) {
        auto& g=enemies[i];
        g.x=g.y=-256;
#ifdef SHOP_ELBOW
        auto& end=incoming[i];
        end.x=end.y=-256;
        end.inv=0;
        if (!shade && tactics[i].discharge && end.surface && world.actor(i).sector==world.heading.leg)
            projectContact(end.point,end.x,end.y,&end.inv);
#endif
        if (!engaged(i) && lock!=i) continue;
#ifdef SHOP_ELBOW
        if (!(shown&(1u<<i)) || tactics[i].duck==rise || world.actor(i).sector!=world.heading.leg) continue;
#endif
        int x, y;
        if (guardPoint(world,i,x,y)) { g.x=x; g.y=y; }
    }
}

// The current magazine lives in ammo for the replay ABI.
// An interrupted reload never grants ammunition.
void Status::equip(World& w,int direction) {
    if (!direction) return;
    kick={};
    waiting=halfTic=false;
    rounds[weapon]=ammo;
    weapon=Weapon((weapon+(direction>0 ? direction : WeaponCount-1))%WeaponCount);
    ammo=rounds[weapon];
    reload=recoil=obstructed=0;
    lock=-1;
    bHeld=chord=false;
    if (weapon==Unarmed) runner.aiming=runner.zoom=0;
#ifdef SHOP_ELBOW
    laser=aimLeft=false;
    cover.blindRecoil=0;
    aimBlend=4;
    raise=yaw=pitch=0;
    planted=resumeSight=false;
#endif
    animate(w);
}

void Status::reset(World& world) {
    TicCommand command{};
    command.reset=true;
    world.Tick(command);
    *this=Status{};
    health=3;
    ammo=weapons[weapon].capacity;
    for (int i=0;i<3;++i) {
        enemies[i].health=i==2 ? 3 : 2;
        enemies[i].untilShot=i==2 ? 100 : i==1 ? 68 : 52;
    }
#ifdef SHOP_ELBOW
    bend::bank=bend::Stock;
    world.heading.leg=2;
    world.heading.rotate(0);
    district=Landing;
    bearing=1;
    locationTicks=32;
    auto place=[&](int i,int x,int z) {
        auto& a=world.actor(i);
        a.sector=2;
        a.x=WorldX::fromRaw(x);
        a.y=MapCoord::fromRaw(bend::floorY);
        a.z=MapCoord::fromRaw(z);
        a.velocityX=WorldX{};
        a.velocityZ=MapCoord{};
    };
    place(playerSlot,bend::northAt(62),bend::eastAt(17));
    world.actor(playerSlot).y=MapCoord::fromRaw(bend::floorY+20*bend::treadRise);
    const auto& green=bend::panels()[level::cameraPath::greenSlot];
    place(0,green.x0-movement.body.radius,(green.z0+green.z1)/2);
    place(1,10*256,16*256);
    place(2,7*256,45*256);
    enemies[2].health=2;
    enemies[2].untilShot=45;
    // Stable identities 3..5 share the three sprite slots as the
    // team crosses the blind returns. All six exist from the start.
    constexpr int posts[][2]={{6*256,79*256},{19*256,106*256},{-18*256,102*256}};
    for (int i=0;i<slots;++i) {
        auto& post=dormant[i];
        post.actor=world.actor(i);
        post.actor.x=WorldX::fromRaw(posts[i][0]);
        post.actor.z=MapCoord::fromRaw(posts[i][1]);
        post.actor.y=MapCoord::fromRaw(bend::groundAt(bend::p09));
        post.guard.health=2;
        post.guard.untilShot=64+18*i;
    }
    ceaseFire=32;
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
    // R+B consumes this B press. A held chord cannot turn mid-reload,
    // retrigger on completion or generate a new edge when R is released.
    const bool b=keys&Reload;
    const bool requestLoad=b && !bHeld && (keys&Aim);
    if (!b) chord=false;
    if (requestLoad) chord=true;
    bHeld=b;
    keys&=~Reload;
    if (requestLoad) keys|=Reload;
    bool flip = false;
#ifdef SHOP_ELBOW
    int requested=0;
    if (b && !chord && !(keys&Back) && (keys&(Left|Right))) {
        requested=bool(keys&Right)-bool(keys&Left);
        chord=true;
        keys&=~(Left|Right);
    }
#endif
    if (b && !chord && (keys&Back)) {
        chord=true;
        flip=true;
    }
    if (b && !requestLoad && !reload) keys&=~(Left|Right|Back);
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
    if (h.leg==2) w.camera.passage=-1;
#endif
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
namespace {
// Low ready clears the counter on the fourth tic. A short overshoot
// settles with the last frames of the shoulder transition.
constexpr int16_t lift[]={-752,-616,-472,-322,-172,-110,-65,-31,-8,8,12,7,0};
constexpr int ready=4;
}

void Status::Line::horizontal(int length,int& side,int& forward) const {
    side=dx*length;
    forward=1024*length;
    if (!body) return;
    const int s=World::Heading::sine[body], c=World::Heading::sine[(body+4)&15];
    const int rotated=(side*c+forward*s)>>8;
    forward=(forward*c-side*s)>>8;
    side=rotated;
}

// Sight, point shooting and pellets all compete against identical walls
// and bodies. Keep the central sight ray on the firing tic, before kick.
int Status::Line::cast(World& w,const Status& s,bend::Contact& end,
                       const bend::Fan* fan) const {
    const auto& h=w.heading;
    const auto from=bend::contact(h.leg,x,y,z);
    int side,forward;
    horizontal(16,side,forward);
    const auto to=bend::contact(h.leg,x+h.ahead(forward,side),y+dy*16,z+h.right(forward,side));
#ifdef SHOP_TEAM
    // The teammate wins ties on all rays, including the pellet fan.
    bend::Contact targets[4]{s.teammate.body()};
    constexpr unsigned offset=1;
#else
    bend::Contact targets[3]{};
    constexpr unsigned offset=0;
#endif
    for (int i=0;i<3;++i) {
        const auto& a=w.actor(i);
        if (a.active && s.enemies[i].health)
            targets[i+offset]=bend::contact(a.sector,a.x.raw(),a.y.raw()-w.spritePlan.guardDrop[i],a.z.raw());
    }
#ifdef SHOP_TEAM
    const int hit=fan ? fan->trace(from,to,end,targets) :
                         bend::trace(from,to,end,targets,4);
    return hit==0 ? -3 : hit<0 ? hit : hit-1;
#else
    return fan ? fan->trace(from,to,end,targets) : bend::trace(from,to,end,targets);
#endif
}

void Status::looseAim(World& w,Line& line,bool blind) {
    const auto& h=w.heading;
    const auto& p=w.actor(playerSlot);
    const int sign=h.backward ? -1 : 1;
    const int side=cover.left && cover.attached==Rail ? -sign : sign;
    const int reach=!blind ? 0 : cover.inward() ? cover.lean() : side*muzzleOffset;
    line={p.x.raw()+(h.sideways ? 0 : reach),p.y.raw()+(blind ? 704 : 656),
          p.z.raw()-(h.sideways ? reach : 0),0,0};
    // Hip shots follow the moving torso. Only a blind reach searches
    // the opening for a bearing, with the usual wider spread.
    if (!blind) line.body=h.body;
    int best=346;
    for (int i=0;blind && i<3;++i) {
        const auto& a=w.actor(i);
        if (!a.active || !enemies[i].health || a.sector!=h.leg) continue;
        const int x=a.x.raw()-line.x,z=a.z.raw()-line.z;
        const int range=h.ahead(x,z), side=h.right(x,z);
        if (range<128 || __builtin_abs(side)*1024>=best*range) continue;
        const int dy=a.y.raw()+672-w.spritePlan.guardDrop[i]-line.y;
        if (__builtin_abs(dy)*2>range) continue;
        line.dx=sdiv(side*1024,range);
        line.dy=sdiv(dy*1024,range);
        best=__builtin_abs(line.dx);
    }
    const auto& spec=weapons[weapon];
    const int gain=blind ? 8 : runner.motion==play::Walk ? 6 : 4;
    Spread grip(shots);
    line.dx+=kick.x+grip.error(spec.hipWidth*gain/4);
    line.dy+=kick.y+grip.error(spec.hipHeight*gain/4);
    const int contact=line.cast(w,*this,aim);
    aimSurface=contact==-1 && h.leg==2;
    if (contact==-3) obstructed=1;
    lock=contact>=0 ? contact : -1;
    if (contact==-1 && blind) {
        const auto from=bend::contact(h.leg,line.x,line.y,line.z);
        obstructed=__builtin_abs(aim.x-from.x)<256 && __builtin_abs(aim.z-from.z)<256;
    }
}

// The sight already traced the scenery. Pellets only report body hits.
// Bound the entire cone against each guard's widest box before tracing
// nine separate paths through the level. Fold the target back into the
// muzzle chart so this also works across a doorway and on the return.
static int pelletRange(World& w,const Status& s,const Status::Line& line) {
    const auto& h=w.heading;
    const auto from=bend::contact(h.leg,line.x,line.y,line.z);
    // A body box can present its diagonal to a rotated hip-fire cone.
    const int radius=(line.body&3) ? 176 : 123;
    constexpr int spread=Spread::radius;
    int reach=0;
    for (int i=0;i<3;++i) {
        const auto& a=w.actor(i);
        if (!a.active || !s.enemies[i].health) continue;
        const auto target=bend::contact(a.sector,a.x.raw(),a.y.raw()-w.spritePlan.guardDrop[i],a.z.raw());
        const int rx=target.x-from.x,rz=target.z-from.z;
        const int x=h.leg==1 ? -rz : rx, z=h.leg==1 ? rx : rz;
        int distance=h.ahead(x,z), right=h.right(x,z);
        if (line.body) {
            const int s=h.sine[line.body], c=h.sine[(line.body+4)&15];
            const int local=(right*c-distance*s)>>8;
            distance=(distance*c+right*s)>>8;
            right=local;
        }
        if (distance < -radius) continue;
        // The slope can vary by spread, and the near or far face
        // can be up to one radius closer or farther than the center.
        const int cone=spread*(distance+radius);
        const int lateral=right*1024-line.dx*distance;
        if (__builtin_abs(lateral)>radius*(1024+__builtin_abs(line.dx))+cone) continue;
        const int height=(target.y-from.y)*1024-line.dy*distance;
        const int margin=radius*__builtin_abs(line.dy)+cone;
        if (height<=margin && height+bend::guardHead*1024>=-margin && distance+radius>=reach)
            reach=distance+radius+1;
    }
    return reach;
}

// Enclose the cone through the farthest possible guard. Rounding up
// keeps the entire body inside the broad phase, even on a grazing hit.
static bool prepareFan(World& w,const Status::Line& line,int reach,bend::Fan& fan) {
    const auto& h=w.heading;
    const auto from=bend::contact(h.leg,line.x,line.y,line.z);
    const int length=(reach+1023)>>10;
    int dx,span;
    line.horizontal(length,dx,span);
    const auto to=bend::contact(h.leg,line.x+h.ahead(span,dx),line.y+line.dy*length,
                                line.z+h.right(span,dx));
    return fan.prepare(from,to,length*Spread::radius);
}

GBA_OPTIMIZE("Os") GuardBeat Status::Tactic::beat(int untilShot) const {
    using B=GuardBeat;
    if (collapse) {
        const int age=collapseTicks-collapse;
        if (death==GuardDeath::Covered)
            return age<3 ? B::Kneel : age<9 ? B::Slump1 : B::Slump2;
        if (death==GuardDeath::Advancing)
            return age<4 ? B::Stagger : age<10 ? B::Buckle : B::Fall;
        return age<3 ? B::Flinch : age<9 ? B::Back1 : B::Back2;
    }
    // The first round of a pair restarts at 22, the second at cycle.
    // Neither countdown tells us the age of a discharge during a turn.
    if (discharge>dischargeTicks-2) return B::Fire;
    if (reaction) return duck ? B::Kneel : B::Flinch;
    if (discharge) return B::Recoil;
    if (duck) {
        if (!underCover) return B::Peek;
        return duck<rise ? B::Dip : B::Crouch;
    }
    if (untilShot<=12) return untilShot>8 ? B::Lift : B::Aim;
    if (moving) return B(unsigned(running ? B::Run0 : B::Walk0)+(stride>>8));
    // A fresh spawn can also have a long countdown. Only reload after
    // a real shot, once both feet have stopped.
    if (bursts && untilShot>cycle-40)
        return untilShot>cycle-16 ? B::Reload1 : untilShot>cycle-30 ? B::Reload2 : B::Reload3;
    return untilShot<27 ? B::Peek : B::Low;
}

// Every shooter (including the peer's copy of a hit) retires the same
// combat body immediately. Its last transform survives for the drawing.
bool Status::damageGuard(World& w,int i,int damage) {
    auto& hp=enemies[i].health;
    if (!hp || damage<=0) return false;
    auto& t=tactics[i];
    if (damage<hp) {
        hp-=damage;
        pressure::hit(*this,i);
        t.reaction=reactionTicks;
        return false;
    }
    hp=0;
    t.reaction=0;
    t.pressure=t.immunity=t.memory=t.order=0;
    t.collapse=collapseTicks;
    t.death=t.duck || t.underCover ? GuardDeath::Covered :
            t.moving ? GuardDeath::Advancing : GuardDeath::Standing;
    t.moving=t.running=false;
    auto& a=w.actor(i);
    play::RemoveMobj(a);
    if (lock==i) lock=-1;
#ifdef SHOP_TEAM
    if (teammate.target==i) {
        teammate.target=-1;
        teammate.aimTime=0;
    }
    // A partner can finish a target while our earlier mark is still
    // following it. Pin that contact to the last living pose.
    auto& mark=marks[i];
    if (mark.life && !mark.lethal) {
        const auto base=bend::contact(a.sector,a.x.raw(),a.y.raw()-t.duck*duckStep,a.z.raw());
        auto& at=mark.point;
        at={at.x+base.x,at.y+base.y,at.z+base.z};
        mark.lethal=true;
    }
    if (!independent && defeated()==rosterSize) phase=Won;
#else
    if (defeated()==rosterSize) phase=Won;
#endif
    else if (!i) phase=w.actor(playerSlot).z.raw()>firstRail ? Crossing : Clear;
    return true;
}

void Status::discharge(World& w,Line line,bool loose) {
    // One acoustic event and one suppression corridor per trigger pull.
    pressure::shot(*this,w,bend::contact(w.heading.leg,line.x,line.y,line.z),aim,lock);
    int hits[3]{};
    bend::Contact first[3];
    const int range=weapon==Shotgun ? pelletRange(w,*this,line) : 0;
    if (range) {
        bend::Fan fan;
        const auto* bounds=prepareFan(w,line,range,fan) ? &fan : nullptr;
        // Freeze the target set until every pellet has resolved. A kill
        // cannot expose a second actor to later pellets from this shell.
        Spread cone(shots+317);
        const int phase=cone.sample();
        for (int j=0;j<9;++j) {
            auto ray=line;
            const auto d=cone.pellet(j,phase);
            ray.dx+=d.x;
            ray.dy+=d.y;
            bend::Contact point;
            const int i=ray.cast(w,*this,point,bounds);
            if (i>=0 && !hits[i]++) first[i]=point;
        }
    } else if (weapon!=Shotgun && lock>=0) {
        first[lock]=aim;
        hits[lock]=1;
    }
    kick.fire(weapon,shots,loose);
    for (int i=0;i<3;++i) if (hits[i]) {
        auto& hp=enemies[i].health;
        const int damage=(hits[i]+2)/3;
        if (!hp) continue;
        damageGuard(w,i,damage);
        hit=8;
        auto at=first[i];
        if (hp) {
            const auto& a=w.actor(i);
            const auto base=bend::contact(a.sector,a.x.raw(),a.y.raw()-w.spritePlan.guardDrop[i],a.z.raw());
            at={at.x-base.x,at.y-base.y,at.z-base.z};
        }
        marks[i]={at,-256,-256,8,!hp};
    }
}

GBA_OPTIMIZE("Os") void Status::sight(World& w,unsigned keys,Line& line) {
    const bool steady=laser && lock>=0;
    const bool entering=!raise;
    lock=-1;
    obstructed=0;
    laser=false;
    if (!runner.aiming || reload) {
        planted=false;
        raise=0;
        if (reload && resumeSight && (keys&Aim)) return;
        resumeSight=false;
        aimLeft=false;
        aimBlend=4;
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
    if (entering && !resumeSight) {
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
                if (bend::screened(bend::contact(2,x,y,z),
                        bend::contact(2,a.x.raw(),a.y.raw()+targetHeight,a.z.raw()))) continue;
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
    resumeSight=false;
    const int previousYaw=yaw, previousPitch=pitch;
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
    const int swayX=Handheld::arc(unsigned(ticks)*5)>>2;
    const int swayY=Handheld::arc(unsigned(ticks)*7+301)>>2;
    laser=runner.crouch<3;
    if (!laser) {
        obstructed=bool(keys&Action);
        return;
    }
    const auto from=bend::contact(h.leg,x,y,z);
    line={x,y,z,yaw+swayX+kick.x,pitch+lift[raise]+swayY+kick.y};
    const int contact=line.cast(w,*this,aim);
    // Retain the last deliberate bearing through breathing. A different
    // hit depth must not rotate or reflect the entire body at a target edge.
    const bool still=raise==12 && !kick.active && yaw==previousYaw && pitch==previousPitch;
    if (!still || !planted) poseAim=aim;
    planted=still;
    if (contact==-3) obstructed=1;
    if (contact>=0) lock=contact;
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
    aimSurface=contact==-1 && beamRange;
    // Prone shots cannot pass through the counter at the runner's feet.
    if (cover.down && contact==-1 && __builtin_abs(aim.x-from.x)<3*256 && __builtin_abs(aim.z-from.z)<3*256)
        obstructed=1;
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

GBA_OPTIMIZE("Os") void Status::travel(World& world,unsigned keys,const Reserve* posts) {
#else

GBA_OPTIMIZE("Os") void Status::advance(World& world,unsigned keys) {
    if (phase==Lost) return;
#endif
    ++ticks;
    kick.step();
    press=(keys&Action) && !triggerHeld;
    triggerHeld=keys&Action;
    if (!triggerHeld) waiting=halfTic=false;
#ifdef SHOP_ELBOW
    for (auto& mark:marks) if (mark.life) --mark.life;
    if (surfaceLife) --surfaceLife;
#ifndef SHOP_TEAM
    constexpr const Reserve* posts=nullptr;
#endif
    // Age each identity once, even while its slot shows the other post.
    for (auto& t:tactics) t.age();
    if (!posts) for (auto& post:dormant) post.tactic.age();
#endif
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
    for (int* timer: {&cooldown,&recoil,&hurt,&hit,&block})
        if (*timer) --*timer;
    if (reload && !--reload) ammo=weapons[weapon].capacity;
    if ((keys&(Aim|Reload))==(Aim|Reload) && weapon && !reload && !recoil &&
        !runner.travel && !cover.crossing && !cover.rising && !cover.falling &&
        ammo<weapons[weapon].capacity) {
        reload=reloadTime(weapon);
        waiting=false;
#ifdef SHOP_ELBOW
        resumeSight=raise!=0;
#endif
    }
    // Restore locomotion before the D-pad is diverted to the sights.
    // A deliberate get-up can cancel a ground load, R+A cannot.
    if (reload) {
        if (!cover.down || (keys&Aim)) keys&=~Action;
        if (cover.down) keys&=~(Left|Right|Push|Back);
        keys&=~(Aim|Sprint);
    }
#ifdef SHOP_ELBOW
    if ((keys&Aim) && weapon) keys&=~(Left|Right|Push|Back);
    cover.input(world,*this,keys);
    if (!cover.attached || (keys&(Aim|Reload))) cover.blindRecoil=0;
    else if (cover.blindRecoil) --cover.blindRecoil;
    // Keep physical edges across bends and orbits that mask the action.
    cover.held=stick&Action;
#endif
    if (weapon==Unarmed) {
        if (keys&Aim) keys&=~Action;
        keys&=~(Aim|Reload);
    }

    move(world,keys);
#ifdef SHOP_ELBOW
    selectPosts(world,posts);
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
    bearing = (bearing+1)&3;
    // A completed pan unlocks aiming immediately. Only enemy reaction
    // waits for exposure or a shot. The moving turn suspends both.
#ifdef SHOP_ELBOW

    if (phase!=Won && !enemies[0].health && (!h.leg || h.elapsed || !alerted)) phase=Clear;
#else
    if (phase!=Won && !enemies[0].health && (!h.leg || h.elapsed ||
        p.z.raw()<level::cameraPath::pads[0].exposure)) phase=Clear;
#endif
#endif
#ifdef SHOP_ELBOW
    if (p.x.raw()>-12*256 || shots) alerted=true;
#ifdef SHOP_TEAM
    command=keys;
    bank=bend::bank;
}

GBA_OPTIMIZE("Os") void Status::shoot(World& world) {
    const auto& h=world.heading;
    const unsigned keys=command;
#else
    maneuver(world);
#endif
    Line line{};
    sight(world,stick,line);
    const bool blind=cover.blind && !cover.crossing;
    // L alone can bypass the cover prompt for a stationary shot.
    // Keep the trigger silent even if a sprint stalls against a wall.
    const bool running=runner.motion==play::Run ||
                       ((keys&Sprint) && (keys&(Left|Right|Push|Back)));
    const bool loose=!running && !(keys&Aim) && !cover.down && !cover.rising && !runner.travel &&
                     !h.orbit && !h.elapsed && !flipped && !cover.consumed &&
                     (!cover.attached || blind);
    if (press && (keys&Action) && (keys&Aim) && !reload && !cooldown) waiting=true;
    const bool firing=loose || (laser && raise>=ready);
    const bool pulling=(keys&Action) && (weapons[weapon].automatic || press || (waiting && !loose));
    if (loose && pulling && !reload && !cooldown && ammo) looseAim(world,line,blind);
#else
    const bool pulling=(keys&Action) && (weapons[weapon].automatic || press);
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
    if (firing && pulling && !obstructed && !reload && !cooldown && ammo) {
#ifdef SHOP_ELBOW
        if (h.leg==1 && !alerted) {
            alerted=true;
            phase=Crossing;
        }
#endif
        --ammo;
        ++shots;
        waiting=false;
        cover.blindRecoil=blind ? 7 : 0;
        const int period=weapons[weapon].halfTics;
        halfTic=(period&1) && !halfTic;
        cooldown=period/2+halfTic;
        recoil=4;
#ifdef SHOP_ELBOW
        if (aimSurface) {
            // Keep the fired center ray through kick and subsequent aim changes.
            outgoing.point=aim;
            outgoing.surface=true;
            surfaceLife=dischargeTicks;
            surfaceLeg=h.leg;
        }
        discharge(world,line,loose);
#else
        kick.fire(weapon,shots,false);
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
#endif
    }
#ifdef SHOP_ELBOW
    if (!(keys&Aim) || (obstructed && raise>=ready)) waiting=false;
    if (loose) lock=-1;
#ifndef SHOP_TEAM
    counterattack(world);
#endif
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
#ifdef SHOP_TEAM
    if (visible)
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
    if (p.x.raw()<bend::p08 && p.z.raw()<bend::eastAt(36)) {
        if (!alerted) return;
        if (p.z.raw()<bend::eastAt(27)) {
            for (auto& g:enemies) if (g.untilShot<27) g.untilShot=27;
            return;
        }
    }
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
        // Keep the two firefights separate across the blind bend.
        if (eastMask&(1u<<i)) {
            if (p.z.raw()<bend::p09 ||
                __builtin_abs(p.z.raw()-w.actor(i).z.raw())+
                __builtin_abs(p.x.raw()-w.actor(i).x.raw())>34*256) continue;
        } else if (i==2 ? p.z.raw()<bend::p07 : p.z.raw()>bend::p07+12*256) continue;
        auto& g=enemies[i];
        auto& a=w.actor(i);
        auto& t=tactics[i];
        if (t.rush) --t.rush;
        // A longer reload may run down while pinned. Recognition starts
        // afresh after recovery, followed by the full committed aim.
        if ((t.pressure || Order(t.order)==Order::Withdraw) && g.untilShot<=27) continue;
        if (g.untilShot==cycle-39) play::SetMobjState(level::runtime,a,guardPose(a,false));
        // Keep posture and lean consistent between windup and impact.
        const auto from=bend::contact(a.sector,a.x.raw(),a.y.raw()+targetHeight,a.z.raw());
        const int height=cover.down ? 224 : 832-runner.crouch*92;
        const int lift=cover.down ? 64 : 128-runner.crouch*12;
        const int lean=runner.aiming ? cover.lean() : 0;
        auto visible=[&](bend::Contact* point) {
            return exposed(from,p,h.leg,height,lift,point,lean,h.sideways && cover.inward());
        };
#ifdef SHOP_TEAM
        // Independent players are scored by Session. For AI play compare
        // exposure in the current chart before committing to either body.
        const bool available=withAI && partner.active && teammate.health &&
                             partner.sector==a.sector && !teammate.nav.vault;
        auto partnerVisible=[&](bend::Contact* point) {
            if (!available) return false;
            const int chest=teammate.action==9 ? Kane::lowChest : targetHeight;
            // Check one sample to begin a windup across the aisle.
            // Resolve head and shoulder exposure once at commitment.
            if (!point) return !bend::screened(from,bend::contact(a.sector,
                partner.x.raw(),partner.y.raw()+chest,partner.z.raw()));
            return exposed(from,partner,a.sector,chest,120,point);
        };
        auto preferKane=[&]() {
            if (!available) return false;
            auto range=[&](const Mobj& target) {
                return __builtin_abs(a.z.raw()-target.z.raw())+
                       __builtin_abs(a.x.raw()-target.x.raw());
            };
            // A raised rifle draws fire, but a guard will not watch a
            // concealed opponent while the other is in the open.
            const int threat=teammate.recoil ? 768 : teammate.action==5 ? 384 : 0;
            const int penalty=teammate.action==9 ? 512 : 0;
            return range(partner)+penalty-threat<range(p);
        };
#else
        // Compile out the second target without changing solo acquisition.
        const auto& partner=p;
        auto partnerVisible=[](bend::Contact*) { return false; };
        auto preferKane=[] { return false; };
#endif
        if (g.untilShot<=27) {
            if (!alerted || h.leg!=a.sector || h.elapsed || h.orbit || t.vault || t.duck ||
                ceaseFire>26) {
                g.untilShot=27;
                continue;
            }
            // Fifteen tics of continuous exposure to acquire. Never update
            // the remembered position from a target hidden by a partition.
            // The 13-to-12 transition performs its own full exposure test.
            if (h.leg==2 && g.untilShot>13) {
                const bool onPlayer=visible(nullptr);
                if (!onPlayer && !partnerVisible(nullptr)) {
                    g.untilShot=27;
                    continue;
                }
                const auto& observed=onPlayer ? p : partner;
                t.lastX=observed.x.raw();
                t.lastZ=observed.z.raw();
                t.memory=pressure::memoryTicks;
            }
            if (h.ahead(a.x.raw()-p.x.raw(),a.z.raw()-p.z.raw())<0)
                turnHint=AboutFace;
        }
        if (--g.untilShot==12) {
            bend::Contact point;
            const bool prefer=preferKane();
            bool atPartner=prefer && partnerVisible(&point);
            if (!atPartner && !visible(&point)) {
                if (prefer || !partnerVisible(&point)) {
                    g.untilShot=27;
                    continue;
                }
                atPartner=true;
            }
#ifdef SHOP_TEAM
            t.aimKane=independent ? playingKane : atPartner;
#endif
            const auto& observed=atPartner ? partner : p;
            t.lastX=observed.x.raw();
            t.lastZ=observed.z.raw();
            t.memory=pressure::memoryTicks;
            accuracy::spread(point,a,postId(i),ticks,t,g.health,
                             !atPartner && runner.motion==play::Run);
            t.aimX=point.x;
            t.aimY=point.y;
            t.aimZ=point.z;
            // Hold this exact bearing through discharge, even if the
            // target sidesteps or ownership changes after the shot.
            a.facing=cordicAtan2(point.x-a.x.raw(),point.z-a.z.raw());
#ifdef SHOP_TEAM
            if (withAI) {
                if (t.aimKane) ++teammate.aimedAt;
                else ++teammate.aimedLynch;
            }
#endif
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
            (atPartner && !available);
        const int top=atPartner ? (teammate.action==9 ? Kane::lowHead : bend::guardHead) : height+lift;
#else
        constexpr bool atPartner=false, leftArea=false;
        const auto& focus=p;
        const int top=height+lift;
#endif
        // Keep the existing lateral and depth allowances, but test the
        // frozen sample against the body's current stance and elevation.
        const int side=atPartner ? 0 : lean;
        const bool endLean=h.sideways && cover.inward();
        const bool evaded=leftArea || t.aimY<focus.y.raw() || t.aimY>focus.y.raw()+top ||
            __builtin_abs(t.aimX-focus.x.raw()-(endLean ? 0 : side))>320 ||
            __builtin_abs(t.aimZ-focus.z.raw()+(endLean ? side : 0))>512;
        const auto point=bend::contact(a.sector,t.aimX,t.aimY,t.aimZ);
        // Resolve the scenery once. On a dodge the same ray continues
        // beyond the empty sample, with no additional actor hit test.
        auto stop=point;
        if (evaded) {
            int dx=point.x-from.x,dy=point.y-from.y,dz=point.z-from.z;
            // Power-of-two extension preserves bearing exactly and keeps
            // each slab delta below 96 units on the active engagement path.
            if (dx || dy || dz) {
                while (__builtin_abs(dx)<12288 && __builtin_abs(dy)<12288 && __builtin_abs(dz)<12288) {
                    dx*=2;
                    dy*=2;
                    dz*=2;
                }
                stop={from.x+dx,from.y+dy,from.z+dz};
            }
        }
        end.surface=bend::blocked(from,stop,end.point);
        end.blocked=end.surface || evaded;
        if (!end.surface) end.point=point;
        t.discharge=dischargeTicks;
        ++t.bursts;
        g.untilShot=i!=1 && (t.bursts&1) ? 22 : cycle;
        ceaseFire=g.untilShot==cycle ? 42 : 12;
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
    // Track the intended bearing continuously across the two hysteresis
    // thresholds. Switching the drawing must never tug a stationary sight.
    // Smoothstep reaches the old wide shoulders at either end of the sweep.
    const int center=cover.left && (cover.attached==Rail || cover.down) ? 152 : -152;
    const int angle=yaw-center+512;
    const int t=angle<0 ? 0 : angle>1024 ? 1024 : angle;
    const int easing=(t*t*(3072-2*t))>>20;
    const int boom=(easing-512)*5/8;
    if (cover.down || cover.rising) {
        view.normal.eye=768;
        view.normal.pitch=-1520;
        view.normal.shoulder=raise ? boom : 352;
    }
    const int shoulder=cover.inward() ? 80*aimBlend : boom;
    view.aim.shoulder=shoulder+yaw/6;
    // Ease the silhouette across the view on the original hysteresis clock.
    // Keep the camera itself still if the player releases the D-pad partway.
    world.spritePlan.shoulderQ8=raise ? (shoulder-80*aimBlend)*runner.zoom/zoomTicks : 0;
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
    if (world.heading.backward) view.margin=32;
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
        static_assert(zoomTicks==8);
        int roomBehind=p.z.raw()-spatial::bounds(p.sector).start;
#ifdef SHOP_FOLDED
        if (world.heading.backward) roomBehind=spatial::bounds(p.sector).end-p.z.raw();
#endif
        const int rearSpace=roomBehind-view.normal.distance-view.normal.lagZ-view.margin-16;
        int tracking=256;
#ifdef SHOP_ELBOW
        if (view.focusOffsetZ) tracking=p.z.raw()>=easeEnd ? 0 : (easeEnd-p.z.raw())>>2;
#endif
        handicam.apply(view,runner,ticks,kick,hurt,reload ? 1+reloadTime(weapon)-reload : 0,rearSpace,tracking);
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
        // Keep the shoulder off the CRT stack in the narrow chute.
        if (p.x.raw()<bend::northAt(60) && p.z.raw()<bend::eastAt(30) && !h.sideways) {
            if (request.x>-44*256) request.x=-44*256;
            if (request.x<-46*256) request.x=-46*256;
        }
        const auto clipped=bend::constrainBoom({p.x.raw(),p.z.raw()},request,clearance,
            eye.y.raw()<target ? eye.y.raw() : target,approach);
        world.recoverX.contact(clipped.x-x);
        world.recoverZ.contact(clipped.z-z);
        eye.x=WorldX::fromRaw(clipped.x);
        eye.z=MapCoord::fromRaw(clipped.z);
        // The eye tracks the runner, but cannot sink into the high side
        // of a descent when the runner falls or crawls downhill.
        const int support=bend::groundAt(clipped.x,clipped.z);
        const int low=bend::cameraGrade(clipped.x,clipped.z,support)+512;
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
#ifndef SHOP_ELBOW
    if (z<profile::firstZ+minGap+64) return false;
#endif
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
#ifdef SHOP_TEAM
// At zoom five the illustrated shoulder reaches the bottom of the frame.
// Keep the distance hysteresis, but leave the crop before its hem is visible.
constexpr auto illustratedArt=[] {
    auto a=art;
    a.enterZoom=a.exitZoom=5;
    return a;
}();
#endif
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
    if (reload || cover.down || cover.rising || cover.inward()) {
        auto cfg=movement;
        if (reload) cfg.walk=movement.walk*5/8;
        cover.movement(w,cfg,cmd);
        w.Tick(runner,cfg,cmd);
    } else {
        w.Tick(runner,movement,cmd);
    }
    const int screenX=h.right(feet.x.raw()-startX,feet.z.raw()-startZ);
    const int screenZ=h.ahead(feet.x.raw()-startX,feet.z.raw()-startZ);
    if (h.sideways) runner.side=(screenX>0)-(screenX<0);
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
    } else if (flipped || h.elapsed || runner.zoom || runner.aiming ||
        runner.crouch || runner.motion==Vault) {
        facing.body=0;
        facing.spin=0;
    } else if (runner.motion!=play::Stand) {
        // Stand keeps the last resolved heading, turn sense and foot phase.
        // Releasing partway through a rotation stops it at that angle too.
        const int dx=screenX, dz=screenZ;
#ifndef SHOP_LONGPLAY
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
#ifdef SHOP_ELBOW
    w.spritePlan.surfaceImpact=surfaceLife!=0;
    w.spritePlan.guardBodies=0;
    for (int i=0;i<slots;++i) {
        const auto& t=tactics[i];
        auto beat=t.beat(enemies[i].untilShot);
        if (!enemies[i].health) {
            // Keep the original post transform and last silhouette until reset.
            // Only the camera copy can be active after the lethal simulation tic.
            w.spritePlan.guardBodies|=1u<<i;
            if (!t.collapse) beat=t.death==GuardDeath::Covered ? GuardBeat::Slump2 :
                t.death==GuardDeath::Advancing ? GuardBeat::Fall : GuardBeat::Back2;
        }
        w.spritePlan.guardBeat[i]=uint8_t(beat);
        if (t.discharge && incoming[i].surface) w.spritePlan.surfaceImpact=true;
#ifdef SHOP_TEAM
        w.spritePlan.guardReaction[i]=t.reaction;
        w.spritePlan.guardCollapse[i]=t.collapse;
#endif
    }
#endif
#ifdef SHOP_TEAM
    w.actor(KaneSlot)=teammate.actor;
    w.spritePlan.kaneAction=teammate.action;
#ifndef SHOP_EXPOSURE
    w.spritePlan.independent=independent;
#endif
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
    auto& plan=w.spritePlan;
    plan.weapon=weapon;
    const unsigned key=reload ? reloadFrame(weapon,reload) : 0;
    plan.actionBeat=reload ? (key<5 ? 2 : key<6 ? 3 : 4) : int(recoil>=3);
#ifdef SHOP_TEAM
    plan.fullBody=weapon!=Unarmed;
    const auto& character=plan.fullBody ? illustratedArt : art;
#else
    const auto& character=art;
#endif
    play::animate(w,runner,movement,character,reload,recoil);
#ifdef SHOP_ELBOW
    plan.coverPose=cover.pose(*this);
#ifdef SHOP_LONGPLAY
    if (weapon && (reload || recoil) && runner.motion!=Vault)
        plan.gait=runner.motion==play::Stand ? 4 : (w.heading.spin ? w.heading.gait : runner.stride)>>8;
#endif
#ifdef SHOP_TEAM
    // Select an illustration without advancing either animation clock.
    plan.scene=0;
    plan.reflected=false;
    plan.sprinting=plan.fullBody && runner.motion==play::Run;
    plan.sightKey=plan.bodyKey=0;
    if (plan.fullBody) {
        plan.weapon=weapon;
        if (runner.motion!=Vault) plan.gait=runner.motion==play::Stand ? 4 :
            (w.heading.spin ? w.heading.gait : runner.stride)>>8;
        constexpr uint8_t drawing[]={1,1,2,3,3,4,5,6,7,8,8,9};
        const unsigned impulse=recoil==4 ? 1 : recoil==3 ? 2 : recoil ? 3 : 0;
        plan.bodyKey=reload ? drawing[key] : impulse && !plan.sprinting ? 9+impulse : 0;
        plan.sightKey=impulse ? impulse : raise==1 ? 4 : raise==2 || raise==3 ? 5 :
            !raise && !reload && runner.zoom && runner.motion==play::Stand ? (runner.zoom>4 ? 5 : 4) : 0;
        cover.illustrate(*this,plan);
    }
#endif
    if ((fallTicks || plantTicks) && !runner.aiming && !runner.close && !reload && !w.spritePlan.coverPose) {
        w.spritePlan.gait=!fallTicks ? 3 : fallTicks<8 ? 1 : 2;
        play::SetMobjState(level::runtime,p,fallTicks && fallTicks<8 ? art.tuck : art.plant);
    }
    w.spritePlan.yaw=yaw+kick.x;
    w.spritePlan.pitch=pitch+kick.y;
    w.spritePlan.raise=raise;
    w.spritePlan.aimBlend=aimBlend;
    w.spritePlan.sightActive=laser;
    if (laser) {
        w.spritePlan.hitX=poseAim.x;
        w.spritePlan.hitY=poseAim.y;
        w.spritePlan.hitZ=poseAim.z;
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
            status.reset(world,!(held & mask(Key::Right)));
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
        if (mode==Paused || (held&mask(Key::B))) {
            mode=mode==Running ? Paused : Running;
            status.bHeld=status.chord=false;
            return;
        }
        viewed().cycleGun(view(world));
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
