// Exercise the production simulation without projecting a sight or drawing a frame.
// After make generate, run from the project root:
// g++ -std=c++17 -O1 -I. -DSYS_SDL -DSHOP_GAME tests/enemies_combat.cpp $(cat game/core.sources) game/render/SoftwareRenderer.cpp system/Hud.cpp -o build/enemies_combat && build/enemies_combat
#include "game/shop/Encounter.hpp"
#include "game/shop/Corner.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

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

void prepare(Status& s,World& w,int offset=0) {
    s.ceaseFire=0;
    s.alerted=true;
    place(w.actor(playerSlot),aisle+offset,-12*q);
    s.runner.ground=w.actor(playerSlot).y.raw();
    place(w.actor(0),aisle,-4*q);
    s.enemies[0].untilShot=13;
    s.cover={};
    s.cover.probe(w,s);
}

void commitment(World& w) {
    Status s;
    const auto& g=s.enemies[0];
    const auto& t=s.tactics[0];
    auto& p=w.actor(playerSlot);
    for (int test=0;test<5;++test) {
        s.reset(w);
        prepare(s,w);
        s.counterattack(w);
        const auto point=room::contact(2,aisle,p.y.raw()+832,p.z.raw());
        assert(g.untilShot==12 && t.aimX==aisle && t.aimY==point.y && t.aimZ==p.z.raw());
        for (int i=0;i<11;++i) s.counterattack(w);
        assert(g.untilShot==1 && !s.hurt);
        // Movement inside the old allowance cannot pull the endpoint.
        if (test==1) p.x=WorldX::fromRaw(aisle+64);
        if (test==2) p.x=WorldX::fromRaw(aisle+512);
        if (test==3) s.runner.crouch=rise;
        // Change the origin to put the central wall in the committed ray.
        if (test==4) place(w.actor(0),11*q,-10*q);
        s.counterattack(w);
        const auto& end=s.incoming[0];
        assert(t.bursts==1 && end.blocked==(test>=2));
        assert(s.health==(test>=2 ? 3 : 2));
        assert(end.surface==(test>=2));
        if (test==4) assert(end.point.x==room::shutterCenter+15*q/2);
        else if (test>=2) {
            // Misses continue along the locked axis to the backstop.
            assert(end.point.x==point.x && end.point.z<point.z);
            assert(t.aimX==aisle && t.aimY==point.y && t.aimZ==-12*q);
        }
        else assert(end.point.x==point.x && end.point.y==point.y && end.point.z==point.z);
    }
}

void roster(World& w) {
    Status s;
    s.reset(w);
    prepare(s,w);
    s.lock=0;
    s.aim=room::contact(2,aisle,room::floorY+targetHeight,-4*q);
    s.discharge(w,{},false);
    assert(s.enemies[0].health==1 && s.tactics[0].reaction==reactionTicks && !s.marks[0].lethal);
    for (int t=reactionTicks;t>0;--t) {
        s.advance(w,0);
        assert(s.tactics[0].reaction==t-1 && w.spritePlan.guardReaction[0]==t-1);
    }
    const auto& a=w.actor(0);
    Status::Line ray{a.x.raw(),a.y.raw()+targetHeight,a.z.raw()-2*q,0,0};
    room::Contact contact;
    assert(ray.cast(w,s,contact)==0);
    assert(s.damageGuard(w,0,1));
    assert(ray.cast(w,s,contact)!=0);
    assert(s.marks[0].lethal && s.lock<0 && !s.engaged(0) && !w.actor(0).active);
    assert(!s.damageGuard(w,0,1) && s.defeated()==1);
    place(w.actor(playerSlot),11*q,80*q);
    s.selectPosts(w);
    assert(s.postId(0)==3 && s.dormant[0].tactic.collapse==collapseTicks);
    assert(!s.tactics[0].collapse && s.enemies[0].health==2);
    s.advance(w,0);
    assert(s.dormant[0].tactic.collapse==collapseTicks-1);
    for (int i=0;i<Status::slots;++i) assert(s.damageGuard(w,i,3));
    place(w.actor(playerSlot),aisle,-12*q);
    s.selectPosts(w);
    assert(!w.actor(0).active && s.tactics[0].collapse==collapseTicks-1);
    assert(s.damageGuard(w,1,2) && s.phase!=Won);
    assert(s.damageGuard(w,2,2) && s.phase==Won && s.defeated()==6);
    for (int i=0;i<collapseTicks;++i) s.advance(w,0);
    assert(!w.spritePlan.guardCollapse[0] && !s.dormant[0].tactic.collapse && s.defeated()==6);
    for (int i=0;i<300;++i) s.advance(w,0);
    for (int bank:{1,0,1,0}) {
        place(w.actor(playerSlot),bank ? 11*q : aisle,bank ? 80*q : -12*q);
        s.selectPosts(w);
        s.animate(w);
        assert(s.eastMask==7*bank && w.spritePlan.guardBodies==7);
        for (int i=0;i<3;++i)
            assert(!w.actor(i).active && !s.engaged(i) && !w.spritePlan.guardCollapse[i]);
    }
    s.reset(w);
    s.animate(w);
    assert(!s.defeated() && !w.spritePlan.guardBodies && w.actor(0).active);
}

