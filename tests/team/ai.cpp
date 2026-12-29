#include "game/shop/Encounter.hpp"
#include "game/shop/Corner.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

namespace r=turns::elbow;
using namespace shop;

namespace {
void at(Mobj& actor,int x,int z,int leg=0) {
    actor.x=WorldX::fromRaw(x);
    actor.z=MapCoord::fromRaw(z);
    actor.sector=leg;
    actor.y=MapCoord::fromRaw(leg==2 ? r::groundAt(x,z) : r::floorY);
}

void combat(World& w,Status& s) {
    s.reset(w,true);
    auto& p=w.actor(playerSlot);
    auto& k=s.teammate;
    auto& g=w.actor(0);
    assert(k.actor.active && k.action==0);
    assert(k.actor.z.raw()==p.z.raw() && k.actor.z.raw()<firstRail);
    for (int i=0;i<45;++i) s.advance(w,0);
    assert(k.action==0 && s.enemies[0].health==2);
    const int start=k.actor.x.raw(), depth=k.actor.z.raw();
    for (int i=0;i<10;++i) {
        s.advance(w,i&1 ? 0 : Aim);
        assert(k.action==0 && k.rounds==30);
        assert(k.actor.x.raw()==start && k.actor.z.raw()==depth);
    }
    s.reset(w,true);
    at(k.actor,0,2560);
    at(p,0,3072);
    at(g,0,4096);
    for (int i=0;i<24;++i) {
        k.tick(s,w);
        assert(k.target==-1 && k.rounds==30 && s.enemies[0].health==2);
        assert(k.actor.x.raw()==0 && k.actor.z.raw()==2560);
    }
    at(p,-768,2560);
    for (int i=0;i<10;++i) {
        k.tick(s,w);
        assert(k.target==0 && k.action==0 && k.rounds==30);
    }
    // Even a fully acquired target must be clear on the firing tic.
    for (int i=0;i<15;++i) k.tick(s,w);
    at(p,0,3072);
    k.tick(s,w);
    assert(k.target==-1 && !k.aimTime && k.rounds==30);
    at(p,-768,2560);
    for (int i=0;i<25;++i) k.tick(s,w);
    assert(k.target==0 && k.action==5 && k.rounds==30);
    k.tick(s,w);
    assert(k.action==6 && k.rounds==29 && s.enemies[0].health==1);
    for (int i=0;i<20;++i) k.tick(s,w);
    assert(!g.active && !s.enemies[0].health && k.rounds==28 && s.health==3);
    s.reset(w,true);
    assert(k.rounds==30 && k.target==-1 && k.action==0 && k.actor.active);
}

void counterfire(World& w,Status& s) {
    auto& p=w.actor(playerSlot);
    auto& k=s.teammate;
    auto& guard=s.enemies[0];
    auto& tactic=s.tactics[0];
    auto commit=[&](bool targetKane) {
        const int before=k.aimedAt;
        guard.untilShot=13;
        s.ceaseFire=0;
        s.counterattack(w);
        assert(guard.untilShot==12 && tactic.aimKane==targetKane);
        assert(k.aimedAt==before+targetKane);
        const auto& target=targetKane ? k.actor : p;
        assert(tactic.aimX==target.x.raw() && tactic.aimZ==target.z.raw());
    };
    auto impact=[&] {
        for (int i=0;i<12;++i) s.counterattack(w);
        assert(guard.untilShot==cycle);
    };
    auto setup=[&] {
        s.reset(w,true);
        at(p,-900,2560);
        at(k.actor,0,3072);
        at(w.actor(0),0,4096);
        assert(k.health==3 && !k.hurt && !k.injuries && !k.down);
    };

    setup();
    commit(true);
    impact();
    assert(!s.incoming[0].blocked && k.health==2 && k.hurt==12 && k.injuries==1);
    assert(s.health==3 && !s.hurt);
    w.heading.leg=2;
    s.changeBank(w,true);
    assert(k.health==2 && k.injuries==1);
    s.changeBank(w,false);
    assert(k.health==2 && k.injuries==1);

    // A late sidestep beats the shot even if Lynch moves into the lane.
    setup();
    commit(true);
    at(k.actor,-900,2560);
    at(p,0,3072);
    impact();
    assert(s.incoming[0].blocked && k.health==3 && !k.hurt && !k.injuries);
    assert(s.health==3 && !s.hurt);

    setup();
    at(p,0,3072);
    at(k.actor,-900,2560);
    commit(false);
    impact();
    assert(!s.incoming[0].blocked && s.health==2 && s.hurt==10);
    assert(k.health==3 && !k.hurt && !k.injuries);

    setup();
    for (int hp=2;hp>=0;--hp) {
        commit(true);
        impact();
        assert(k.health==hp && k.injuries==3-hp);
    }
    assert(k.down>0 && s.health==3 && !s.hurt);
    // Incapacitated teammates cannot draw another shot or keep firing.
    commit(false);
    const int pause=k.down;
    for (int i=1;i<pause;++i) {
        k.tick(s,w);
        assert(!k.health && k.action==8 && k.target<0 && !k.fired);
    }
    k.tick(s,w);
    assert(!k.down && k.health==1);
    s.ceaseFire=255;
    k.danger=0;
    for (int i=0;i<Status::recoveryDelay+Status::recoveryStep;++i) k.tick(s,w);
    assert(k.health==3 && !k.recovery && s.health==3);
    s.reset(w,true);
    assert(k.health==3 && !k.down && !k.injuries && !k.hurt);
}

void shots(World& w,Status& s) {
    auto& ally=s.teammate.actor;
    auto& guard=w.actor(0);
    auto prepare=[&](int allyX,int allyZ,int guardZ) {
        s.reset(w,true);
        s.ceaseFire=255;
        at(ally,allyX,allyZ);
        at(guard,56,guardZ);
    };
    auto advance=[&](unsigned keys) {
        // Freeze the guard in windup while the sight settles.
        s.enemies[0].untilShot=26;
        s.advance(w,keys);
    };
    auto aim=[&] {
        at(w.actor(playerSlot),0,2560);
        for (int i=0;i<12;++i) advance(Aim);
        assert(s.laser && s.beamRange);
    };

    // The same line can reach the guard when Kane is off to one side.
    prepare(768,3328,3648);
    aim();
    assert(s.lock==0 && !s.obstructed);
    const int clearRange=s.beamRange;
    advance(Aim|Action);
    assert(s.shots==1 && s.ammo==weapons[Pistol].capacity-1 && s.enemies[0].health==1);

    // A nearer guard still takes the shot with Kane in the background.
    prepare(56,3648,3328);
    aim();
    assert(s.lock==0 && !s.obstructed && s.beamRange<clearRange);
    advance(Aim|Action);
    assert(s.shots==1 && s.enemies[0].health==1);

    // Kane wins a tie with a guard and stops a beam before a later guard.
    for (int depth : {3328,3648}) {
        prepare(56,depth,3648);
        aim();
        assert(s.lock==-1 && s.obstructed && s.aim.z<depth);
        if (depth<3648) assert(s.beamRange<clearRange);
        advance(Aim|Action);
        assert(s.obstructed && s.lock==-1 && !s.shots && s.ammo==weapons[Pistol].capacity);
        assert(s.enemies[0].health==2);
    }

    // Blind fire has a separate trace. Test both a selected guard and
    // the short untargeted ray. A blocked press cannot spend a round.
    for (int guardHealth : {2,0}) {
        prepare(56,2432,3072);
        s.enemies[0].health=guardHealth;
        advance(Action);
        assert(s.cover.attached==Rail);
        advance(0);
        advance(Action);
        assert(s.cover.blind && s.obstructed && s.aim.z<ally.z.raw());
        assert(!s.shots && s.ammo==weapons[Pistol].capacity && s.enemies[0].health==guardHealth);
    }
    for (int allyX : {768,56}) {
        prepare(allyX,3072,2432);
        advance(Action);
        advance(0);
        advance(Action);
        assert(s.cover.blind && !s.obstructed && s.shots==1 && s.ammo==weapons[Pistol].capacity-1);
    }
}

void panels(World& w,Status& s) {
    s.reset(w,true);
    auto& p=w.actor(playerSlot);
    auto& k=s.teammate;
    w.heading.leg=2;
    s.alerted=true;
    at(k.actor,0,12288,2);
    at(p,768,12800,2);
    at(w.actor(1),0,14592,2);
    k.tick(s,w);
    assert(k.target==-1);
    at(k.actor,1024,12288,2);
    at(w.actor(1),1024,14592,2);
    k.tick(s,w);
    assert(k.target==1);
    s.ceaseFire=42;
    k.tick(s,w);
    assert(k.target==-1 && !k.aimTime);
    r::bank=r::Hall;
    at(p,0,r::marketEntry+256,2);
    k.tick(s,w);
    assert(k.actor.sector==2 && k.actor.z.raw()>r::marketEntry && k.target==-1);
}

void combatPost(World& w,Status& s) {
    auto& k=s.teammate;
    auto& p=w.actor(playerSlot);
    auto& guard=w.actor(0);
    const auto& counter=r::produce;
    const int radius=movement.body.radius;
    auto waitFor=[&](auto condition) {
        for (int i=0;i<180 && !condition();++i) k.tick(s,w);
        assert(condition());
    };
    auto takeCover=[&] {
        s.reset(w,true);
        w.heading.leg=2;
        s.changeBank(w,true);
        s.ceaseFire=0;
        at(p,counter.x1+1024,counter.z0-768,2);
        k.tick(s,w);
        at(k.actor,counter.x1+256,p.z.raw(),2);
        at(guard,(counter.x0+counter.x1)/2,counter.z1+radius,2);
        waitFor([&] { return k.action==9; });
        assert(k.post==0 && k.target==-1 && !k.aimTime && k.hide);
        assert(k.actor.x.raw()==k.shelter && k.actor.z.raw()==counter.z0-radius);
        assert(k.shelter>counter.x0 && k.shelter<counter.x1 && k.lane>counter.x1);
        assert(k.covers==1 && !k.fired && !k.hits && !k.kills);

        // The low produce counter screens Kane's crouched head. Standing
        // at the same spot exposes it to the very same defender.
        const auto from=r::contact(2,guard.x.raw(),guard.y.raw()+targetHeight,guard.z.raw());
        auto head=k.body();
        head.y+=r::guardHead;
        assert(r::screened(from,head));
        head.y=k.actor.y.raw()+r::guardHead;
        assert(!r::screened(from,head));
    };

    // Taking a hit out in the lane interrupts aim. Return to the
    // protected side of the same counter before trying another shot.
    takeCover();
    waitFor([&] { return k.action==5; });
    k.takeHit();
    assert(k.health==2 && k.target<0 && k.seekCover && !k.aimTime);
    waitFor([&] { return k.action==9; });
    assert(k.actor.x.raw()==k.shelter && !k.fired && k.retreats==1);
    assert(!k.seekCover && k.health==2);

    takeCover();
    s.runner.motion=play::Run;
    k.tick(s,w);
    assert(k.post==-1 && !k.hide && k.action!=9 && k.covers==1);

    takeCover();
    s.changeBank(w,true);
    k.tick(s,w);
    assert(k.bank==r::Street && k.post==-1 && k.target==-1 && !k.hide);
    assert(!k.aimTime && k.action==0 && k.covers==1 && !k.fired);

    // Lynch can finish the defender before Kane leaves cover.
    takeCover();
    s.enemies[0].health=0;
    play::RemoveMobj(guard);
    k.tick(s,w);
    assert(k.post==-1 && k.target==-1 && !k.hide && k.action!=9);
    assert(!k.fired && !k.hits && !k.kills);

    takeCover();
    waitFor([&] { return k.action==5; });
    assert(k.actor.x.raw()==k.lane && k.actor.z.raw()==k.edgeZ && k.target==0);
    assert(!k.fired && !k.hide && k.covers==1);
    waitFor([&] { return k.action==6; });
    assert(k.fired==1 && k.hits==1 && !k.kills && s.enemies[0].health==1);
    waitFor([&] { return k.post==-1; });
    assert(!guard.active && !s.enemies[0].health && k.target==-1 && !k.hide);
    assert(k.fired==2 && k.hits==2 && k.kills==1 && k.covers==1);
    s.changeBank(w,true);
    k.tick(s,w);
    assert(k.fired==2 && k.hits==2 && k.kills==1 && k.covers==1);
    s.reset(w,true);
    assert(!k.fired && !k.hits && !k.kills && !k.covers && k.post==-1);
}

void post(World& w,Status& s) {
    s.reset(w,true);
    s.ceaseFire=255;
    auto& k=s.teammate;
    auto& p=w.actor(playerSlot);
    const int start=k.actor.x.raw(), depth=k.actor.z.raw();
    // Sway across the starting lane, then temporarily fall behind.
    for (int i=0;i<32;++i) {
        at(p,i&1 ? 128 : -128,depth);
        k.tick(s,w);
        assert(k.actor.x.raw()==start && k.actor.z.raw()==depth);
    }
    at(p,-768,depth);
    for (int i=0;i<9;++i) k.tick(s,w);
    assert(k.actor.x.raw()==start && k.actor.z.raw()==depth);
    at(p,0,depth);
    k.tick(s,w);
    assert(!k.nav.delay && !k.nav.travelling);
    at(p,-768,depth);
    for (int i=0;i<10;++i) k.tick(s,w);
    assert(k.nav.travelling && k.action>=1 && k.action<=4);
    const int postX=k.nav.x, postZ=k.nav.z;
    at(p,128,depth);
    for (int i=0;i<8;++i) {
        k.tick(s,w);
        assert(k.nav.x==postX && k.nav.z==postZ);
    }
    for (int i=0;i<90;++i) k.tick(s,w);
    assert(!k.nav.travelling && k.action==0);
    const int heldX=k.actor.x.raw(), heldZ=k.actor.z.raw();
    for (int i=0;i<40;++i) {
        at(p,i&1 ? 128 : 0,depth);
        k.tick(s,w);
        assert(k.actor.x.raw()==heldX && k.actor.z.raw()==heldZ);
    }
}

void navigation(World& w,Status& s) {
    s.reset(w,true);
    auto& k=s.teammate;
    s.ceaseFire=255;
    auto& p=w.actor(playerSlot);
    auto follow=[&](int leg,int x,int z) {
        at(p,x,z,leg);
        w.heading.leg=leg;
        for (int i=0;i<450;++i) {
            k.tick(s,w);
            assert(k.actor.sector<=2 && k.action<=7);
            if (k.actor.sector==leg && !k.nav.vault &&
                __builtin_abs(k.actor.z.raw()-z)<=3*256 &&
                __builtin_abs(k.actor.x.raw()-x)<=3*256) return;
        }
        std::fprintf(stderr,"stuck at %d %d %d moving to %d %d %d\n",k.actor.sector,k.actor.x.raw(),k.actor.z.raw(),leg,x,z);
        assert(false);
    };
    follow(0,0,3584);
    follow(1,0,7424);
    follow(2,0,12288);
    follow(2,-2048,25728);
    follow(2,0,12288);
    follow(1,0,7424);
    follow(0,0,1664);
}
}

