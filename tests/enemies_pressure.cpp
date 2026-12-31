// Link as for enemies_combat.cpp. Use the production bore, impact and damage.
#include "game/shop/Pressure.hpp"
#include "game/shop/Corner.hpp"
#include <cassert>
#include <cstdio>

namespace {
using namespace shop;
namespace room=turns::elbow;
constexpr int q=256, aisle=-5*q;

void place(Mobj& a,int x,int z) {
    a.sector=2;
    a.x=WorldX::fromRaw(x);
    a.z=MapCoord::fromRaw(z);
    a.y=MapCoord::fromRaw(room::groundAt(x,z));
}

void prepare(Status& s,World& w,int x=aisle) {
    s.alerted=true;
    s.ceaseFire=0;
    place(w.actor(playerSlot),x,-12*q);
    s.runner.ground=w.actor(playerSlot).y.raw();
    s.cover={};
    s.cover.probe(w,s);
    place(w.actor(0),aisle+q,-4*q);
    s.enemies[0].untilShot=13;
}

int fire(Status& s,World& w,int x=aisle,int z=-12*q,int y=targetHeight) {
    const Status::Line line{x,room::floorY+y,z,0,0};
    const int contact=line.cast(w,s,s.aim);
    s.lock=contact<0 ? -1 : contact;
    ++s.shots;
    s.discharge(w,line,false);
    return contact;
}

void recovery(World& w) {
    Status s;
    s.reset(w);
    prepare(s,w);
    auto& g=s.enemies[0];
    auto& t=s.tactics[0];
    s.counterattack(w);
    assert(g.untilShot==12);
    assert(fire(s,w)<0);
    assert(t.pressure==pressure::missTicks && g.untilShot==27);
    assert(t.memory && t.lastX==aisle && t.lastZ==-12*q);
    assert(!t.reaction && !s.hit && g.health==2);
    // A continuous stream of near misses cannot postpone the next shot.
    for (int n=1;n<pressure::immunityTicks;++n) {
        t.age();
        assert(fire(s,w)<0);
        assert(t.immunity==pressure::immunityTicks-n);
        assert(t.pressure==(n<pressure::missTicks ? pressure::missTicks-n : 0));
        s.counterattack(w);
        if (t.pressure) assert(g.untilShot==27 && !t.bursts);
    }
    assert(t.bursts);
    t.age();
    assert(fire(s,w)<0 && t.pressure==pressure::missTicks);
}

void clipping(World& w) {
    Status s;
    s.reset(w);
    prepare(s,w);
    auto& t=s.tactics[0];
    // A shot above a crouched head can be heard without interrupting aim.
    t.duck=rise;
    w.spritePlan.guardDrop[0]=rise*duckStep;
    assert(fire(s,w)<0 && !t.pressure && t.memory);
    assert(s.enemies[0].untilShot==13);
    assert(!s.tactics[2].memory);
    for (int i=0;i<pressure::memoryTicks;++i) t.age();
    assert(!t.memory);

    // Behind the muzzle, behind the first body, then behind a solid wall.
    s.reset(w);
    prepare(s,w);
    assert(fire(s,w,aisle,-3*q)<0 && !t.pressure);
    place(w.actor(1),aisle,-7*q);
    assert(fire(s,w)==1 && !t.pressure && s.tactics[1].pressure==pressure::hitTicks);
    place(w.actor(0),3*q,12*q);
    assert(fire(s,w,3*q,-28*q)==-1 && !t.pressure);

    // The bore clears the end of a wall, but the guard around the corner
    // cannot see the muzzle. The lateral distance alone would qualify.
    place(w.actor(0),160,12*q);
    assert(fire(s,w,-96,5*q)<0);
    assert(s.aim.z>room::contact(2,160,0,12*q).z);
    assert(!t.pressure && t.memory);
}

void wounds(World& w) {
    Status s;
    s.reset(w);
    prepare(s,w);
    auto& t=s.tactics[0];
    auto& g=s.enemies[0];
    g.untilShot=1;
    assert(fire(s,w,aisle+q)==0);
    assert(t.pressure==pressure::hitTicks && t.reaction==reactionTicks && g.health==1);
    assert(t.lastX==aisle+q && g.untilShot==27);
    for (int i=0;i<10;++i) s.advance(w,0);
    assert(!t.bursts && !t.reaction);
    assert(fire(s,w,aisle+q)==0 && !g.health && t.collapse);
}

void teammate(World& w) {
    Status s;
    s.reset(w,true);
    prepare(s,w,aisle-2*q);
    auto& k=s.teammate;
    place(k.actor,aisle,-10*q);
    place(w.actor(0),aisle,-4*q);
    place(w.actor(1),aisle+300,-4*q-160);
    for (int i=0;i<40 && !k.fired;++i) k.tick(s,w);
    assert(k.fired==1 && s.tactics[0].pressure==pressure::hitTicks);
    const auto& t=s.tactics[1];
    assert(t.pressure==pressure::missTicks && s.enemies[1].health==2);
    assert(t.lastX==aisle && t.lastZ==-10*q);
}

void shared(World& w,bool second) {
    Session game;
    game.reset(w);
    auto& a=game.status;
    auto& b=game.kane;
    prepare(a,w,aisle-312);
    prepare(b,game.second,aisle+256);
    place(w.actor(0),aisle,-4*q);
    game.second.actor(0)=w.actor(0);
    auto& post=game.posts[0];
    post.actor=w.actor(0);
    post.tactic.aimKane=!second;
    a.tactics[0].aimKane=b.tactics[0].aimKane=!second;
    post.guard.untilShot=a.enemies[0].untilShot=b.enemies[0].untilShot=6;
    a.raise=b.raise=12;
    game.showKane=second;
    game.step(w,second ? Aim : Aim|Action,second ? Aim|Action : Aim);
    assert(a.shots+b.shots==1 && post.guard.health==2);
    assert(post.tactic.pressure==pressure::missTicks && post.guard.untilShot==27);
    assert(a.tactics[0].pressure==b.tactics[0].pressure);
    game.step(w,0,0);
    assert(post.tactic.pressure==pressure::missTicks-1);
}
}

int main() {
    shop::prepareCorner();
    World w;
    recovery(w);
    clipping(w);
    wounds(w);
    teammate(w);
    shared(w,false);
    shared(w,true);
    std::puts("Guard suppression, recovery, cover, hearing and shared fire passed.");
}
