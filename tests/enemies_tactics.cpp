// Link with the production core as in enemies_combat.cpp.
#include "game/shop/Corner.hpp"
#include "game/shop/Pressure.hpp"
#include "game/shop/Tactics.hpp"
#include <cassert>
#include <cstdio>

namespace {
using namespace shop;
namespace room=turns::elbow;
constexpr int q=256;

void deploy(Status& s,World& w,int x,int z) {
    s.reset(w);
    s.alerted=true;
    auto& p=w.actor(playerSlot);
    p.x=WorldX::fromRaw(x*q);
    p.z=MapCoord::fromRaw(z*q);
    p.y=MapCoord::fromRaw(room::groundAt(x*q,z*q));
    s.selectPosts(w);
    for (auto& t:s.tactics) {
        t.lastX=x*q;
        t.lastZ=z*q;
        t.memory=pressure::memoryTicks;
    }
}

void takeCover(World& w,int post,int x,int z) {
    Status s;
    deploy(s,w,x,z);
    const int i=post%Status::slots;
    assert(s.postId(i)==post);
    auto& t=s.tactics[i];
    auto& a=w.actor(i);
    const auto& p=w.actor(playerSlot);
    if (!post) { a.x=WorldX::fromRaw(-7*q); a.z=MapCoord::fromRaw(4*q); }
    pressure::interrupt(s,i,pressure::missTicks);
    bool ran=false;
    for (int n=0;n<100 && t.duck<rise;++n) {
        t.age();
        s.maneuver(w);
        ran|=t.running;
        assert(Order(t.order)==Order::Withdraw);
        assert(room::inLane(2,a.x.raw(),a.z.raw(),movement.body.radius));
        assert(w.spritePlan.guardDrop[i]==t.duck*duckStep);
        assert(!t.duck || t.underCover);
    }
    assert(ran && t.duck==rise && t.underCover);
    const auto eye=room::contact(2,p.x.raw(),p.y.raw()+muzzleHeight,p.z.raw());
    auto hidden=[&] {
        return room::screened(eye,room::contact(2,a.x.raw(),
            a.y.raw()+room::guardHead-w.spritePlan.guardDrop[i],a.z.raw()));
    };
    assert(hidden());
    for (int n=0;n<40 && t.duck;++n) {
        t.age();
        s.maneuver(w);
        if (t.duck<rise) assert(!t.underCover && Order(t.order)==Order::Peek);
    }
    assert(!t.duck && !hidden());
}

void squad(World& w) {
    Status s;
    deploy(s,w,-5,-9);
    auto& t=s.tactics[1];
    auto& anchor=s.enemies[0];
    anchor.untilShot=10;
    const int start=w.actor(1).x.raw();
    s.maneuver(w);
    assert(Order(t.order)==Order::Flank && t.running && w.actor(1).x.raw()<start);
    assert(!s.tactics[0].moving);
    // When the defender falls, the crossing turns into a withdrawal.
    assert(s.damageGuard(w,0,2));
    s.maneuver(w);
    assert(Order(t.order)==Order::Withdraw && t.running);

    deploy(s,w,9,100);
    auto& support=s.tactics[1];
    auto& assault=s.tactics[2];
    s.enemies[1].untilShot=21;
    s.maneuver(w);
    assert(Order(assault.order)==Order::Flank && assault.running);
    s.maneuver(w);
    assert(Order(support.order)==Order::Cover && !support.moving);
    pressure::interrupt(s,2,pressure::missTicks);
    s.maneuver(w);
    assert(Order(assault.order)==Order::Withdraw);
    assert(Order(support.order)==Order::Cover && !support.moving);
    assert(s.damageGuard(w,2,2));
    s.maneuver(w);
    assert(Order(support.order)==Order::Cover && !support.moving);

    // The blind return keeps the other squad out of the exchange.
    deploy(s,w,15,57);
    assert(s.postId(0)==3 && s.postId(2)==2);
    assert(s.damageGuard(w,2,2));
    s.maneuver(w);
    assert(Order(s.tactics[0].order)==Order::Patrol);
}

void wounded(World& w) {
    Status s;
    deploy(s,w,16,69);
    auto& t=s.tactics[0];
    assert(!s.damageGuard(w,0,1));
    pressure::hit(s,0);
    for (int n=0;n<13;++n) {
        s.maneuver(w);
        assert(Order(t.order)==Order::Recover && !t.moving && !t.duck);
        t.age();
    }
    s.maneuver(w);
    assert(Order(t.order)==Order::Withdraw && t.running);
    t={};
    s.enemies[0].untilShot=cycle;
    t.bursts=2;
    s.maneuver(w);
    assert(Order(t.order)==Order::Withdraw);
    // A wounded guard can finish reloading in cover, peek, acquire
    // the exposed shooter again, and complete a committed shot.
    bool hid=false, peeked=false;
    for (int n=0;n<cycle+30 && t.bursts==2;++n) {
        t.age();
        s.maneuver(w);
        s.counterattack(w);
        hid|=t.duck==rise;
        peeked|=hid && Order(t.order)==Order::Peek;
        if (t.duck) assert(s.enemies[0].untilShot>=27);
    }
    assert(hid && peeked && !t.duck && t.bursts==3);
}
}

int main() {
    shop::prepareCorner();
    World w;
    takeCover(w,0,-5,-9);
    takeCover(w,1,-4,-3);
    takeCover(w,1,11,-3);
    takeCover(w,2,4,38);
    takeCover(w,3,16,69);
    takeCover(w,4,20,94);
    takeCover(w,4,10,95);
    takeCover(w,5,-16,92);
    takeCover(w,5,-8,100);
    squad(w);
    wounded(w);
    std::puts("Guard withdrawal, screened crouches, peeking, flanks and covering fire passed.");
}
