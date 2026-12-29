#include "game/level/Level.hpp"
#ifdef SHOP_TEAM
#include "Encounter.hpp"
#include "Patrol.hpp"
#include "system/Optimize.hpp"

extern "C" {
// Optional command mailbox for a second controller. Written at tic boundaries.
EWRAM_BSS volatile uint16_t coopInput;
}

namespace shop {
namespace {
namespace room=turns::elbow;

// Each player has a local chart and a three-slot working set. The persistent
// identity is the spawn index in Session::posts, never the sprite slot.
struct PlayerView {
    World& w;
    Status& s;

    void select() const { room::bank=s.bank; }
    Mobj& body() const { return w.actor(playerSlot); }

    void load(int i,const Status::Reserve& post) {
        w.actor(i)=post.actor;
        s.enemies[i]=post.guard;
        s.tactics[i]=post.tactic;
        s.incoming[i]=post.impact;
        w.spritePlan.guardDrop[i]=post.tactic.duck*duckStep;
    }
    void store(int i,Status::Reserve& post) {
        post.actor=w.actor(i);
        post.guard=s.enemies[i];
        post.tactic=s.tactics[i];
        post.impact=s.incoming[i];
    }
    void copy(int i,PlayerView& from) {
        w.actor(i)=from.w.actor(i);
        s.enemies[i]=from.s.enemies[i];
        s.tactics[i]=from.s.tactics[i];
        s.incoming[i]=from.s.incoming[i];
        w.spritePlan.guardDrop[i]=from.w.spritePlan.guardDrop[i];
    }
    int score(const Mobj& guard) const {
        const auto& h=w.heading;
        const int distance=__builtin_abs(guard.z.raw()-body().z.raw())+
                           __builtin_abs(guard.x.raw()-body().x.raw());
        return distance+65536*__builtin_abs(h.leg-guard.sector)+
               (h.orbit || h.elapsed ? 32768 : 0)+(s.cover.down ? 4096 : 0)+
               s.runner.crouch*128-(s.recoil ? 768 : s.runner.aiming ? 384 : 0);
    }
    void partner(const PlayerView& other) {
        const auto& peer=other.s;
        auto& k=s.teammate;
        k.health=peer.health;
        k.hurt=peer.hurt;
        k.down=peer.cover.down;
        k.danger=peer.danger;
        k.actor.active=false;
        k.action=0;
        k.recoil=0;
        if (peer.bank!=s.bank) return;
        k.actor=other.body();
        k.actor.sector=other.w.heading.leg;
        k.actor.facing=Angle{uint16_t(other.w.heading.axis()*16384)};
        k.sight=peer.aim;
        k.recoil=peer.recoil;
        k.action=k.down ? 8 : peer.recoil ? 6 : peer.reload ? 7 :
                 peer.laser ? 5 : peer.runner.crouch ? 9 :
                 peer.runner.motion || peer.runner.travel ? 1+((peer.runner.stride>>8)&3) : 0;
    }
};
}

GBA_OPTIMIZE("Os") void Session::reset(World& first,bool patrol) {
    showKane=false;
    status.reset(first);
    if (patrol) startPatrol(first);
    kane.reset(second);
    status.independent=kane.independent=true;
    status.teamEnabled=kane.teamEnabled=true;
    kane.playingKane=true;
    kane.weapon=Rifle;
    kane.ammo=weapons[Rifle].capacity;
    PlayerView a{first,status}, b{second,kane};
    b.body().x=WorldX::fromRaw(a.body().x.raw()+3*256);
    kane.cover.probe(second,kane);
    kane.follow(second,0,true);
    for (int i=0;i<3;++i) a.store(i,posts[i]);
    for (int i=0;i<2;++i) posts[3+i]=status.reserve[i];
    for (int i=0;i<6;++i) posts[5+i]=status.relief[i/3][i%3];
    a.partner(b);
    b.partner(a);
    status.animate(first);
    kane.animate(second);
}

GBA_OPTIMIZE("Os") void Session::step(World& first,unsigned lynchKeys,unsigned kaneKeys) {
    PlayerView a{first,status}, b{second,kane};
    // Movement and doorway changes finish before either player can fire.
    a.select();
    status.travel(first,lynchKeys);
    b.select();
    kane.travel(second,kaneKeys);
    status.alerted=kane.alerted=status.alerted || kane.alerted;
    status.owners=kane.owners=0;
    unsigned shared=0;
    for (int i=0;i<3;++i) {
        auto& left=posts[status.post(i)];
        auto& right=posts[kane.post(i)];
        if (left.actor.active) play::TickMobj(level::runtime,left.actor);
        if (&left!=&right && right.actor.active) play::TickMobj(level::runtime,right.actor);
        a.load(i,left);
        b.load(i,right);
        const unsigned bit=1u<<i;
        if (&left!=&right) {
            status.owners|=bit;
            kane.owners|=bit;
            continue;
        }
        shared|=bit;
        // A committed shot stays with its target through the final 12 tics.
        const bool target=left.guard.untilShot<=12 ? left.tactic.aimKane :
                          b.score(left.actor)<a.score(left.actor);
        (target ? kane : status).owners|=bit;
    }
    a.select();
    status.maneuver(first);
    b.select();
    kane.maneuver(second);
    for (int i=0;i<3;++i) if (shared&(1<<i)) {
        if (status.owners&(1<<i)) b.copy(i,a);
        else a.copy(i,b);
    }

    // Fixed input order also breaks ties when both shots would be lethal.
    a.partner(b);
    b.partner(a);
    a.select();
    status.shoot(first);
    for (int i=0;i<3;++i) if (shared&(1<<i)) {
        kane.enemies[i].health=status.enemies[i].health;
        if (!status.enemies[i].health) play::RemoveMobj(second.actor(i));
    }
    b.select();
    kane.shoot(second);
    status.alerted=kane.alerted=status.alerted || kane.alerted;
    for (int i=0;i<3;++i) if ((shared&(1<<i)) && status.enemies[i].health!=kane.enemies[i].health) {
        status.enemies[i].health=kane.enemies[i].health;
        if (!kane.enemies[i].health) {
            play::RemoveMobj(first.actor(i));
            if (status.lock==i) status.lock=-1;
        }
    }
    kane.counterattack(second);
    a.select();
    status.counterattack(first);
    for (int i=0;i<3;++i) {
        if (status.owners&(1<<i)) a.store(i,posts[status.post(i)]);
        if (kane.owners&(1<<i)) b.store(i,posts[kane.post(i)]);
        if (shared&(1<<i)) {
            if (status.owners&(1<<i)) b.copy(i,a);
            else a.copy(i,b);
        }
    }
    int dead=0;
    for (const auto& post:posts) dead+=!post.guard.health;
    status.casualties=kane.casualties=dead;
    if (dead==Status::rosterSize) status.phase=kane.phase=Won;
    status.vendorHiding=kane.vendorHiding=status.vendorHiding || kane.vendorHiding;
    a.partner(b);
    b.partner(a);
    status.finish(first,!showKane);
    b.select();
    kane.finish(second,showKane);
    status.delivered=kane.delivered=status.delivered || kane.delivered;
    status.arrived=kane.arrived=status.arrived || kane.arrived;
    room::bank=viewed().bank;
}
}
#endif
