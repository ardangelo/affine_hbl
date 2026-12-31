// Link as for enemies_combat.cpp. Combat uses the production room trace.
#include "game/shop/Accuracy.hpp"
#include "game/shop/Corner.hpp"
#include "math/trig.hpp"
#include <cassert>
#include <cstdio>

namespace {
using namespace shop;
namespace room=turns::elbow;
constexpr int q=256, medium=16*q, trials=1024;

void place(Mobj& actor,int x,int z) {
    actor.sector=2;
    actor.x=WorldX::fromRaw(x);
    actor.y=MapCoord::fromRaw(room::groundAt(x,z));
    actor.z=MapCoord::fromRaw(z);
}

// Isolate accuracy from post-lock evasion. The runner stops on the
// sampled spot even if sprinting at commitment. Count actual injuries.
int hits(World& w,int bursts,bool sprinting,int health=2,bool recent=false) {
    int count=0;
    Status s;
    for (int tic=0;tic<trials;++tic) {
        s.reset(w);
        s.owners=1;
        s.alerted=true;
        s.ceaseFire=0;
        s.ticks=tic;
        s.cover={};
        auto& a=w.actor(0);
        auto& p=w.actor(playerSlot);
        place(a,-5*q,-4*q);
        place(p,-5*q,-4*q-medium);
        s.runner.motion=sprinting ? play::Run : play::Stand;
        s.enemies[0].untilShot=13;
        s.enemies[0].health=health;
        auto& t=s.tactics[0];
        t.bursts=bursts;
        t.immunity=recent ? 20 : 0;
        s.counterattack(w);
        assert(s.enemies[0].untilShot==12);
        const room::Contact lock{t.aimX,t.aimY,t.aimZ};
        assert(a.facing==cordicAtan2(lock.x-a.x.raw(),lock.z-a.z.raw()));
        s.runner.motion=play::Stand;
        for (int n=0;n<12;++n) {
            ++s.ticks;
            s.counterattack(w);
            assert(t.aimX==lock.x && t.aimY==lock.y && t.aimZ==lock.z);
        }
        assert(t.bursts==bursts+1);
        const bool struck=s.health==2;
        assert(struck==!s.incoming[0].blocked && struck==(lock.x==p.x.raw()));
        count+=struck;
    }
    return count;
}

void rates(World& w) {
    int first=hits(w,0,false), held=hits(w,1,false), sprint=hits(w,1,true);
    int wounded=hits(w,1,false,1), recent=hits(w,1,false,2,true);
    std::printf("Medium hits per %d, first %d, sustained %d, sprint at lock %d, wounded %d, recent fire %d\n",
                trials,first,held,sprint,wounded,recent);
    assert(first*100>=35*trials && first*100<=50*trials);
    assert(held*100>=55*trials && held*100<=70*trials);
    assert(sprint*100>=15*trials && sprint*100<=30*trials);
    assert(wounded<held && recent<held);
}

// A miss goes into the backstop unless the runner enters its path.
void stepIntoShot(World& w) {
    Status s;
    room::Contact first{};
    for (int step=0;step<2;++step) {
        s.reset(w);
        s.owners=1;
        s.alerted=true;
        s.ceaseFire=0;
        s.ticks=1;
        s.cover={};
        place(w.actor(0),-5*q,-4*q);
        auto& p=w.actor(playerSlot);
        place(p,-5*q,-4*q-medium);
        s.enemies[0].untilShot=13;
        s.counterattack(w);
        const auto& t=s.tactics[0];
        const auto lock=room::contact(2,t.aimX,t.aimY,t.aimZ);
        assert(t.aimX<p.x.raw()-320 && t.aimZ==p.z.raw());
        if (step) {
            assert(first.x==lock.x && first.y==lock.y && first.z==lock.z);
            p.x=WorldX::fromRaw(t.aimX);
        } else first=lock;
        for (int i=0;i<12;++i) s.counterattack(w);
        const auto& end=s.incoming[0];
        if (step) {
            assert(!end.blocked && s.health==2);
            assert(end.point.x==lock.x && end.point.z==lock.z);
        } else {
            assert(end.blocked && end.surface && s.health==3);
            assert(end.point.x<lock.x && end.point.z<lock.z);
        }
    }
}

void samples() {
    Mobj a{};
    Status::Tactic t{};
    auto rate=[&](int post,int distance) {
        int count=0, left=0, right=0;
        for (int i=0;i<trials;++i) {
            room::Contact point{distance,832,0};
            accuracy::spread(point,a,post,i,t,2,false);
            assert(point.x==distance && point.y==832);
            if (!point.z) ++count;
            else if (point.z>512) ++right;
            else if (point.z<-512) ++left;
        }
        assert(left && right && count+left+right==trials);
        return count;
    };
    const int regular=rate(0,medium);
    assert(rate(0,8*q)>regular && rate(0,24*q)<regular);
    assert(rate(1,medium)<regular && rate(2,medium)>regular);
    assert(rate(5,medium)<rate(3,medium) && rate(3,medium)<rate(4,medium));
    for (int side=-1;side<=1;side+=2) {
        const int edge=side*32512;
        place(a,edge,edge);
        for (int i=0;i<64;++i) {
            room::Contact x{edge,832,edge-side*medium},z{edge-side*medium,832,edge};
            accuracy::spread(x,a,0,i,t,2,false);
            accuracy::spread(z,a,0,i,t,2,false);
            assert(x.x>=INT16_MIN && x.x<=INT16_MAX && z.z>=INT16_MIN && z.z<=INT16_MAX);
        }
    }
}
}

int main() {
    shop::prepareCorner();
    World w;
    samples();
    rates(w);
    stepIntoShot(w);
}
