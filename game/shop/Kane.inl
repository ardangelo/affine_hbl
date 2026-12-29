#include <initializer_list>
#include "math/trig.hpp"
#include "game/play/PlayerAnimation.hpp"

namespace shop {
namespace {
constexpr int formation = 3*256;
constexpr int holdRadius = 4*256+128;
constexpr int response = 10, interval = 16, settle = 16;

// Pick a post once per move. Settle beside the runner when the lead
// position is inside a counter.
Goal formationPoint(const Mobj& a, const Mobj& p, int leg,int advance=formation) {
    const int x=p.x.raw(), z=p.z.raw();
    int side=a.x.raw()<x ? -1 : 1;
    if (a.x.raw()==x && x<0) side=-1;
    if (x>room::half-formation) side=-1;
    if (x<formation-room::half) side=1;
    const int limit=leg==0 ? room::arcadeLimit-radius :
                    leg==1 ? room::approach(1)+room::eastCounter-room::shutterCenter-radius :
                    stockContact;
    const int lead=clamp(z+advance,leg==2 && room::bank ? room::marketEntry+radius : 0,limit);
    const int lateral=clamp(x+side*formation,radius-room::half,room::half-radius);
    const int opposite=clamp(x-side*formation,radius-room::half,room::half-radius);
    for (int depth : {lead,z}) {
        for (int lane : {lateral,opposite,x}) {
            if (leg<2 && ((depth>nearRail(leg) && z<farRail(leg)) ||
                          (depth<farRail(leg) && z>nearRail(leg)))) continue;
            if (room::inLane(leg,lane,depth,radius)) return {lane,depth};
        }
    }
    return {a.x.raw(),a.z.raw()};
}

// Eight directions in the current chart. The drawing eye can rotate
// independently of the direction of the shot or the last footfall.
Angle kaneHeading(int dx,int dz) {
    const int x=__builtin_abs(dx), z=__builtin_abs(dz);
    int angle=x*2<z ? 0 : z*2<x ? 16384 : 8192;
    if (dz<0) angle=32768-angle;
    return Angle{uint16_t(dx<0 ? -angle : angle)};
}

// At a defended row find the near corner on Lynch's side of the
// obstacle. The firing lane is outside the edge, the refuge inside it.
// Use real map boundaries and reject a post that would crowd Lynch.
int positionForFire(Kane& k, Status& s, World& w) {
    const int leg=w.heading.leg;
    const auto& p=w.actor(playerSlot);
    const int px=p.x.raw(), pz=p.z.raw();
    if (!leg || w.heading.backward || w.heading.elapsed) return -1;
    for (int i=0;i<3;++i) {
        const auto& g=w.actor(i);
        const int dz=g.z.raw()-pz;
        if (!s.engaged(i) || g.sector!=leg || dz<0 || dz>13*256) continue;
        if (leg==1) {
            if (pz>nearRail(1) || pz<nearRail(1)-5*256 || g.z.raw()<farRail(1)) continue;
            k.edgeZ=nearRail(1);
            // Spread out against a pair, then close the gap once one lane is safe.
            const int gap=s.engaged(1) && s.engaged(2) ? 960 : 512;
            k.shelter=k.lane=px+(px>0 ? -gap : gap);
        } else {
            if (!room::bank && (i==2 || !s.reserve[i].deployed)) continue;
            const auto& b=room::panels()[room::bank ? 1+i*2 : i ? 6 : 1];
            if (pz>b.z0-radius || pz<b.z0-6*256) continue;
            const int side=px<b.x0 || b.x1==room::half ? -1 : 1;
            const int edge=side<0 ? b.x0 : b.x1;
            k.edgeZ=b.z0-radius;
            k.shelter=edge-side*320;
            k.lane=edge+side*384;
        }
        if (k.edgeZ-pz<2*radius && (__builtin_abs(px-k.lane)<2*radius ||
            __builtin_abs(px-k.shelter)<2*radius || (px>k.lane)!=(px>k.shelter))) continue;
        if (room::inLane(leg,k.lane,k.edgeZ,radius) &&
            room::inLane(leg,k.shelter,k.edgeZ,radius)) return i;
    }
    return -1;
}

int kaneTarget(Status& s,World& w,const Mobj& a) {
    const int leg=w.heading.leg;
    if (a.sector!=leg || s.ceaseFire>(leg ? 30 : 0) || s.phase==Lost || s.phase==Won) return -1;
    const auto& p=w.actor(playerSlot);
    const auto muzzle=room::contact(leg,a.x.raw(),a.y.raw()+muzzleHeight,a.z.raw());
    // Use the same volumes as the player's shot. Put Lynch first so a
    // coplanar or overlapping hit always cancels the shot.
    room::Contact bodies[3]{room::contact(leg,p.x.raw(),p.y.raw(),p.z.raw())};
    int best=-1, range=16*256;
    for (int i=0;i<3;++i) {
        const auto& guard=w.actor(i);
        if (!s.engaged(i) || guard.sector!=leg) continue;
        const int distance=__builtin_abs(guard.x.raw()-a.x.raw())+
                           __builtin_abs(guard.z.raw()-a.z.raw());
        if (distance>=range) continue;
        bodies[1]=room::contact(leg,guard.x.raw(),guard.y.raw()-s.tactics[i].duck*duckStep,guard.z.raw());
        auto chest=bodies[1];
        chest.y+=targetHeight;
        room::Contact impact;
        if (room::trace(muzzle,chest,impact,bodies)!=1) continue;
        best=i;
        range=distance;
    }
    return best;
}
} // namespace

void Kane::takeHit() {
    if (!health) return;
    ++injuries;
    hurt=12;
    recovery=Status::recoveryDelay;
    seekCover=true;
    target=-1;
    aimTime=recoil=0;
    if (!--health) {
        down=90;
        post=-1;
        hide=0;
        action=8;
    }
}

GBA_OPTIMIZE("Os") void Kane::tick(Status& s,World& w) {
    const auto& p=w.actor(playerSlot);
    const int leg=w.heading.leg;
    if (hurt) --hurt;
    if (down) {
        if (!--down) {
            health=1;
            recovery=Status::recoveryDelay;
        }
    } else if (recovery && !danger && !--recovery) {
        if (++health<3) recovery=Status::recoveryStep;
        else seekCover=false;
    }
    if (!actor.active || bank!=room::bank) {
        // The closed door hides the bank swap. Carry the magazine across
        // but drop any pending shot at a guard from the previous bank.
        actor=p;
        actor.sector=leg;
        actor.type=play::findNamed(level::runtime.thingTypes,"runner");
        play::SetMobjState(level::runtime,actor,play::stateNamed("idle"));
        // Start on Lynch's side of the counter. A later move can take
        // Kane over it using the same vault as the guards.
        const auto goal=leg==0 ? Goal{p.x.raw()+formation,p.z.raw()} :
                                formationPoint(actor,p,leg);
        actor.x=WorldX::fromRaw(goal.x);
        actor.z=MapCoord::fromRaw(goal.z);
        actor.y=MapCoord::fromRaw(leg==2 ? room::groundAt(goal.x,goal.z) : room::floorY);
        actor.facing=Angle{};
        bank=room::bank;
        nav={};
        post=-1;
        rest=hide=0;
        watch=aimTime=recoil=0;
        target=-1;
        danger=0;
        action=down ? 8 : 0;
        return;
    }
    if (down) {
        action=8;
        return;
    }
    if (recoil) --recoil;
    if (reload && !--reload) rounds=weapons[Rifle].capacity;
    if (!rounds && !recoil && !reload) reload=reloadTime(Rifle);

    // Let the player take the first step or raise a weapon before the
    // teammate opens fire. Turning the camera alone is not a command.
    if (!engaged) {
        const auto& spawn=level::mapThings[playerSlot];
        engaged=s.runner.aiming || s.shots || leg || p.x.raw()!=spawn.xQ8 || p.z.raw()!=spawn.zQ8;
    }
    const int x=actor.x.raw(), z=actor.z.raw();
    const int dxToRunner=__builtin_abs(p.x.raw()-x), dzToRunner=__builtin_abs(p.z.raw()-z);
    const bool crossing=leg!=actor.sector;
    const bool acrossRail=leg<2 && ((z<=nearRail(leg) && p.z.raw()>=farRail(leg)) ||
                                    (z>=farRail(leg) && p.z.raw()<=nearRail(leg)));
    const bool distant=crossing || acrossRail || dxToRunner>holdRadius || dzToRunner>holdRadius;
    const bool running=s.runner.motion==play::Run;
    // A lateral sprint along a defended rail has no room on the far
    // side. Yield toward the open floor before the two bodies overlap.
    if (!crossing && leg<2 && running && w.heading.sideways && !nav.vault &&
        z<=nearRail(leg) && dzToRunner<8*radius && dxToRunner<8*radius &&
        ((w.heading.axis()==3) == (p.x.raw()>x)) &&
        z>=160 && room::inLane(leg,x,z-160,radius)) {
        actor.z=MapCoord::fromRaw(z-160);
        actor.facing=Angle{32768};
        watch=response;
        nav.travelling=false;
        post=target=-1;
        rest=hide=aimTime=0;
        gait+=160;
        action=1+(gait/256)%4;
        return;
    }
    // Leave the landing clear when Lynch slides along a rail.
    if (!crossing && leg<2 && !nav.vault && z<=nearRail(leg) && dzToRunner<2*radius &&
        dxToRunner<3*radius && s.ceaseFire<=42 && !s.enemies[0].health && (!leg || (!s.enemies[1].health && !s.enemies[2].health))) {
        const int side=x<p.x.raw() ? -1 : 1;
        const int nx=x+side*80;
        if (room::inLane(leg,nx,z,radius)) {
            actor.x=WorldX::fromRaw(nx);
            gait+=80;
            action=1+(gait/256)%4;
            return;
        }
    }
    // A stationary post can end up in the path of a lateral sprint.
    // Step across the line of approach, then hold the new position.
    if (!crossing && leg==2 && running && !nav.travelling &&
        dxToRunner<4*radius && dzToRunner<4*radius) {
        const bool lateral=dxToRunner<dzToRunner;
        const int sign=(lateral ? x<p.x.raw() : z<p.z.raw()) ? -1 : 1;
        for (int offset : {sign*80,-sign*80}) {
            const int nx=x+(lateral ? offset : 0), nz=z+(lateral ? 0 : offset);
            if (__builtin_abs(nx)>room::half-radius || nz>stockContact ||
                nz<(room::bank ? room::marketEntry+radius : room::shutter.z) ||
                !room::inLane(leg,nx,nz,radius)) continue;
            actor.x=WorldX::fromRaw(nx);
            actor.z=MapCoord::fromRaw(nz);
            actor.y=MapCoord::fromRaw(room::groundAt(nx,nz));
            aimTime=0;
            target=-1;
            gait+=80;
            action=1+(gait/256)%4;
            return;
        }
    }
    // A short pause gives Kane a chance to select cover. Keep that
    // choice through the burst, even as the defender strafes.
    if (running || s.runner.motion==play::Walk || crossing || nav.vault || !engaged || s.ceaseFire>42 ||
        w.heading.elapsed || (post>=0 && !s.engaged(post))) {
        rest=hide=0;
        post=-1;
    } else if (post<0 && ++rest>=8) {
        rest=0;
        post=positionForFire(*this,s,w);
        if (post>=0) hide=18;
    }
    // Do not read the player's buttons to dodge. A committed enemy
    // shot gives a brief warning. Wounds override the current burst.
    const bool reacting=danger && danger<=4 && !recoil;
    if (post<0 && (seekCover || reacting) && !crossing && !nav.vault && !running && !w.heading.elapsed) {
        if (!leg && s.engaged(0) && z<=nearRail(0) && z>=nearRail(0)-512) {
            post=0;
            shelter=lane=x;
            edgeZ=nearRail(0);
        } else post=positionForFire(*this,s,w);
    }
    if (post>=0) {
        // A low rail leaves the head exposed. Pop back up after the
        // burst there, but stay behind a solid corner for a full second.
        if (seekCover) hide=leg<2 ? 12 : 34;
        else if (reacting && hide<14) hide=14;
        if (reload>hide) hide=reload;
        const int gx=hide ? shelter : lane;
        nav.delay=nav.review=0;
        nav.travelling=false;
        if (x!=gx || z!=edgeZ) {
            target=-1;
            aimTime=0;
            step(actor,nav,{gx,edgeZ},88);
            const int dx=actor.x.raw()-x,dz=actor.z.raw()-z;
            actor.facing=kaneHeading(dx,dz);
            gait+=__builtin_abs(dx)+__builtin_abs(dz);
            action=1+(gait/256)%4;
            return;
        }
        const auto& foe=w.actor(post);
        actor.facing=kaneHeading(foe.x.raw()-x,foe.z.raw()-z);
        if (hide) {
            if (action!=9 || seekCover) {
                // A rail can protect the torso while a high shot can
                // still graze the head. Resolve the hit separately.
                const auto chest=room::contact(leg,x,actor.y.raw()+lowChest,z);
                const auto from=room::contact(leg,foe.x.raw(),foe.y.raw()+targetHeight,foe.z.raw());
                room::Contact stop;
                if (room::blocked(from,chest,stop)) {
                    if (action!=9) ++covers;
                    if (seekCover) ++retreats;
                } else hide=1;
                seekCover=false;
            }
            target=-1;
            aimTime=0;
            if (--hide) {
                action=9;
                return;
            }
            action=0;
            return;
        }
    }
    if (post<0 && hurt && !running && !nav.vault && !crossing) {
        // In the open a low profile buys time to find the next barrier.
        // A crouch alone never counts as protected cover.
        action=9;
        return;
    }
    const bool pursue=post<0 && (crossing || nav.vault || (running && nav.travelling) ||
                       (distant && (running || nav.travelling)) || dxToRunner+dzToRunner>8*256);
    const int next=!engaged || pursue || reload ? -1 : kaneTarget(s,w,actor);
    if (next!=target) aimTime=0;
    target=next;
    if (target>=0) {
        // A firing position becomes the new post, even mid-stride.
        nav.travelling=false;
        nav.delay=0;
        // A fleeting sighting shouldn't snap the rifle up. Keep the
        // previous stance until the same target stays exposed.
        if (!recoil) ++aimTime;
        if (aimTime<=response) {
            action=recoil ? 6 : 0;
            return;
        }
        const auto& enemy=w.actor(target);
        // Keep the actual trace endpoint through recoil, including a killing
        // hit. The next draw may already have removed or replaced the guard.
        sight=room::contact(leg,enemy.x.raw(),
            enemy.y.raw()-s.tactics[target].duck*duckStep+targetHeight,enemy.z.raw());
        actor.facing=cordicAtan2(enemy.x.raw()-x,enemy.z.raw()-z);
        watch=response;
        if (aimTime>=response+settle) {
            ++fired;
            ++hits;
            --rounds;
            recoil=5;
            aimTime=response;
            if (!--s.enemies[target].health) {
                ++kills;
                play::RemoveMobj(w.actor(target));
                if (s.lock==target) s.lock=-1;
                if (s.defeated()==Status::rosterSize) s.phase=Won;
                else if (!target && s.phase==Arcade) s.phase=Clear;
                target=-1;
                aimTime=0;
            }
        }
        action=recoil ? 6 : 5;
        return;
    }

    if (post>=0) { action=recoil ? 6 : reload ? 7 : 0; return; }

    // Short lateral adjustments and backsteps should leave the post
    // alone. Only a sustained separation starts a new movement order.
    if (!nav.travelling) {
        if (!distant) nav.delay=0;
        else if (++nav.delay==response) {
            nav.travelling=true;
            nav.delay=nav.review=0;
        }
    }
    if (nav.vault) {
        vault(actor,nav);
    } else if (nav.travelling && crossing) {
        nav.review=0;
        const auto goal=exitRoute(actor,leg,0);
        // Don't race Lynch through the one-body-wide Arcade jamb.
        step(actor,nav,goal,!actor.sector ? 96 : 160);
        if (actor.x.raw()==goal.x && actor.z.raw()==goal.z &&
            (actor.sector!=2 || goal.z==room::shutter.z) &&
            (actor.sector!=1 || !leg || goal.x==room::center-room::north))
            cross(actor,leg);
    } else if (nav.travelling) {
        // Commit to the original destination between checks. If Lynch
        // is still outside the hold radius, lead him from a fresh post.
        if (!nav.review) {
            const int lead=running ? (w.heading.backward ? -6 : 6)*256 : formation;
            const auto post=formationPoint(actor,p,leg,lead);
            nav.x=post.x;
            nav.z=post.z;
            nav.review=running ? 10 : interval;
        }
        if (nav.review>1 || distant || running) --nav.review;
        const int speed=distant ? 160 : running ? 128 : 80;
        step(actor,nav,{nav.x,nav.z},speed);
        // Yield the runner's lane instead of walking through him when
        // our post lies across his path. Keep the same side until clear.
        const int clearance=3*radius;
        const int nz=actor.z.raw();
        if (!nav.vault && __builtin_abs(nz-p.z.raw())<clearance &&
            __builtin_abs(actor.x.raw()-p.x.raw())<clearance) {
            const int side=x<p.x.raw() ? -1 : 1;
            const int nx=x+clamp(p.x.raw()+side*clearance-x,-speed,speed);
            if (__builtin_abs(nx)<=room::half-radius && room::inLane(leg,nx,nz,radius))
                actor.x=WorldX::fromRaw(nx);
            else if (dzToRunner>=clearance) {
                actor.x=WorldX::fromRaw(x);
                actor.z=MapCoord::fromRaw(z);
                if (leg==2) actor.y=MapCoord::fromRaw(room::groundAt(x,z));
            }
        }
        if (!nav.vault && ((actor.x.raw()==nav.x && actor.z.raw()==nav.z) ||
            (!distant && !running && actor.x.raw()==x && actor.z.raw()==z)))
            nav.travelling=false;
    }
    const int dx=actor.x.raw()-x, dz=actor.z.raw()-z;
    if (dx || dz) {
        watch=0;
        actor.facing=kaneHeading(dx,dz);
        gait+=__builtin_abs(dx)+__builtin_abs(dz);
    } else if (watch && !--watch) {
        // After losing contact, resume watching the route from the
        // current post instead of pointing across Lynch indefinitely.
        actor.facing=Angle{};
    }
    action=recoil ? 6 : reload ? 7 : (dx || dz || nav.vault) ? 1+(gait/256)%4 : 0;
}
} // namespace shop
