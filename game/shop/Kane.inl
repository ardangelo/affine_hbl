#include <initializer_list>
#include "math/trig.hpp"
#include "game/play/PlayerAnimation.hpp"

namespace shop {
namespace {
constexpr int formation = 3*256;
constexpr int holdRadius = 4*256+128;
constexpr int response = 6, settle = 9;

// Eight directions in the current chart. The drawing eye can rotate
// independently of the direction of the shot or the last footfall.
Angle kaneHeading(int dx,int dz) {
    const int x=__builtin_abs(dx), z=__builtin_abs(dz);
    int angle=x*2<z ? 0 : z*2<x ? 16384 : 8192;
    if (dz<0) angle=32768-angle;
    return Angle{uint16_t(dx<0 ? -angle : angle)};
}

int kaneTarget(Status& s,World& w,const Mobj& a) {
    const int leg=w.heading.leg;
    if (a.sector!=leg || s.ceaseFire>(leg ? 30 : 0) || s.phase==Lost || s.phase==Won) return -1;
    const auto& p=w.actor(playerSlot);
    const auto muzzle=room::contact(leg,a.x.raw(),a.y.raw()+muzzleHeight,a.z.raw());
    // Use the same volumes as the player's shot. Put Lynch first so a
    // coplanar or overlapping hit always cancels the shot.
    room::Contact bodies[3]{room::contact(leg,p.x.raw(),p.y.raw(),p.z.raw())};
    int best=-1, range=22*256;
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
        actor.z=MapCoord::fromRaw(p.z.raw()+formation);
        actor.y=MapCoord::fromRaw(leg==2 ? room::groundAt(actor.x.raw(),actor.z.raw()) : room::floorY);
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

    const int x=actor.x.raw(), z=actor.z.raw();
    const int distance=__builtin_abs(x-p.x.raw())+__builtin_abs(z-p.z.raw());
    engaged|=s.alerted || s.shots;
    const int px=p.x.raw(),pz=p.z.raw();
    // Commit to the other gap only once Lynch has picked his route.
    // Either path rejoins at the twin cases on the northbound aisle.
    if (pz<room::p09) flank=waypoint=0;
    else if (!flank && pz>=60*256 && pz<81*256) {
        if (px>=17*256 && pz<72*256) flank=1;
        else if (pz>=66*256 && px<17*256) flank=2;
    }
    static constexpr Goal cuts[][4]={
        {{11*256,64*256},{11*256,81*256},{28*256,81*256},{28*256,102*256}},
        {{14*256,63*256},{28*256,63*256},{28*256,81*256},{28*256,102*256}}
    };
    const bool split=flank && waypoint<4 && pz>=60*256 && pz<110*256;
    Goal goal=split ? cuts[flank-1][waypoint] : Goal{px,pz};
    const auto range=[&](Goal g){ return __builtin_abs(x-g.x)+__builtin_abs(z-g.z); };
    if (split && range(goal)<96) ++waypoint;
    if (rest) --rest;
    // Break contact at a reachable display. Stand clear of the edge
    // to shoot again after the committed shot has passed.
    if ((seekCover || danger) && !hide && !rest && distance<24*256) {
        static constexpr Goal shelterPosts[]={
            {-11*256,-16*256},{-6*256,9*256},{-5*256-128,35*256},
            {4*256,38*256},{10*256,56*256},{17*256,73*256},
            {19*256,84*256},{17*256,97*256},{6*256,99*256},
            {-15*256,95*256},{-28*256,97*256}
        };
        int best=8*256;
        for (auto g:shelterPosts) if (range(g)<best) {
            best=range(g);
            shelter=g.x;
            lane=g.z;
        }
        if (best<8*256) {
            ++retreats;
            hide=32;
        }
        seekCover=false;
        rest=75;
    }
    if (hide) {
        goal={shelter,lane};
        if (distance>28*256) hide=0;
        else if (range(goal)<96) {
            if (action!=9) ++covers;
            action=9;
            if (--hide>12) hide=12;
            target=-1;
            aimTime=0;
            return;
        } else --hide;
    }
    const int next=!engaged || (!split && distance>14*256) || hide || reload ? -1 : kaneTarget(s,w,actor);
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

    if (hide || split || distance>(px<=room::p11 ? 384 : holdRadius) ||
        (distance>2*256 && cell(x,z)!=cell(px,pz)))
        step(actor,goal,hide || split || distance>7*256 ? 144 : 92);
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