void partner(World& w) {
    Status s;
    s.reset(w,true);
    prepare(s,w,-512);
    auto& k=s.teammate;
    place(k.actor,aisle,-10*q);
    // Each AI shot must use the player's damage and defeat bookkeeping.
    auto fire=[&] {
        const int before=k.fired;
        for (int i=0;i<40 && k.fired==before;++i) k.tick(s,w);
        assert(k.fired==before+1 && k.hits==k.fired);
    };
    fire();
    assert(s.enemies[0].health==1 && s.tactics[0].reaction==reactionTicks && !k.kills);
    s.lock=0;
    fire();
    assert(k.kills==1 && k.target<0 && !k.aimTime && s.lock<0);
    assert(!w.actor(0).active && !s.tactics[0].reaction && s.tactics[0].collapse==collapseTicks);

    s.reset(w,true);
    prepare(s,w,-512);
    place(k.actor,aisle,-10*q);
    s.counterattack(w);
    assert(k.aimedAt==1 && s.tactics[0].aimKane);
    assert(s.tactics[0].aimY==k.actor.y.raw()+targetHeight);
    k.action=9;
    for (int i=0;i<12;++i) s.counterattack(w);
    assert(s.incoming[0].blocked && !k.injuries && s.health==3);
}

void simultaneous(World& w,bool secondView) {
    Session game;
    game.reset(w);
    game.showKane=secondView;
    auto& a=game.status;
    auto& b=game.kane;
    prepare(a,w,-175);
    prepare(b,game.second,175);
    // One diagonal patrol step before the twelve-tic hold.
    place(w.actor(0),aisle+67,-4*q);
    place(game.second.actor(0),aisle+67,-4*q);
    game.posts[0].actor=w.actor(0);
    game.posts[0].guard=a.enemies[0];
    for (int i=0;i<11;++i) game.step(w,Aim,Aim);
    assert(a.lock==0 && b.lock==0);
    game.step(w,Aim|Action,Aim|Action);
    const auto& post=game.posts[0];
    assert(a.shots==1 && b.shots==1 && a.marks[0].lethal && b.marks[0].lethal);
    assert(a.lock<0 && b.lock<0 && a.casualties==1 && b.casualties==1);
    assert(!post.actor.active && !post.guard.health && !post.tactic.reaction);
    assert(!w.actor(0).active && !game.second.actor(0).active);
    for (int t=collapseTicks;t>=0;--t) {
        assert(a.tactics[0].collapse==t && b.tactics[0].collapse==t);
        assert(post.tactic.collapse==t && game.view(w).spritePlan.guardCollapse[0]==t);
        assert(!post.tactic.bursts && a.health==3 && b.health==3);
        assert(game.view(w).spritePlan.guardBodies&1);
        game.showKane=!game.showKane;
        game.step(w,0,0);
    }
    for (int tick=0;tick<120;++tick) {
        game.showKane=!game.showKane;
        game.step(w,0,0);
        auto& view=game.view(w);
        assert((view.spritePlan.guardBodies&1) && !view.spritePlan.guardCollapse[0]);
        assert(!view.actor(0).active && !post.actor.active && !post.guard.health);
    }
    // Split and reunite after a kill. The returning camera loads the
    // shared corpse, regardless of the actor last occupying its slot.
    place(game.second.actor(playerSlot),11*q,80*q);
    b.selectPosts(game.second,game.posts);
    b.animate(game.second);
    assert(b.postId(0)==3 && !(game.second.spritePlan.guardBodies&1));
    place(game.second.actor(playerSlot),aisle,-12*q);
    b.selectPosts(game.second,game.posts);
    b.animate(game.second);
    assert(b.postId(0)==0 && (game.second.spritePlan.guardBodies&1));
    assert(b.defeated()==1 && !game.second.actor(0).active);
    assert(game.second.actor(0).x==post.actor.x && game.second.actor(0).z==post.actor.z);
}
}

int main() {
    shop::prepareCorner();
    World w;
    commitment(w);
    roster(w);
    partner(w);
    simultaneous(w,false);
    simultaneous(w,true);
    std::puts("Enemy commitment, reactions, persistent defeat and simultaneous fire passed.");
}