// Run the same inputs used for the mGBA routes.
void route(World& w,Status& s,char scenario) {
    s.reset(w,true);
    int keys,tics,vaults=0;
    auto& k=s.teammate;
    while (std::scanf("%d%d",&keys,&tics)==2) {
        for (int i=0;i<tics;++i) {
            const bool vaulting=k.nav.vault;
            s.advance(w,keys|HandCam);
            if (!vaulting && k.nav.vault) ++vaults;
            const auto& p=w.actor(playerSlot);
            const auto& a=k.actor;
            const int x=a.x.raw(), z=a.z.raw(), radius=movement.body.radius;
            const auto actor=r::position(a.sector,x,z);
            const auto player=r::position(w.heading.leg,p.x.raw(),p.z.raw());
            const int dx=actor.x-player.x, dz=actor.z-player.z;
            assert(dx*dx+dz*dz>=4*radius*radius);
            if (a.sector==2) assert(r::inLane(2,x,z,radius));
            for (const auto& b:r::counters)
                assert(actor.x+radius<=b.x0 || actor.x-radius>=b.x1 ||
                       actor.z+radius<=b.z0 || actor.z-radius>=b.z1 || a.y.raw()>=b.y1);
        }
    }
    assert(s.delivered && s.arrived && vaults==2);
    if (scenario=='d') assert(k.aimedAt && k.aimedLynch && k.retreats && k.injuries);
    if (scenario=='c' || scenario=='d') {
        assert(s.phase==Won && s.defeated()==Status::rosterSize);
        assert(k.kills && k.kills<Status::rosterSize && k.hits>=k.kills && k.covers);
    }
    assert(k.actor.sector==2 && k.actor.z.raw()==w.actor(playerSlot).z.raw());
}

int main(int argc,char** argv) {
    World w;
    Status s;
    prepareCorner();
    combat(w,s);
    counterfire(w,s);
    shots(w,s);
    panels(w,s);
    combatPost(w,s);
    post(w,s);
    navigation(w,s);
    if (argc>1) route(w,s,argv[1][0]);
    std::puts("Kane combat, cover, post holding, bank transitions and navigation passed");
}
