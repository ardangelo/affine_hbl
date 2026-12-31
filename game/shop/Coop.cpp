#include "game/level/Level.hpp"
#if defined(SHOP_GAME) && defined(SHOP_TEAM)
#include "Corner.hpp"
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

// Both players share the same persistent defenders. Only the
// current target simulates each post. Both views receive the result.
struct PlayerView {
    World& w;
    Status& s;

    void select() const { room::bank=s.bank; }
    Mobj& body() const { return w.actor(playerSlot); }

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
        if (distance>34*256) return 131072+distance;
        const bool hidden=room::screened(room::contact(2,guard.x.raw(),guard.y.raw()+targetHeight,guard.z.raw()),
            room::contact(2,body().x.raw(),body().y.raw()+targetHeight,body().z.raw()));
        return distance+65536*hidden+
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
    b.body().z=MapCoord::fromRaw(a.body().z.raw()+3*256);
    kane.cover.probe(second,kane);
    kane.follow(second,0,true);
    for (int i=0;i<Status::slots;++i) {
        a.store(i,posts[i]);
        posts[i+Status::slots]=status.dormant[i];
    }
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
    // Behind the CRT throat neither player nor any guard has a
    // sightline. Preserve the encounter until the pair reaches P08.
    if (!status.alerted && !status.shots && !kane.shots &&
        a.body().x.raw()<room::p08 && b.body().x.raw()<room::p08 &&
        !(lynchKeys&Action) && !(kaneKeys&Action)) {
        status.owners=7; kane.owners=0;
        a.partner(b); b.partner(a);
        a.select(); status.shoot(first); status.finish(first,!showKane);
        b.select(); kane.shoot(second); kane.finish(second,showKane);
        if (!showKane) a.select();
        return;
    }
    status.owners=kane.owners=0;
    for (int i=0;i<Status::slots;++i) {
        auto& post=posts[status.postId(i)];
        // selectPosts already restored the local body. Advance the
        // animation only on the owner and publish it once after combat.
        if (status.postId(i)!=kane.postId(i)) {
            if (first.actor(i).active) play::TickMobj(level::runtime,first.actor(i));
            if (second.actor(i).active) play::TickMobj(level::runtime,second.actor(i));
            status.owners|=1u<<i;
            kane.owners|=1u<<i;
            continue;
        }
        const unsigned bit=1u<<i;
        // A committed shot stays with its target through the final 12 tics.
        const bool target=!post.guard.health || post.guard.untilShot<=12 ? post.tactic.aimKane :
                          b.score(post.actor)<a.score(post.actor);
        (target ? kane : status).owners|=bit;
        auto& body=(target ? second : first).actor(i);
        if (body.active) play::TickMobj(level::runtime,body);
    }
    a.select();
    if (status.shots || kane.shots) {
        if (!(status.eastMask&2)) status.tactics[1].rush=120;
        if (!(kane.eastMask&2)) kane.tactics[1].rush=120;
    }
    status.maneuver(first);
    b.select();
    kane.maneuver(second);
    // Only the two sights need a second copy of the moved guards
    // before the shared post is committed at the end of the tic.
    const bool aim=(lynchKeys|kaneKeys)&(Aim|Action) || status.raise || kane.raise ||
                   status.waiting || kane.waiting || status.laser || kane.laser;
    if (aim) for (int i=0;i<Status::slots;++i) {
        if (status.postId(i)!=kane.postId(i) || !status.enemies[i].health) continue;
        if (status.owners&(1<<i)) b.copy(i,a);
        else a.copy(i,b);
    }

    // Fixed input order also breaks ties when both shots would be lethal.
    if (aim) { a.partner(b); b.partner(a); }
    a.select();
    status.shoot(first);
    for (int i=0;i<Status::slots;++i) {
        if (status.postId(i)!=kane.postId(i)) continue;
        if (kane.enemies[i].health==status.enemies[i].health) continue;
        kane.enemies[i].health=status.enemies[i].health;
        if (!status.enemies[i].health) play::RemoveMobj(second.actor(i));
    }
    b.select();
    kane.shoot(second);
    status.alerted=kane.alerted=status.alerted || kane.alerted;
    for (int i=0;i<Status::slots;++i) if (status.postId(i)==kane.postId(i) && status.enemies[i].health!=kane.enemies[i].health) {
        status.enemies[i].health=kane.enemies[i].health;
        if (!kane.enemies[i].health) {
            play::RemoveMobj(first.actor(i));
            if (status.lock==i) status.lock=-1;
        }
    }
    kane.counterattack(second);
    a.select();
    status.counterattack(first);
    for (int i=0;i<Status::slots;++i) {
        if (status.postId(i)!=kane.postId(i)) {
            auto& lead=posts[status.postId(i)];
            auto& peer=posts[kane.postId(i)];
            if (lead.guard.health) {
                a.store(i,lead);
                kane.dormant[i]=lead;
            }
            if (peer.guard.health) {
                b.store(i,peer);
                status.dormant[i]=peer;
            }
        } else if (!posts[status.postId(i)].guard.health) continue;
        else if (status.owners&(1<<i)) {
            a.store(i,posts[status.postId(i)]);
            b.copy(i,a);
        } else {
            b.store(i,posts[kane.postId(i)]);
            a.copy(i,b);
        }
    }
    int dead=0;
    for (const auto& post:posts) dead+=!post.guard.health;
    status.casualties=kane.casualties=dead;
    if (dead==Status::rosterSize) status.phase=kane.phase=Won;
    status.sellerReaction=kane.sellerReaction=status.sellerReaction>kane.sellerReaction
        ? status.sellerReaction : kane.sellerReaction;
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
