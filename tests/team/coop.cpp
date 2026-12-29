#include "game/shop/Encounter.hpp"
#include "game/shop/Corner.hpp"
#include <cassert>
#include <cstdio>

using namespace shop;
namespace r=turns::elbow;

static void place(Mobj& a,int x,int z,int leg=0) {
    a.x=WorldX::fromRaw(x);
    a.z=MapCoord::fromRaw(z);
    a.sector=leg;
    a.y=MapCoord::fromRaw(leg==2 ? r::groundAt(x,z) : r::floorY);
}

int main() {
    prepareCorner();
    World w;
    Session game;
    auto& l=game.status;
    auto& k=game.kane;
    auto& remote=game.second;
    game.reset(w);
    assert(remote.spritePlan.playingKane && remote.spritePlan.fullBody);
    assert(remote.spritePlan.weapon==Rifle);
    k.cycleGun(remote);
    k.cycleGun(remote);
    game.step(w,0,Aim);
    assert(remote.spritePlan.weapon==Subgun && remote.spritePlan.fullBody);
    assert(w.spritePlan.weapon==Pistol && !w.spritePlan.playingKane);
    game.reset(w);
    for (int i=1;i<=20;++i) {
        game.showKane=i&1;
        game.step(w,0,0);
        assert(l.ticks==i && k.ticks==i && game.posts[0].guard.untilShot==52-i);
        assert(!(l.owners&k.owners) && (l.owners|k.owners)==7);
    }
    // Fire both weapons in one tic at the same two-HP opponent.
    game.reset(w);
    place(w.actor(playerSlot),-175,2560);
    place(remote.actor(playerSlot),175,2560);
    place(game.posts[0].actor,0,4608);
    game.posts[0].guard.untilShot=25;
    for (int i=0;i<10;++i) game.step(w,Aim,Aim);
    assert(l.lock==0 && k.lock==0);
    game.step(w,Aim|Action,Aim|Action);
    assert(l.shots==1 && k.shots==1 && l.ammo==14 && k.ammo==29);
    assert(game.posts[0].guard.health==0 && l.defeated()==1 && k.defeated()==1);
    assert(!w.actor(0).active && !remote.actor(0).active);

    // A live body blocks the ray until the players separate into different banks.
    game.reset(w);
    place(w.actor(playerSlot),0,2560);
    place(remote.actor(playerSlot),0,3072);
    place(game.posts[0].actor,0,4608);
    game.posts[0].guard.untilShot=25;
    for (int i=0;i<10;++i) game.step(w,Aim,0);
    assert(l.obstructed && l.lock==-1);
    game.step(w,Aim|Action,0);
    assert(!l.shots);
    game.step(w,Aim,0); // A blocked semiautomatic press must be released.
    k.bank=r::Hall;
    remote.heading.leg=2;
    place(remote.actor(playerSlot),0,r::marketEntry+256,2);
    game.step(w,Aim|Action,0);
    assert(!l.teammate.actor.active && !k.teammate.actor.active);
    assert(l.shots==1 && game.posts[0].guard.health==1 && game.posts[5].guard.health==2);
    assert(l.owners==7 && k.owners==7);
    assert(l.bank==r::Stock && k.bank==r::Hall);
    game.reset(w);
    assert(l.bank==r::Stock && k.bank==r::Stock && k.playingKane && !l.playingKane);
    assert(!l.shots && !k.shots && game.posts[0].guard.health==2);
    // Session controls must release both the second view and its body when
    // we restart into solo. The next AI run must not inherit the co-op view.
    using event::Key;
    using event::mask;
    const unsigned start=mask(Key::Start);
    game.input(w,start|mask(Key::Left),start);
    assert(l.teamEnabled && l.independent && k.playingKane && !game.showKane);
    game.input(w,mask(Key::R)|mask(Key::Select),mask(Key::Select));
    assert(game.showKane && &game.viewed()==&k && l.ticks==1 && k.ticks==1);
    game.input(w,start,start);
    assert(!l.teamEnabled && !l.independent && !game.showKane && !l.ticks);
    assert(!w.actor(KaneSlot).active && !l.teammate.actor.active);
    game.input(w,start|mask(Key::Right),start);
    assert(l.teamEnabled && !l.independent && &game.viewed()==&l);
    assert(w.actor(KaneSlot).active && l.teammate.actor.active);
    game.input(w,mask(Key::R)|mask(Key::Select),mask(Key::Select));
    assert(!game.showKane && l.playingKane && l.ticks==1);
    std::puts("Shared windup, simultaneous fire, body blocking, bank separation and reset passed without rendering");
}
